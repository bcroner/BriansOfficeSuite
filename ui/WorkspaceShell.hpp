#pragma once
#include "AsciiDocExporter.hpp"
#include "AstroExporter.hpp"
#include "BbCodeExporter.hpp"
#include "CreoleExporter.hpp"
#include "EleventyExporter.hpp"
#include "GemtextExporter.hpp"
#include "HtmlExporter.hpp"
#include "HugoExporter.hpp"
#include "IpynbExporter.hpp"
#include "JekyllExporter.hpp"
#include "LatexExporter.hpp"
#include "ManPageExporter.hpp"
#include "MarkdownTable.hpp"
#include "MarkdownTocGenerator.hpp"
#include "MdxExporter.hpp"
#include "MediaWikiExporter.hpp"
#include "OrgModeExporter.hpp"
#include "PodExporter.hpp"
#include "ReaderHtmlExporter.hpp"
#include "RevealHtmlExporter.hpp"
#include "RstExporter.hpp"
#include "RtfExporter.hpp"
#include "TextileExporter.hpp"
#include "TypstExporter.hpp"
#include "WordEngine.hpp"
#include "WordPageLayout.hpp"
#include "XhtmlBookExporter.hpp"
#include "BDBCatalog.hpp"
#include "BriansDBDriver.hpp"
#include "CellNumberFormat.hpp"
#include "CellValidation.hpp"
#include "ColumnStore.hpp"
#include "ConditionalFormat.hpp"
#include "ConditionalFormatting.hpp"
#include "CsvCodec.hpp"
#include "FormulaEngine.hpp"
#include "LiveChartSync.hpp"
#include "PivotTable.hpp"
#include "SheetChart.hpp"
#include "SheetSortFilter.hpp"
#include "WorkbookDocument.hpp"
#include "MermaidLayout.hpp"
#include "SlideDeck.hpp"
#include "SlideHtmlExporter.hpp"
#include "SlideMasterTheme.hpp"
#include "SlideProperties.hpp"
#include "SlideTransitions.hpp"
#include "MailAttachmentVault.hpp"
#include "MailEngine.hpp"
#include "MailNetClient.hpp"
#include "MailPreviewRenderer.hpp"
#include "MimeCodec.hpp"
#include "OpenXml.hpp"
#include "PDFExporter.hpp"
#include "CrashRecoveryDaemon.hpp"
#include "CryptoBox.hpp"
#include "EditCommands.hpp"
#include "FindReplaceEngine.hpp"
#include "IGDCCodecBridge.hpp"
#include "NativeFileDialog.hpp"
#include "SpellChecker.hpp"
#include "SystemClipboard.hpp"
#include "TriadOSBackend.hpp"
#include "Version.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

namespace bos::ui {

enum class ActiveApp : uint8_t {
    Word   = 0,
    Sheets = 1,
    Slides = 2,
    Mail   = 3
};

struct DockPanel {
    std::string title;
    ActiveApp app{ActiveApp::Word};
    float x{0.0f};
    float y{0.0f};
    float width{640.0f};
    float height{480.0f};
    bool visible{true};
};

struct WorkspaceModels {
    bos::word::WordDocument* word_doc{nullptr};
    bos::sheets::ColumnStore* sheet_store{nullptr}; // Always the active tab of the shell's own workbook
    bos::sheets::BriansDBDriver* sql_driver{nullptr};
    bos::slides::SlideDeckDocument* slide_deck{nullptr};
    bos::mail::MailStoreDocument* mail_store{nullptr};
};

class WorkspaceShell {
    friend class WorkspaceGui; // The window (WorkspaceGui.hpp)

public:
    explicit WorkspaceShell(std::filesystem::path custom_dict_path = bos::core::SpellChecker::default_custom_dict_path())
        : custom_dict_path_(std::move(custom_dict_path)) {
        formula_bar_buf_.fill('\0');
        word_editor_text_.clear();
        slide_title_buf_.fill('\0');
        mermaid_editor_buf_.fill('\0');
        mail_from_buf_.fill('\0');
        mail_to_buf_.fill('\0');
        mail_subj_buf_.fill('\0');
        mail_body_buf_.fill('\0');
        mail_search_buf_.fill('\0');
        (void)spell_checker_.load_custom_dictionary(custom_dict_path_);
        sync_formula_bar_from_selection();
        copy_to_buf(slide_date_buf_, slide_date_text_);
    }

    void set_custom_dictionary_path(std::filesystem::path filepath) {
        custom_dict_path_ = std::move(filepath);
        (void)spell_checker_.load_custom_dictionary(custom_dict_path_);
    }

    [[nodiscard]] const std::filesystem::path& custom_dictionary_path() const noexcept {
        return custom_dict_path_;
    }

    WorkspaceShell(const WorkspaceShell&) = delete;
    WorkspaceShell& operator=(const WorkspaceShell&) = delete;

    void bind_models(WorkspaceModels models) {
        models_ = models;
        models_.sheet_store = &workbook_.active_sheet().store;
        sync_formula_bar_from_selection();
        sync_word_buffer_from_model();
        sync_slide_buffers_from_model();
    }

    void switch_workspace(ActiveApp target) {
        active_app_ = target;
        for (size_t i = 1; i < panels_.size(); ++i) {
            panels_[i].visible = (panels_[i].app == target);
        }
        if (target == ActiveApp::Word) sync_word_buffer_from_model();
        else if (target == ActiveApp::Sheets) sync_formula_bar_from_selection();
        else if (target == ActiveApp::Slides) sync_slide_buffers_from_model();
    }

    [[nodiscard]] ActiveApp active_workspace() const noexcept { return active_app_; }
    [[nodiscard]] const std::vector<DockPanel>& panels() const noexcept { return panels_; }

    void set_composer_fields(std::string_view from,
                             std::string_view to,
                             std::string_view subject,
                             std::string_view body) {
        copy_to_buf(mail_from_buf_, from);
        copy_to_buf(mail_to_buf_, to);
        copy_to_buf(mail_subj_buf_, subject);
        copy_to_buf(mail_body_buf_, body);
    }

    enum class MailFolder : uint8_t {
        Inbox   = 0,
        Starred = 1,
        Sent    = 2,
        Drafts  = 3,
        Archive = 4
    };

    // --- BriansMail account: kept in ~/.briansofficesuite; the password never is ---
    struct MailAccount {
        std::string address;
        std::string imap_host;
        uint16_t imap_port{993};
        std::string smtp_host;
        uint16_t smtp_port{465};
        std::string username; // Empty: same as the address
        std::string password; // Only in memory
        bool starttls{false};
        std::string ca_file;
    };

    void set_mail_account(MailAccount account) {
        mail_account_ = std::move(account);
        copy_to_buf(mail_from_buf_, mail_account_.address);
    }
    [[nodiscard]] const MailAccount& mail_account() const noexcept { return mail_account_; }

    bool save_mail_account(const std::filesystem::path& file) const {
        std::error_code ec;
        std::filesystem::create_directories(file.parent_path(), ec);
        std::ofstream out(file, std::ios::trunc);
        const auto& a = mail_account_;
        out << "address=" << a.address << "\nimap_host=" << a.imap_host << "\nimap_port=" << a.imap_port << "\nsmtp_host=" << a.smtp_host
            << "\nsmtp_port=" << a.smtp_port << "\nusername=" << a.username << "\nstarttls=" << (a.starttls ? 1 : 0) << "\nca_file=" << a.ca_file << "\n";
        return out.good();
    }
    bool load_mail_account(const std::filesystem::path& file) {
        std::ifstream in(file);
        if (!in) return false;
        MailAccount a;
        for (std::string line; std::getline(in, line);) {
            const size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            const std::string key = line.substr(0, eq), value = line.substr(eq + 1);
            const auto port = static_cast<uint16_t>(std::atoi(value.c_str()));
            if (key == "address") a.address = value;
            else if (key == "imap_host") a.imap_host = value;
            else if (key == "imap_port") a.imap_port = port;
            else if (key == "smtp_host") a.smtp_host = value;
            else if (key == "smtp_port") a.smtp_port = port;
            else if (key == "username") a.username = value;
            else if (key == "starttls") a.starttls = value == "1";
            else if (key == "ca_file") a.ca_file = value;
        }
        a.password = mail_account_.password;
        set_mail_account(std::move(a));
        return true;
    }

    // The message in the compose form, or nullopt (with a status message) if it is incomplete
    [[nodiscard]] std::optional<bos::mail::MailMessage> composed_message() {
        bos::mail::MailMessage msg;
        const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        msg.from = mail_from_buf_.data();
        msg.to = mail_to_buf_.data();
        msg.cc = mail_cc_buf_.data();
        msg.bcc = mail_bcc_buf_.data();
        msg.subject = mail_subj_buf_.data();
        msg.body_plain = mail_body_buf_.data();
        msg.in_reply_to = compose_in_reply_to_;
        msg.attachments = compose_attachments_;
        msg.timestamp_unix_ms = static_cast<uint64_t>(now);
        const auto own = bos::mail::mime::addresses(msg.from);
        const size_t salt = std::hash<std::string>{}(msg.to + msg.subject + msg.body_plain) ^ models_.mail_store->message_count();
        msg.message_id = "<" + std::to_string(now) + "." + std::to_string(salt) + "@" + (own.empty() ? "bos.local" : own[0].substr(own[0].rfind('@') + 1)) + ">";
        msg.is_read = true;
        msg.props["folder"] = "sent";
        if (bos::mail::mime::addresses(msg.to + "," + msg.cc + "," + msg.bcc).empty() || msg.subject.empty()) {
            set_mail_status("Error: Recipient and Subject required");
            return std::nullopt;
        }
        return msg;
    }

    // Files a message under Sent and empties the compose form
    void finish_composed_mail(bos::mail::MailMessage msg) {
        models_.mail_store->add_message(std::move(msg));
        for (size_t i = 0; i < mail_drafts_.size(); ++i) if (mail_drafts_[i].id == active_draft_id_) { mail_drafts_.erase(mail_drafts_.begin() + static_cast<std::ptrdiff_t>(i)); break; }
        clear_mail_compose();
    }

    void clear_mail_compose() {
        for (auto* buf : {&mail_to_buf_, &mail_cc_buf_, &mail_bcc_buf_}) buf->fill('\0');
        mail_subj_buf_.fill('\0');
        mail_body_buf_.fill('\0');
        compose_attachments_.clear();
        compose_in_reply_to_.clear();
        active_draft_id_ = 0;
        compose_mode_ = false;
    }

    bool attach_file_to_compose(const std::filesystem::path& path) {
        bos::mail::MailAttachmentVault vault;
        if (!vault.attach_file(0, path)) return false;
        const auto& a = vault.get_attachments(0).front();
        compose_attachments_.push_back({a.filename, a.mime_type, a.bytes});
        return true;
    }

    [[nodiscard]] bos::mail::ServerEndpoint smtp_endpoint() const {
        const auto& a = mail_account_;
        return {a.smtp_host, a.smtp_port, a.username.empty() ? a.address : a.username, a.password, a.starttls ? bos::mail::SecurityMode::StartTLS : bos::mail::SecurityMode::ImplicitTLS, a.ca_file};
    }
    [[nodiscard]] bos::mail::ServerEndpoint imap_endpoint() const {
        const auto& a = mail_account_;
        return {a.imap_host, a.imap_port, a.username.empty() ? a.address : a.username, a.password, a.starttls ? bos::mail::SecurityMode::StartTLS : bos::mail::SecurityMode::ImplicitTLS, a.ca_file};
    }

    // Files the composed message under Sent; with `over_network` it is sent first and
    // stays in the form if that fails.
    bool send_composed_mail(bool over_network = false) {
        if (!models_.mail_store) return false;
        auto msg = composed_message();
        if (!msg) return false;
        if (over_network) {
            bos::mail::SMTPClient client;
            if (!client.send_message(smtp_endpoint(), *msg)) {
                set_mail_status("Not sent: " + client.error());
                return false;
            }
        }
        finish_composed_mail(std::move(*msg));
        set_mail_status(over_network ? "Message sent" : "Message saved to Sent (.bos)");
        return true;
    }

    bool sync_remote_inbox() {
        if (!models_.mail_store) return false;
        bos::mail::IMAPClient client;
        const size_t before = models_.mail_store->message_count();
        const bool ok = client.sync_inbox(imap_endpoint(), *models_.mail_store);
        set_mail_status(ok ? std::to_string(models_.mail_store->message_count() - before) + " new message(s)" : "Could not fetch mail: " + client.error());
        return ok;
    }

    void set_mail_status(std::string_view text) { copy_to_buf(mail_status_buf_, text); }

    // --- Which message is meant: list positions and store positions differ once a filter is on ---
    [[nodiscard]] const bos::mail::MailMessage* selected_mail() const {
        const auto msgs = filtered_mail_messages();
        return msgs.empty() ? nullptr : msgs[std::min(selected_mail_idx_, msgs.size() - 1)];
    }
    [[nodiscard]] std::optional<size_t> selected_mail_store_index() const {
        const auto* m = selected_mail();
        return m == nullptr ? std::nullopt : std::optional(static_cast<size_t>(m - models_.mail_store->messages().data()));
    }
    void select_mail_by_store_index(size_t store_index) {
        const auto msgs = filtered_mail_messages();
        for (size_t i = 0; i < msgs.size(); ++i) {
            if (static_cast<size_t>(msgs[i] - models_.mail_store->messages().data()) == store_index) selected_mail_idx_ = i;
        }
    }

    // Sent by the user: filed as sent, or from the account's own address
    [[nodiscard]] bool is_own_mail(const bos::mail::MailMessage& m) const {
        if (const auto f = m.props.find("folder"); f != m.props.end()) return f->second == "sent";
        const auto self = bos::mail::mime::addresses(mail_from_buf_.data()), from = bos::mail::mime::addresses(m.from);
        return !self.empty() && !from.empty() && to_lower_copy(self[0]) == to_lower_copy(from[0]);
    }

    [[nodiscard]] bool mail_in_folder(size_t i, MailFolder folder) const {
        const auto& m = models_.mail_store->messages()[i];
        if (folder == MailFolder::Drafts) return false; // Drafts are not messages yet
        if (is_mail_archived(i) || folder == MailFolder::Archive) return is_mail_archived(i) && folder == MailFolder::Archive;
        if (folder == MailFolder::Starred) return is_mail_starred(i);
        const bool own = is_own_mail(m);
        if (folder == MailFolder::Sent) return own;
        return !own || to_lower_copy(m.to) == to_lower_copy(m.from); // Notes to self are incoming as well
    }

    // Stars, archive, priority, reminders, drafts etc. are saved inside the mail store
    void store_mail_properties() {
        if (!models_.mail_store) return;
        auto& msgs = models_.mail_store->messages();
        for (size_t i = 0; i < msgs.size(); ++i) {
            auto& p = msgs[i].props;
            const auto set = [&](const char* key, bool on, const std::string& value = "1") { if (on) p[key] = value; else p.erase(key); };
            set("star", is_mail_starred(i));
            set("archive", is_mail_archived(i));
            set("priority", mail_priority(i) != MailPriority::Normal, std::to_string(static_cast<int>(mail_priority(i))));
            const auto snooze = mail_snooze_reminder(i);
            set("snooze", snooze.has_value(), snooze.value_or(""));
            msgs[i].is_read = !is_mail_unread(i);
        }
        auto& d = models_.mail_store->properties();
        d.clear();
        d["signature"] = mail_signature_;
        bos::core::ByteWriter drafts;
        drafts.u32(static_cast<uint32_t>(mail_drafts_.size()));
        for (const auto& m : mail_drafts_) for (const auto* f : {&m.to, &m.subject, &m.body, &m.cc, &m.bcc}) drafts.str(*f);
        const auto draft_bytes = drafts.take();
        d["drafts"] = std::string(draft_bytes.begin(), draft_bytes.end());
        bos::core::ByteWriter contacts;
        contacts.u32(static_cast<uint32_t>(mail_contacts_.size()));
        for (const auto& c : mail_contacts_) { contacts.str(c.name); contacts.str(c.email); }
        const auto contact_bytes = contacts.take();
        d["contacts"] = std::string(contact_bytes.begin(), contact_bytes.end());
    }

    void load_mail_properties() {
        if (!models_.mail_store) return;
        starred_mail_indices_.clear();
        archived_mail_indices_.clear();
        mail_priorities_.clear();
        snoozed_mail_reminders_.clear();
        explicitly_read_mail_indices_.clear();
        explicitly_unread_mail_indices_.clear();
        mail_drafts_.clear();
        mail_contacts_.clear();
        selected_mail_idx_ = 0;
        const auto& msgs = models_.mail_store->messages();
        for (size_t i = 0; i < msgs.size(); ++i) {
            const auto& p = msgs[i].props;
            if (p.contains("star")) starred_mail_indices_.insert(i);
            if (p.contains("archive")) archived_mail_indices_.insert(i);
            if (const auto it = p.find("priority"); it != p.end()) mail_priorities_[i] = it->second == "1" ? MailPriority::High : MailPriority::Low;
            if (const auto it = p.find("snooze"); it != p.end()) snoozed_mail_reminders_[i] = it->second;
        }
        const auto& d = models_.mail_store->properties();
        mail_signature_ = bos::slides::property(d, "signature");
        const auto reader = [&](const std::string& text) { return bos::core::ByteReader({reinterpret_cast<const uint8_t*>(text.data()), text.size()}); };
        uint32_t n = 0;
        const std::string drafts = bos::slides::property(d, "drafts"), contacts = bos::slides::property(d, "contacts");
        if (auto in = reader(drafts); in.u32(n)) {
            for (uint32_t i = 0; i < n; ++i) {
                MailDraft m;
                if (!in.str(m.to) || !in.str(m.subject) || !in.str(m.body) || !in.str(m.cc) || !in.str(m.bcc)) break;
                m.id = next_draft_id_++;
                mail_drafts_.push_back(std::move(m));
            }
        }
        if (auto in = reader(contacts); in.u32(n)) {
            for (uint32_t i = 0; i < n; ++i) {
                MailContact c;
                if (!in.str(c.name) || !in.str(c.email)) break;
                mail_contacts_.push_back(std::move(c));
            }
        }
    }

    [[nodiscard]] std::string mail_status_message() const {
        return std::string(mail_status_buf_.data());
    }

    // --- Auto-Save & Crash-Recovery Snapshot Daemon (.bos Snapshots) ---
    void set_recovery_directory(std::filesystem::path dir) {
        recovery_daemon_.set_recovery_dir(std::move(dir));
        pending_crash_recovery_ = recovery_daemon_.has_unclean_shutdown_snapshot();
    }

    void set_autosave_interval_ms(uint32_t interval_ms) noexcept {
        recovery_daemon_.set_interval_ms(interval_ms);
    }

    [[nodiscard]] bool has_pending_crash_recovery() const noexcept {
        return pending_crash_recovery_;
    }

    bool write_autosave_snapshot() {
        if (pending_crash_recovery_) return false; // Would overwrite the snapshot that can still be restored
        bool ok = false;
        if (models_.word_doc) {
            ok |= recovery_daemon_.write_slot_with("word", [&](const auto& p) { return write_doc_bos(p, *models_.word_doc); });
        }
        ok |= recovery_daemon_.write_slot_with("sheets", [&](const auto& p) { return write_doc_bos(p, workbook_document()); });
        if (models_.slide_deck) {
            store_slide_properties();
            ok |= recovery_daemon_.write_slot_with("slides", [&](const auto& p) { return write_doc_bos(p, *models_.slide_deck); });
        }
        if (models_.mail_store) {
            store_mail_properties();
            ok |= recovery_daemon_.write_slot_with("mail", [&](const auto& p) { return write_doc_bos(p, *models_.mail_store); });
        }
        return ok;
    }

    bool tick_autosave_daemon(uint32_t dt_ms) {
        if (recovery_daemon_.tick(dt_ms)) {
            return write_autosave_snapshot();
        }
        return false;
    }

    // True if the automatic copy of the mail is encrypted and `password` does not open it.
    // Restoring without it would lose that mail: the next automatic copy replaces the file.
    [[nodiscard]] bool recovery_password_missing(const std::string& password) const {
        const auto path = recovery_daemon_.slot_path("mail");
        const auto header = bos::core::IGDCCodecBridge::read_header(path);
        if (!header || (header->flags & 2U) == 0) return false;
        bos::mail::MailStoreDocument probe;
        probe.set_encryption_key(password);
        return !read_doc_bos(path, probe);
    }

    bool recover_from_crash_snapshot() {
        bool restored = false;
        if (models_.word_doc) {
            if (recovery_daemon_.restore_slot_with("word", [&](const auto& p) { return read_doc_bos(p, *models_.word_doc); })) {
                sync_word_buffer_from_model();
                restored = true;
            }
        }
        if (recovery_daemon_.restore_slot_with("sheets", [&](const auto& p) {
            bos::sheets::WorkbookDocument wb;
            if (!read_doc_bos(p, wb)) return false;
            adopt_workbook(std::move(wb));
            return true;
        })) restored = true;
        if (models_.slide_deck && recovery_daemon_.restore_slot_with("slides", [&](const auto& p) { return read_doc_bos(p, *models_.slide_deck); })) {
            load_slide_properties();
            restored = true;
        }
        if (models_.mail_store && recovery_daemon_.restore_slot_with("mail", [&](const auto& p) { return read_doc_bos(p, *models_.mail_store); })) {
            load_mail_properties();
            restored = true;
        }
        if (restored) {
            pending_crash_recovery_ = false;
        }
        return restored;
    }

    void finish_clean_session() {
        recovery_daemon_.mark_clean_shutdown();
        pending_crash_recovery_ = false;
    }

    [[nodiscard]] uint64_t autosave_snapshot_count() const noexcept {
        return recovery_daemon_.snapshot_count();
    }

    // --- BriansWord Document Word-Wrap & Page Margin Preview Controls ---
    void set_word_wrap_enabled(bool enabled) noexcept {
        word_layout_.word_wrap_enabled = enabled;
    }

    [[nodiscard]] bool word_wrap_enabled() const noexcept {
        return word_layout_.word_wrap_enabled;
    }

    void set_word_page_margin(bos::word::PageMarginPreset preset) noexcept {
        word_layout_.margin_preset = preset;
    }

    [[nodiscard]] bos::word::PageMarginPreset word_page_margin() const noexcept {
        return word_layout_.margin_preset;
    }

    [[nodiscard]] size_t word_wrap_columns() const noexcept {
        return word_layout_.wrap_columns();
    }

    [[nodiscard]] std::vector<std::string> wrapped_word_lines() const {
        if (!models_.word_doc) return {};
        return bos::word::WordLayoutEngine::wrap_text(
            models_.word_doc->buffer().str(), word_layout_.wrap_columns());
    }

    // --- BriansWord Table of Contents Generator from Markdown Headings (#, ##, ###) ---
    [[nodiscard]] std::string build_word_toc_markdown() const {
        if (!models_.word_doc) return {};
        const std::string text = models_.word_doc->buffer().str();
        std::string toc;
        bool in_code = false;
        size_t pos = 0;

        while (pos <= text.size()) {
            const size_t nl = text.find('\n', pos);
            std::string_view line = (nl == std::string_view::npos) ? std::string_view(text).substr(pos)
                                                                   : std::string_view(text).substr(pos, nl - pos);
            while (!line.empty() && std::isspace(static_cast<unsigned char>(line.front()))) line.remove_prefix(1);
            while (!line.empty() && std::isspace(static_cast<unsigned char>(line.back()))) line.remove_suffix(1);

            if (line.starts_with("```")) {
                in_code = !in_code;
            } else if (!in_code) {
                int level = 0;
                std::string_view title;
                if (line.starts_with("### ")) { level = 3; title = line.substr(4); }
                else if (line.starts_with("## ")) { level = 2; title = line.substr(3); }
                else if (line.starts_with("# ")) { level = 1; title = line.substr(2); }

                if (level > 0 && !title.empty() && title != "Table of Contents") {
                    std::string slug;
                    for (unsigned char ch : title) {
                        if (std::isalnum(ch)) slug.push_back(static_cast<char>(std::tolower(ch)));
                        else if (ch == ' ' || ch == '-') slug.push_back('-');
                    }
                    toc.append(static_cast<size_t>((level - 1) * 2), ' ');
                    toc += "- [" + std::string(title) + "](#" + slug + ")\n";
                }
            }
            if (nl == std::string_view::npos) break;
            pos = nl + 1;
        }
        if (toc.empty()) return {};
        return "## Table of Contents\n" + toc + "\n";
    }

    bool insert_word_toc() {
        if (!models_.word_doc) return false;
        const std::string toc = build_word_toc_markdown();
        if (toc.empty()) return false;
        models_.word_doc->history().push_and_execute(
            std::make_unique<bos::core::InsertTextCommand>(*models_.word_doc, 0, toc)
        );
        word_caret_pos_ += toc.size();
        sync_word_buffer_from_model();
        return true;
    }

    // --- BriansWord Document Statistics HUD (Paragraphs, Sentences, & Reading Time) ---
    [[nodiscard]] bos::word::WordDocumentStats word_document_stats() const {
        if (!models_.word_doc) return {};
        return bos::word::WordLayoutEngine::compute_stats(models_.word_doc->buffer().str());
    }

    // --- BriansWord Find & Replace All with Undo/Redo Support ---
    size_t replace_all_word_occurrences(std::string_view find_str, std::string_view replace_str) {
        if (!models_.word_doc || find_str.empty()) return 0;
        std::string text = models_.word_doc->buffer().str();
        std::vector<size_t> positions;
        size_t pos = 0;
        while ((pos = text.find(find_str, pos)) != std::string::npos) {
            positions.push_back(pos);
            pos += find_str.size();
        }
        if (positions.empty()) return 0;

        std::string after = text;
        (void)bos::core::FindReplaceEngine::replace_all_in_string(after, find_str, replace_str);
        edit_word_text(after);
        word_caret_pos_ = std::min(word_caret_pos_, after.size());
        return positions.size();
    }

    // Changes the document to `after` as one undoable step
    void edit_word_text(std::string_view after) {
        if (!models_.word_doc) return;
        const std::string before = models_.word_doc->buffer().str();
        if (before == after) return;
        models_.word_doc->history().push_and_execute(bos::core::ReplaceTextCommand::between(*models_.word_doc, before, after));
        sync_word_buffer_from_model();
    }

    // --- BriansWord Print Preview & Pagination ---
    void set_word_print_preview(bool enabled) noexcept {
        word_print_preview_ = enabled;
        const size_t total = word_page_count();
        if (word_current_page_ >= total) {
            word_current_page_ = (total > 0) ? (total - 1) : 0;
        }
    }

    [[nodiscard]] bool word_print_preview() const noexcept {
        return word_print_preview_;
    }

    [[nodiscard]] std::vector<std::vector<std::string>> paginate_word_pages(size_t lines_per_page = 42) const {
        if (!models_.word_doc) return {{}};
        return bos::word::WordLayoutEngine::paginate(
            models_.word_doc->buffer().str(), word_layout_.wrap_columns(), lines_per_page);
    }

    [[nodiscard]] size_t word_page_count(size_t lines_per_page = 42) const {
        return paginate_word_pages(lines_per_page).size();
    }

    [[nodiscard]] size_t current_word_page() const noexcept {
        return word_current_page_;
    }

    void set_current_word_page(size_t page_idx, size_t lines_per_page = 42) {
        const size_t total = word_page_count(lines_per_page);
        if (total == 0) {
            word_current_page_ = 0;
        } else {
            word_current_page_ = std::min(page_idx, total - 1);
        }
    }

    bool insert_word_page_break() {
        if (!models_.word_doc) return false;
        const std::string brk = "\n---\n";
        models_.word_doc->history().push_and_execute(
            std::make_unique<bos::core::InsertTextCommand>(*models_.word_doc, word_caret_pos_, brk)
        );
        word_caret_pos_ += brk.size();
        sync_word_buffer_from_model();
        return true;
    }

    // --- BriansWord Export to Jupyter Notebook JSON (.ipynb) ---
    [[nodiscard]] std::string render_word_ipynb(std::string_view kernel_name = "python3") const {
        if (!models_.word_doc) return {};
        return bos::word::IpynbExporter::to_ipynb(models_.word_doc->buffer().str(), kernel_name);
    }

    bool export_word_ipynb(const std::filesystem::path& output_path,
                           std::string_view kernel_name = "python3") const {
        if (!models_.word_doc) return false;
        return bos::word::IpynbExporter::export_file(output_path, models_.word_doc->buffer().str(), kernel_name);
    }

    // --- BriansWord Export to Gemini Protocol Gemtext (.gmi) ---
    [[nodiscard]] std::string render_word_gemtext(std::string_view doc_title = "BriansWord Capsule") const {
        if (!models_.word_doc) return {};
        return bos::word::GemtextExporter::to_gemtext(models_.word_doc->buffer().str(), doc_title);
    }

    bool export_word_gemtext(const std::filesystem::path& output_path,
                             std::string_view doc_title = "BriansWord Capsule") const {
        if (!models_.word_doc) return false;
        return bos::word::GemtextExporter::export_file(output_path, models_.word_doc->buffer().str(), doc_title);
    }

    // --- BriansWord Export to Static Astro Markdown with YAML Frontmatter (.md) ---
    [[nodiscard]] std::string render_word_astro(std::string_view page_title = "BriansWord Page",
                                              std::string_view description = "Generated by BriansWord",
                                              std::string_view pub_date = "2026-12-28") const {
        if (!models_.word_doc) return {};
        return bos::word::AstroExporter::to_astro(models_.word_doc->buffer().str(), page_title, description, pub_date);
    }

    bool export_word_astro(const std::filesystem::path& output_path,
                           std::string_view page_title = "BriansWord Page",
                           std::string_view description = "Generated by BriansWord",
                           std::string_view pub_date = "2026-12-28") const {
        if (!models_.word_doc) return false;
        return bos::word::AstroExporter::export_file(output_path, models_.word_doc->buffer().str(), page_title, description, pub_date);
    }

    // --- BriansWord Export to Static Eleventy Markdown with YAML Frontmatter (.md) ---
    [[nodiscard]] std::string render_word_eleventy(std::string_view page_title = "BriansWord Page",
                                                   std::string_view layout = "layouts/post.njk",
                                                   std::string_view post_date = "2026-12-27") const {
        if (!models_.word_doc) return {};
        return bos::word::EleventyExporter::to_eleventy(models_.word_doc->buffer().str(), page_title, layout, post_date);
    }

    bool export_word_eleventy(const std::filesystem::path& output_path,
                              std::string_view page_title = "BriansWord Page",
                              std::string_view layout = "layouts/post.njk",
                              std::string_view post_date = "2026-12-27") const {
        if (!models_.word_doc) return false;
        return bos::word::EleventyExporter::export_file(output_path, models_.word_doc->buffer().str(), page_title, layout, post_date);
    }

    // --- BriansWord Export to Static Hugo Markdown with TOML Frontmatter (.md) ---
    [[nodiscard]] std::string render_word_hugo(std::string_view post_title = "BriansWord Page",
                                             std::string_view post_date = "2026-12-27T16:39:00-08:00",
                                             bool draft = false) const {
        if (!models_.word_doc) return {};
        return bos::word::HugoExporter::to_hugo(models_.word_doc->buffer().str(), post_title, post_date, draft);
    }

    bool export_word_hugo(const std::filesystem::path& output_path,
                          std::string_view post_title = "BriansWord Page",
                          std::string_view post_date = "2026-12-27T16:39:00-08:00",
                          bool draft = false) const {
        if (!models_.word_doc) return false;
        return bos::word::HugoExporter::export_file(output_path, models_.word_doc->buffer().str(), post_title, post_date, draft);
    }

    // --- BriansWord Export to Static Jekyll Markdown with Frontmatter (.md) ---
    [[nodiscard]] std::string render_word_jekyll(std::string_view post_title = "BriansWord Post",
                                               std::string_view layout = "post",
                                               std::string_view post_date = "2026-12-27 16:37:00 -0800") const {
        if (!models_.word_doc) return {};
        return bos::word::JekyllExporter::to_jekyll(models_.word_doc->buffer().str(), post_title, layout, post_date);
    }

    bool export_word_jekyll(const std::filesystem::path& output_path,
                            std::string_view post_title = "BriansWord Post",
                            std::string_view layout = "post",
                            std::string_view post_date = "2026-12-27 16:37:00 -0800") const {
        if (!models_.word_doc) return false;
        return bos::word::JekyllExporter::export_file(output_path, models_.word_doc->buffer().str(), post_title, layout, post_date);
    }

    // --- BriansWord Export to Static Docusaurus MDX (.mdx) ---
    [[nodiscard]] std::string render_word_mdx(std::string_view doc_title = "BriansWord Guide",
                                            int sidebar_position = 1) const {
        if (!models_.word_doc) return {};
        return bos::word::MdxExporter::to_mdx(models_.word_doc->buffer().str(), doc_title, sidebar_position);
    }

    bool export_word_mdx(const std::filesystem::path& output_path,
                         std::string_view doc_title = "BriansWord Guide",
                         int sidebar_position = 1) const {
        if (!models_.word_doc) return false;
        return bos::word::MdxExporter::export_file(output_path, models_.word_doc->buffer().str(), doc_title, sidebar_position);
    }

    // --- BriansWord Export to Static Reveal.js HTML5 Slide Deck (.html) ---
    [[nodiscard]] std::string render_word_reveal_html(std::string_view deck_title = "BriansWord Slide Deck") const {
        if (!models_.word_doc) return {};
        return bos::word::RevealHtmlExporter::to_reveal_html(models_.word_doc->buffer().str(), deck_title);
    }

    bool export_word_reveal_html(const std::filesystem::path& output_path,
                                 std::string_view deck_title = "BriansWord Slide Deck") const {
        if (!models_.word_doc) return false;
        return bos::word::RevealHtmlExporter::export_file(output_path, models_.word_doc->buffer().str(), deck_title);
    }

    // --- BriansWord Export to Single-File HTML5 Reader (.html) ---
    [[nodiscard]] std::string render_word_reader_html(std::string_view doc_title = "BriansWord Reader") const {
        if (!models_.word_doc) return {};
        return bos::word::ReaderHtmlExporter::to_reader_html(models_.word_doc->buffer().str(), doc_title);
    }

    bool export_word_reader_html(const std::filesystem::path& output_path,
                                 std::string_view doc_title = "BriansWord Reader") const {
        if (!models_.word_doc) return false;
        return bos::word::ReaderHtmlExporter::export_file(output_path, models_.word_doc->buffer().str(), doc_title);
    }

    // --- BriansWord Export to Typst Markup (.typ) ---
    [[nodiscard]] std::string render_word_typst(std::string_view doc_title = "BriansWord Document") const {
        if (!models_.word_doc) return {};
        return bos::word::TypstExporter::to_typst(models_.word_doc->buffer().str(), doc_title);
    }

    bool export_word_typst(const std::filesystem::path& output_path,
                           std::string_view doc_title = "BriansWord Document") const {
        if (!models_.word_doc) return false;
        return bos::word::TypstExporter::export_file(output_path, models_.word_doc->buffer().str(), doc_title);
    }

    // --- BriansWord Export to UNIX Man Page Troff Markup (.1) ---
    [[nodiscard]] std::string render_word_manpage(std::string_view page_title = "BRIANSWORD",
                                                    std::string_view section = "1") const {
        if (!models_.word_doc) return {};
        return bos::word::ManPageExporter::to_manpage(models_.word_doc->buffer().str(), page_title, section);
    }

    bool export_word_manpage(const std::filesystem::path& output_path,
                             std::string_view page_title = "BRIANSWORD",
                             std::string_view section = "1") const {
        if (!models_.word_doc) return false;
        return bos::word::ManPageExporter::export_file(output_path, models_.word_doc->buffer().str(), page_title, section);
    }

    // --- BriansWord Export to Perl Plain Old Documentation (.pod) ---
    [[nodiscard]] std::string render_word_pod(std::string_view doc_title = "BriansWord Document") const {
        if (!models_.word_doc) return {};
        return bos::word::PodExporter::to_pod(models_.word_doc->buffer().str(), doc_title);
    }

    bool export_word_pod(const std::filesystem::path& output_path,
                         std::string_view doc_title = "BriansWord Document") const {
        if (!models_.word_doc) return false;
        return bos::word::PodExporter::export_file(output_path, models_.word_doc->buffer().str(), doc_title);
    }

    // --- BriansWord Export to Creole Wiki Markup (.creole) ---
    [[nodiscard]] std::string render_word_creole(std::string_view doc_title = "BriansWord Document") const {
        if (!models_.word_doc) return {};
        return bos::word::CreoleExporter::to_creole(models_.word_doc->buffer().str(), doc_title);
    }

    bool export_word_creole(const std::filesystem::path& output_path,
                            std::string_view doc_title = "BriansWord Document") const {
        if (!models_.word_doc) return false;
        return bos::word::CreoleExporter::export_file(output_path, models_.word_doc->buffer().str(), doc_title);
    }

    // --- BriansWord Export to BBCode Forum Markup (.bbcode) ---
    [[nodiscard]] std::string render_word_bbcode(std::string_view doc_title = "BriansWord Document") const {
        if (!models_.word_doc) return {};
        return bos::word::BbCodeExporter::to_bbcode(models_.word_doc->buffer().str(), doc_title);
    }

    bool export_word_bbcode(const std::filesystem::path& output_path,
                            std::string_view doc_title = "BriansWord Document") const {
        if (!models_.word_doc) return false;
        return bos::word::BbCodeExporter::export_file(output_path, models_.word_doc->buffer().str(), doc_title);
    }

    // --- BriansWord Export to Textile Markup (.textile) ---
    [[nodiscard]] std::string render_word_textile(std::string_view doc_title = "BriansWord Document") const {
        if (!models_.word_doc) return {};
        return bos::word::TextileExporter::to_textile(models_.word_doc->buffer().str(), doc_title);
    }

    bool export_word_textile(const std::filesystem::path& output_path,
                             std::string_view doc_title = "BriansWord Document") const {
        if (!models_.word_doc) return false;
        return bos::word::TextileExporter::export_file(output_path, models_.word_doc->buffer().str(), doc_title);
    }

    // --- BriansWord Export to Org-Mode (.org) ---
    [[nodiscard]] std::string render_word_org(std::string_view doc_title = "BriansWord Document") const {
        if (!models_.word_doc) return {};
        return bos::word::OrgModeExporter::to_org(models_.word_doc->buffer().str(), doc_title);
    }

    bool export_word_org(const std::filesystem::path& output_path,
                         std::string_view doc_title = "BriansWord Document") const {
        if (!models_.word_doc) return false;
        return bos::word::OrgModeExporter::export_file(output_path, models_.word_doc->buffer().str(), doc_title);
    }

    // --- BriansWord Export to MediaWiki Markup (.wiki) ---
    [[nodiscard]] std::string render_word_mediawiki(std::string_view doc_title = "BriansWord Document") const {
        if (!models_.word_doc) return {};
        return bos::word::MediaWikiExporter::to_mediawiki(models_.word_doc->buffer().str(), doc_title);
    }

    bool export_word_mediawiki(const std::filesystem::path& output_path,
                               std::string_view doc_title = "BriansWord Document") const {
        if (!models_.word_doc) return false;
        return bos::word::MediaWikiExporter::export_file(output_path, models_.word_doc->buffer().str(), doc_title);
    }

    // --- BriansWord Export to reStructuredText (.rst) ---
    [[nodiscard]] std::string render_word_rst(std::string_view doc_title = "BriansWord Document") const {
        if (!models_.word_doc) return {};
        return bos::word::RstExporter::to_rst(models_.word_doc->buffer().str(), doc_title);
    }

    bool export_word_rst(const std::filesystem::path& output_path,
                         std::string_view doc_title = "BriansWord Document") const {
        if (!models_.word_doc) return false;
        return bos::word::RstExporter::export_file(output_path, models_.word_doc->buffer().str(), doc_title);
    }

    // --- BriansWord Export to AsciiDoc (.adoc) ---
    [[nodiscard]] std::string render_word_asciidoc(std::string_view doc_title = "BriansWord Document") const {
        if (!models_.word_doc) return {};
        return bos::word::AsciiDocExporter::to_asciidoc(models_.word_doc->buffer().str(), doc_title);
    }

    bool export_word_asciidoc(const std::filesystem::path& output_path,
                              std::string_view doc_title = "BriansWord Document") const {
        if (!models_.word_doc) return false;
        return bos::word::AsciiDocExporter::export_file(output_path, models_.word_doc->buffer().str(), doc_title);
    }

    // --- BriansWord Export to Clean XHTML Book Chapter (.xhtml) ---
    [[nodiscard]] std::string render_word_xhtml(std::string_view chapter_title = "Chapter 1") const {
        if (!models_.word_doc) return {};
        return bos::word::XhtmlBookExporter::to_xhtml(models_.word_doc->buffer().str(), chapter_title);
    }

    bool export_word_xhtml(const std::filesystem::path& output_path,
                           std::string_view chapter_title = "Chapter 1") const {
        if (!models_.word_doc) return false;
        return bos::word::XhtmlBookExporter::export_file(output_path, models_.word_doc->buffer().str(), chapter_title);
    }

    // --- BriansWord Export to LaTeX Source (.tex) ---
    [[nodiscard]] std::string render_word_latex(std::string_view doc_title = "BriansWord Document") const {
        if (!models_.word_doc) return {};
        return bos::word::LatexExporter::to_latex(models_.word_doc->buffer().str(), doc_title);
    }

    bool export_word_latex(const std::filesystem::path& output_path,
                           std::string_view doc_title = "BriansWord Document") const {
        if (!models_.word_doc) return false;
        return bos::word::LatexExporter::export_file(output_path, models_.word_doc->buffer().str(), doc_title);
    }

    // --- BriansWord Export to Rich Text Format (.rtf) ---
    [[nodiscard]] std::string render_word_rtf() const {
        if (!models_.word_doc) return {};
        return bos::word::RtfExporter::to_rtf(models_.word_doc->buffer().str());
    }

    bool export_word_rtf(const std::filesystem::path& output_path) const {
        if (!models_.word_doc) return false;
        return bos::word::RtfExporter::export_file(output_path, models_.word_doc->buffer().str());
    }

    // --- BriansWord Export to Markdown (.md) & Plain Text (.txt) ---
    [[nodiscard]] std::string render_word_plaintext() const {
        if (!models_.word_doc) return {};
        const std::string md = models_.word_doc->buffer().str();
        std::string out;
        out.reserve(md.size());

        size_t pos = 0;
        while (pos <= md.size()) {
            const size_t nl = md.find('\n', pos);
            std::string_view line = (nl == std::string_view::npos) ? std::string_view(md).substr(pos) : std::string_view(md).substr(pos, nl - pos);
            while (!line.empty() && (line.front() == '#' || line.front() == ' ' || line.front() == '>')) {
                if (line.front() == '#' || line.front() == '>') line.remove_prefix(1);
                else break;
            }
            while (!line.empty() && line.front() == ' ') line.remove_prefix(1);

            for (size_t i = 0; i < line.size(); ++i) {
                if (line[i] == '*' || line[i] == '`') continue;
                out.push_back(line[i]);
            }
            if (nl == std::string_view::npos) break;
            out.push_back('\n');
            pos = nl + 1;
        }
        return out;
    }

    bool export_word_markdown(const std::filesystem::path& output_path) const {
        if (!models_.word_doc) return false;
        std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const std::string md = models_.word_doc->buffer().str();
        out.write(md.data(), static_cast<std::streamsize>(md.size()));
        return out.good();
    }

    bool export_word_plaintext(const std::filesystem::path& output_path) const {
        if (!models_.word_doc) return false;
        std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        const std::string txt = render_word_plaintext();
        out.write(txt.data(), static_cast<std::streamsize>(txt.size()));
        return out.good();
    }

    // --- BriansWord Export to Standalone HTML5 ---
    [[nodiscard]] std::string render_word_html5(std::string_view doc_title = "BriansWord Document") const {
        if (!models_.word_doc) return {};
        return bos::word::HtmlExporter::to_html5(models_.word_doc->buffer().str(), doc_title);
    }

    bool export_word_html(const std::filesystem::path& output_path,
                          std::string_view doc_title = "BriansWord Document") const {
        if (!models_.word_doc) return false;
        return bos::word::HtmlExporter::export_file(output_path, models_.word_doc->buffer().str(), doc_title);
    }

    // --- BriansWord Table of Contents (TOC) Auto-Generator (# / ## / ###) ---
    [[nodiscard]] std::vector<bos::word::TocHeading> extract_word_toc_headings() const {
        if (!models_.word_doc) return {};
        return bos::word::MarkdownTocGenerator::extract_headings(models_.word_doc->buffer().str());
    }

    bool insert_word_table_of_contents() {
        if (!models_.word_doc) return false;
        const std::string toc = bos::word::MarkdownTocGenerator::build_toc_markdown(models_.word_doc->buffer().str());
        if (toc.empty()) return false;

        models_.word_doc->history().push_and_execute(
            std::make_unique<bos::core::InsertTextCommand>(*models_.word_doc, 0, toc)
        );
        word_caret_pos_ += toc.size();
        sync_word_buffer_from_model();
        return true;
    }

    // --- BriansMail CC / BCC Recipients Support in Compose Mode ---
    struct MailCcBccRecord {
        std::string cc;
        std::string bcc;
    };

    void set_mail_cc_bcc(std::string_view cc, std::string_view bcc) {
        copy_to_buf(mail_cc_buf_, cc);
        copy_to_buf(mail_bcc_buf_, bcc);
    }

    [[nodiscard]] const char* mail_cc_buffer() const noexcept {
        return mail_cc_buf_.data();
    }

    [[nodiscard]] const char* mail_bcc_buffer() const noexcept {
        return mail_bcc_buf_.data();
    }

    [[nodiscard]] std::optional<MailCcBccRecord> mail_cc_bcc_for_message(size_t store_msg_index) const {
        if (!models_.mail_store || store_msg_index >= models_.mail_store->message_count()) return std::nullopt;
        const auto& m = models_.mail_store->messages()[store_msg_index];
        if (m.cc.empty() && m.bcc.empty()) return std::nullopt;
        return MailCcBccRecord{m.cc, m.bcc};
    }

    // --- BriansMail Signature Auto-Append in Compose Mode ---
    [[nodiscard]] const char* mail_body_buffer() const noexcept { return mail_body_buf_.data(); }

    void set_mail_signature(std::string sig) {
        mail_signature_ = std::move(sig);
    }

    [[nodiscard]] const std::string& mail_signature() const noexcept {
        return mail_signature_;
    }

    void apply_mail_signature_to_compose() {
        if (mail_signature_.empty()) return;
        std::string body(mail_body_buf_.data());
        if (body.find(mail_signature_) == std::string::npos) {
            body += "\n\n--\n" + mail_signature_;
            copy_to_buf(mail_body_buf_, body);
        }
    }

    // --- BriansMail Message Body Find-and-Highlight Counter (count_selected_mail_matches()) ---
    void set_mail_body_find_query(std::string_view query) {
        mail_body_find_query_ = std::string(query);
        copy_to_buf(mail_body_find_buf_, mail_body_find_query_);
    }

    void clear_mail_body_find_query() noexcept {
        mail_body_find_query_.clear();
        mail_body_find_buf_[0] = '\0';
    }

    [[nodiscard]] const std::string& mail_body_find_query() const noexcept {
        return mail_body_find_query_;
    }

    [[nodiscard]] size_t count_selected_mail_matches() const {
        if (mail_body_find_query_.empty()) return 0;
        const auto msgs = filtered_mail_messages();
        if (msgs.empty()) return 0;
        const size_t idx = std::min(selected_mail_idx_, msgs.size() - 1);
        const auto* m = msgs[idx];
        if (!m) return 0;

        auto to_low = [](std::string_view sv) {
            std::string out(sv);
            std::transform(out.begin(), out.end(), out.begin(),
                           [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            return out;
        };

        const std::string needle = to_low(mail_body_find_query_);
        const std::string hay = to_low(m->subject) + "\n" + to_low(m->body_plain);
        size_t count = 0;
        size_t pos = 0;
        while ((pos = hay.find(needle, pos)) != std::string::npos) {
            ++count;
            pos += needle.size();
        }
        return count;
    }

    // --- BriansMail Message Read-Time / Word Count Estimate Badge (selected_mail_stats()) ---
    struct MailMessageStats {
        size_t word_count{0};
        size_t char_count{0};
        size_t reading_time_seconds{0};
        size_t reading_time_minutes{0};
    };

    [[nodiscard]] MailMessageStats selected_mail_stats() const {
        const auto msgs = filtered_mail_messages();
        if (msgs.empty()) return {};
        const size_t idx = std::min(selected_mail_idx_, msgs.size() - 1);
        const auto* m = msgs[idx];
        if (!m) return {};
        const auto ws_res = bos::word::WordLayoutEngine::compute_stats(m->body_plain);
        return MailMessageStats{
            ws_res.word_count,
            ws_res.char_count,
            ws_res.reading_time_seconds,
            ws_res.reading_time_minutes
        };
    }

    // --- BriansMail Message Export to EML / RFC-5322 Format (export_selected_mail_eml()) ---
    [[nodiscard]] std::string render_selected_mail_eml() const {
        const auto msgs = filtered_mail_messages();
        if (msgs.empty()) return {};
        const size_t idx = std::min(selected_mail_idx_, msgs.size() - 1);
        const auto* m = msgs[idx];
        if (!m) return {};

        return bos::mail::MIMEParser::build_rfc5322(*m, true);
    }

    bool export_selected_mail_eml(const std::filesystem::path& output_path) const {
        const std::string eml = render_selected_mail_eml();
        if (eml.empty()) return false;
        std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(eml.data(), static_cast<std::streamsize>(eml.size()));
        return out.good();
    }

    // --- BriansMail Message Export to Plain Text & Markdown ---
    [[nodiscard]] std::string render_selected_mail_markdown() const {
        const auto msgs = filtered_mail_messages();
        if (msgs.empty()) return {};
        const size_t idx = std::min(selected_mail_idx_, msgs.size() - 1);
        const auto* m = msgs[idx];
        if (!m) return {};
        std::string md;
        md += "# " + m->subject + "\n\n";
        md += "- **From:** " + m->from + "\n";
        md += "- **To:** " + m->to + "\n\n";
        md += "---\n\n";
        md += m->body_plain + "\n";
        return md;
    }

    [[nodiscard]] std::string render_selected_mail_text() const {
        const auto msgs = filtered_mail_messages();
        if (msgs.empty()) return {};
        const size_t idx = std::min(selected_mail_idx_, msgs.size() - 1);
        const auto* m = msgs[idx];
        if (!m) return {};
        std::string txt;
        txt += "Subject: " + m->subject + "\n";
        txt += "From: " + m->from + "\n";
        txt += "To: " + m->to + "\n\n";
        txt += m->body_plain + "\n";
        return txt;
    }

    bool export_selected_mail_markdown(const std::filesystem::path& output_path) const {
        const std::string md = render_selected_mail_markdown();
        if (md.empty()) return false;
        std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(md.data(), static_cast<std::streamsize>(md.size()));
        return out.good();
    }

    bool export_selected_mail_text(const std::filesystem::path& output_path) const {
        const std::string txt = render_selected_mail_text();
        if (txt.empty()) return false;
        std::ofstream out(output_path, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(txt.data(), static_cast<std::streamsize>(txt.size()));
        return out.good();
    }

    // --- BriansMail Message Cc / Bcc Recipient Toggle ---
    void set_mail_cc_bcc_visible(bool visible) noexcept {
        mail_cc_bcc_visible_ = visible;
    }

    [[nodiscard]] bool mail_cc_bcc_visible() const noexcept {
        return mail_cc_bcc_visible_;
    }

    void set_mail_cc_recipient(std::string_view cc) {
        copy_to_buf(mail_cc_buf_, cc);
        if (!cc.empty()) mail_cc_bcc_visible_ = true;
    }

    [[nodiscard]] std::string_view mail_cc_recipient() const noexcept {
        return std::string_view(mail_cc_buf_.data());
    }

    void set_mail_bcc_recipient(std::string_view bcc) {
        copy_to_buf(mail_bcc_buf_, bcc);
        if (!bcc.empty()) mail_cc_bcc_visible_ = true;
    }

    [[nodiscard]] std::string_view mail_bcc_recipient() const noexcept {
        return std::string_view(mail_bcc_buf_.data());
    }

    // --- BriansMail Message Batch Mark-All-As-Read Action (mark_all_filtered_mail_read()) ---
    size_t mark_all_filtered_mail_read() {
        if (!models_.mail_store) return 0;
        const auto visible = filtered_mail_messages();
        if (visible.empty()) return 0;

        std::unordered_set<const bos::mail::MailMessage*> vis_set(visible.begin(), visible.end());
        const auto all_msgs = models_.mail_store->search("");
        size_t marked_count = 0;

        for (size_t i = 0; i < all_msgs.size(); ++i) {
            if (vis_set.count(all_msgs[i]) > 0 && is_mail_unread(i)) {
                set_mail_unread(i, false);
                ++marked_count;
            }
        }
        return marked_count;
    }

    // --- BriansMail Message Subject Prefix Tagging (prefix_selected_mail_subject()) ---
    bool prefix_selected_mail_subject(std::string_view tag_label) {
        while (!tag_label.empty() && std::isspace(static_cast<unsigned char>(tag_label.front()))) tag_label.remove_prefix(1);
        while (!tag_label.empty() && std::isspace(static_cast<unsigned char>(tag_label.back()))) tag_label.remove_suffix(1);
        if (tag_label.empty()) return false;

        const auto msgs = filtered_mail_messages();
        if (msgs.empty()) return false;
        const size_t idx = std::min(selected_mail_idx_, msgs.size() - 1);
        auto* m = const_cast<bos::mail::MailMessage*>(msgs[idx]);
        if (!m) return false;

        std::string bracketed;
        if (tag_label.front() == '[' && tag_label.back() == ']') {
            bracketed = std::string(tag_label);
        } else {
            bracketed = "[" + std::string(tag_label) + "]";
        }

        if (!m->subject.starts_with(bracketed)) {
            m->subject = bracketed + " " + m->subject;
        }
        return true;
    }

    bool strip_selected_mail_subject_prefixes() {
        const auto msgs = filtered_mail_messages();
        if (msgs.empty()) return false;
        const size_t idx = std::min(selected_mail_idx_, msgs.size() - 1);
        auto* m = const_cast<bos::mail::MailMessage*>(msgs[idx]);
        if (!m) return false;

        std::string_view sv(m->subject);
        while (!sv.empty() && sv.front() == '[') {
            const size_t close_b = sv.find(']');
            if (close_b == std::string_view::npos) break;
            sv.remove_prefix(close_b + 1);
            while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) sv.remove_prefix(1);
        }
        m->subject = std::string(sv);
        return true;
    }

    // --- BriansMail Message Sender Domain Filter (set_mail_sender_domain_filter()) ---
    void set_mail_sender_domain_filter(std::string_view domain) {
        while (!domain.empty() && std::isspace(static_cast<unsigned char>(domain.front()))) domain.remove_prefix(1);
        while (!domain.empty() && std::isspace(static_cast<unsigned char>(domain.back()))) domain.remove_suffix(1);
        if (domain.empty()) {
            mail_sender_domain_filter_.clear();
        } else {
            std::string norm;
            if (domain.front() != '@') norm.push_back('@');
            norm.append(domain);
            std::transform(norm.begin(), norm.end(), norm.begin(),
                           [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            mail_sender_domain_filter_ = std::move(norm);
        }
        selected_mail_idx_ = 0;
    }

    void clear_mail_sender_domain_filter() noexcept {
        mail_sender_domain_filter_.clear();
        selected_mail_idx_ = 0;
    }

    [[nodiscard]] const std::string& mail_sender_domain_filter() const noexcept {
        return mail_sender_domain_filter_;
    }

    // --- BriansMail Message Thread Grouping / Conversation View Toggle ---
    void set_mail_thread_grouping(bool enabled) noexcept {
        mail_thread_grouping_ = enabled;
        selected_mail_idx_ = 0;
    }

    [[nodiscard]] bool mail_thread_grouping() const noexcept {
        return mail_thread_grouping_;
    }

    [[nodiscard]] static std::string normalize_mail_thread_subject(std::string_view subj) {
        while (true) {
            while (!subj.empty() && std::isspace(static_cast<unsigned char>(subj.front()))) subj.remove_prefix(1);
            if (subj.size() >= 3 && (subj[0] == 'R' || subj[0] == 'r') && (subj[1] == 'E' || subj[1] == 'e') && subj[2] == ':') {
                subj.remove_prefix(3);
            } else if (subj.size() >= 4 && (subj[0] == 'F' || subj[0] == 'f') && (subj[1] == 'W' || subj[1] == 'w') &&
                       (subj[2] == 'D' || subj[2] == 'd') && subj[3] == ':') {
                subj.remove_prefix(4);
            } else {
                break;
            }
        }
        while (!subj.empty() && std::isspace(static_cast<unsigned char>(subj.back()))) subj.remove_suffix(1);
        std::string out(subj);
        std::transform(out.begin(), out.end(), out.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        return out;
    }

    [[nodiscard]] size_t mail_thread_count_for_subject(std::string_view subj) const {
        if (!models_.mail_store) return 0;
        const std::string key = normalize_mail_thread_subject(subj);
        size_t count = 0;
        for (const auto* m : models_.mail_store->search("")) {
            if (m && normalize_mail_thread_subject(m->subject) == key) ++count;
        }
        return count;
    }

    // --- BriansMail Message Quick-Reply Templates (apply_mail_quick_reply()) ---
    enum class MailQuickReplyPreset : uint8_t {
        AcknowledgedGo  = 0,
        HoldReview      = 1,
        ApprovedSignOff = 2,
        Custom          = 3
    };

    void set_custom_mail_quick_reply(std::string template_text) {
        custom_mail_quick_reply_ = std::move(template_text);
    }

    [[nodiscard]] const std::string& custom_mail_quick_reply() const noexcept {
        return custom_mail_quick_reply_;
    }

    bool apply_mail_quick_reply(MailQuickReplyPreset preset) {
        std::string snippet;
        if (preset == MailQuickReplyPreset::AcknowledgedGo) {
            snippet = "Copy that — telemetry verified GO. Proceeding with nominal timeline.";
        } else if (preset == MailQuickReplyPreset::HoldReview) {
            snippet = "Requesting a brief hold to review latest telemetry before proceeding.";
        } else if (preset == MailQuickReplyPreset::ApprovedSignOff) {
            snippet = "Approved and signed off. Ready for next phase.";
        } else {
            snippet = custom_mail_quick_reply_;
        }
        if (snippet.empty()) return false;

        if (!reply_to_selected_mail()) {
            const std::string existing(mail_body_buf_.data());
            copy_to_buf(mail_body_buf_, existing.empty() ? snippet : (snippet + "\n\n" + existing));
            apply_mail_signature_to_compose();
            return true;
        }

        const std::string thread_body(mail_body_buf_.data());
        copy_to_buf(mail_body_buf_, snippet + "\n\n" + thread_body);
        return true;
    }

    // --- BriansMail Message Snooze / Follow-Up Reminder Tag ---
    void snooze_mail_message(size_t store_msg_index, std::string reminder_label = "Tomorrow 09:00") {
        snoozed_mail_reminders_[store_msg_index] = std::move(reminder_label);
    }

    void unsnooze_mail_message(size_t store_msg_index) {
        snoozed_mail_reminders_.erase(store_msg_index);
    }

    [[nodiscard]] std::optional<std::string> mail_snooze_reminder(size_t store_msg_index) const {
        const auto it = snoozed_mail_reminders_.find(store_msg_index);
        if (it == snoozed_mail_reminders_.end()) return std::nullopt;
        return it->second;
    }

    // --- BriansMail Message Archive Folder (MailFolder::Archive) & Archive Toggle ---
    void toggle_mail_archived(size_t store_msg_index) {
        if (archived_mail_indices_.count(store_msg_index) > 0) {
            archived_mail_indices_.erase(store_msg_index);
        } else {
            archived_mail_indices_.insert(store_msg_index);
        }
    }

    [[nodiscard]] bool is_mail_archived(size_t store_msg_index) const {
        return archived_mail_indices_.count(store_msg_index) > 0;
    }

    // --- BriansMail Folder Message Count Badges (Inbox (N), Starred (N), Sent (N), Drafts (N)) ---
    [[nodiscard]] size_t mail_folder_count(MailFolder folder) const {
        if (folder == MailFolder::Drafts) {
            return mail_drafts_.size();
        }
        if (!models_.mail_store) return 0;
        size_t cnt = 0;
        for (size_t i = 0; i < models_.mail_store->message_count(); ++i) cnt += mail_in_folder(i, folder) ? 1U : 0U;
        return cnt;
    }

    [[nodiscard]] std::string mail_folder_badge_label(MailFolder folder) const {
        const char* base = (folder == MailFolder::Inbox) ? "Inbox"
                         : (folder == MailFolder::Starred) ? "Starred"
                         : (folder == MailFolder::Sent) ? "Sent" : (folder == MailFolder::Archive) ? "Archive" : "Drafts";
        return std::string(base) + " (" + std::to_string(mail_folder_count(folder)) + ")";
    }

    // --- BriansMail Message Priority Flag (High / Normal / Low) & Priority Filter ---
    enum class MailPriority : uint8_t {
        Normal = 0,
        High   = 1,
        Low    = 2
    };

    enum class MailPriorityFilter : uint8_t {
        All        = 0,
        HighOnly   = 1,
        NormalOnly = 2,
        LowOnly    = 3
    };

        // --- BriansMail Message Priority Auto-Tagging Rules (apply_mail_auto_priority_rules()) ---
    struct MailAutoPriorityRule {
        std::string keyword;
        MailPriority priority{MailPriority::High};
    };

    void add_mail_auto_priority_rule(std::string keyword, MailPriority priority) {
        if (keyword.empty()) return;
        mail_auto_priority_rules_.push_back(MailAutoPriorityRule{std::move(keyword), priority});
    }

    void clear_mail_auto_priority_rules() noexcept {
        mail_auto_priority_rules_.clear();
    }

    [[nodiscard]] const std::vector<MailAutoPriorityRule>& mail_auto_priority_rules() const noexcept {
        return mail_auto_priority_rules_;
    }

    // --- BriansMail Message Priority Color-Coded Badge Pill (mail_priority_argb()) ---
    [[nodiscard]] uint32_t mail_priority_argb(size_t store_msg_index) const {
        const auto p = mail_priority(store_msg_index);
        if (p == MailPriority::High) return 0xFFEF4444U;
        if (p == MailPriority::Low)  return 0xFF94A3B8U;
        return 0xFF38BDF8U;
    }

    [[nodiscard]] std::string_view mail_priority_label(size_t store_msg_index) const {
        const auto p = mail_priority(store_msg_index);
        if (p == MailPriority::High) return "HIGH";
        if (p == MailPriority::Low)  return "LOW";
        return "NORMAL";
    }

    [[nodiscard]] uint32_t selected_mail_priority_argb() const {
        if (!models_.mail_store) return 0xFF38BDF8U;
        const auto visible = filtered_mail_messages();
        if (visible.empty()) return 0xFF38BDF8U;
        const size_t vis_idx = std::min(selected_mail_idx_, visible.size() - 1);
        const auto all_msgs = models_.mail_store->search("");
        for (size_t i = 0; i < all_msgs.size(); ++i) {
            if (all_msgs[i] == visible[vis_idx]) return mail_priority_argb(i);
        }
        return 0xFF38BDF8U;
    }

    size_t apply_mail_auto_priority_rules() {
        if (!models_.mail_store) return 0;
        const auto all_msgs = models_.mail_store->search("");
        std::vector<MailAutoPriorityRule> rules = mail_auto_priority_rules_;
        if (rules.empty()) {
            rules.push_back(MailAutoPriorityRule{"urgent", MailPriority::High});
            rules.push_back(MailAutoPriorityRule{"t-0", MailPriority::High});
            rules.push_back(MailAutoPriorityRule{"fyi", MailPriority::Low});
        }

        auto to_low = [](std::string_view sv) {
            std::string out(sv);
            std::transform(out.begin(), out.end(), out.begin(),
                           [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            return out;
        };

        size_t tagged = 0;
        for (size_t i = 0; i < all_msgs.size(); ++i) {
            const auto* m = all_msgs[i];
            if (!m) continue;
            const std::string hay = to_low(m->subject) + "\n" + to_low(m->body_plain);
            for (const auto& rule : rules) {
                const std::string needle = to_low(rule.keyword);
                if (!needle.empty() && hay.find(needle) != std::string::npos) {
                    set_mail_priority(i, rule.priority);
                    ++tagged;
                    break;
                }
            }
        }
        return tagged;
    }

void set_mail_priority(size_t store_msg_index, MailPriority priority) {
        if (priority == MailPriority::Normal) {
            mail_priorities_.erase(store_msg_index);
        } else {
            mail_priorities_[store_msg_index] = priority;
        }
    }

    [[nodiscard]] MailPriority mail_priority(size_t store_msg_index) const {
        const auto it = mail_priorities_.find(store_msg_index);
        return (it != mail_priorities_.end()) ? it->second : MailPriority::Normal;
    }

    void set_mail_priority_filter(MailPriorityFilter filter) noexcept {
        active_mail_priority_filter_ = filter;
        selected_mail_idx_ = 0;
    }

    [[nodiscard]] MailPriorityFilter mail_priority_filter() const noexcept {
        return active_mail_priority_filter_;
    }

    // --- BriansMail Drafts Folder & Auto-Save Drafts ---
    struct MailDraft {
        uint64_t id{0};
        std::string to;
        std::string subject;
        std::string body;
        std::string cc{};
        std::string bcc{};
    };

    void set_mail_compose_fields(std::string_view to, std::string_view subject, std::string_view body) {
        compose_mode_ = true;
        copy_to_buf(mail_to_buf_, to);
        copy_to_buf(mail_subj_buf_, subject);
        copy_to_buf(mail_body_buf_, body);
    }

    size_t save_mail_draft() {
        const std::string to_str(mail_to_buf_.data());
        const std::string subj_str(mail_subj_buf_.data());
        const std::string body_str(mail_body_buf_.data());
        if (to_str.empty() && subj_str.empty() && body_str.empty()) {
            return mail_drafts_.size();
        }

        if (active_draft_id_ != 0) {
            for (size_t i = 0; i < mail_drafts_.size(); ++i) {
                if (mail_drafts_[i].id == active_draft_id_) {
                    mail_drafts_[i].to = to_str;
                    mail_drafts_[i].subject = subj_str;
                    mail_drafts_[i].body = body_str;
                    mail_drafts_[i].cc = mail_cc_buf_.data();
                    mail_drafts_[i].bcc = mail_bcc_buf_.data();
                    return i;
                }
            }
        }

        const uint64_t new_id = next_draft_id_++;
        active_draft_id_ = new_id;
        mail_drafts_.push_back(MailDraft{new_id, to_str, subj_str, body_str, mail_cc_buf_.data(), mail_bcc_buf_.data()});
        return mail_drafts_.size() - 1;
    }

    bool load_mail_draft(size_t draft_idx) {
        if (draft_idx >= mail_drafts_.size()) return false;
        const auto& d = mail_drafts_[draft_idx];
        active_draft_id_ = d.id;
        compose_mode_ = true;
        copy_to_buf(mail_to_buf_, d.to);
        copy_to_buf(mail_subj_buf_, d.subject);
        copy_to_buf(mail_body_buf_, d.body);
        copy_to_buf(mail_cc_buf_, d.cc);
        copy_to_buf(mail_bcc_buf_, d.bcc);
        return true;
    }

    bool delete_mail_draft(size_t draft_idx) {
        if (draft_idx >= mail_drafts_.size()) return false;
        if (mail_drafts_[draft_idx].id == active_draft_id_) {
            active_draft_id_ = 0;
        }
        mail_drafts_.erase(mail_drafts_.begin() + static_cast<std::ptrdiff_t>(draft_idx));
        return true;
    }

    [[nodiscard]] const std::vector<MailDraft>& mail_drafts() const noexcept {
        return mail_drafts_;
    }

    [[nodiscard]] size_t mail_drafts_count() const noexcept {
        return mail_drafts_.size();
    }

    // --- BriansMail Reply / Forward Thread Pre-Fill ---
    bool reply_to_selected_mail() {
        const auto msgs = filtered_mail_messages();
        if (msgs.empty()) return false;
        const size_t idx = std::min(selected_mail_idx_, msgs.size() - 1);
        const auto* m = msgs[idx];
        if (!m) return false;

        compose_mode_ = true;
        copy_to_buf(mail_to_buf_, m->from);
        const std::string subj = to_lower_copy(m->subject).starts_with("re:")
            ? m->subject
            : ("Re: " + m->subject);
        copy_to_buf(mail_subj_buf_, subj);
        compose_in_reply_to_ = m->message_id;
        std::string quoted = "\n\n" + (m->timestamp_unix_ms != 0 ? "On " + bos::mail::mime::format_date(m->timestamp_unix_ms) + ", " : std::string()) + m->from + " wrote:\n> ";
        for (char c : m->body_plain) { quoted.push_back(c); if (c == '\n') quoted += "> "; }
        copy_to_buf(mail_body_buf_, quoted);
        apply_mail_signature_to_compose();
        return true;
    }

    bool forward_selected_mail() {
        const auto msgs = filtered_mail_messages();
        if (msgs.empty()) return false;
        const size_t idx = std::min(selected_mail_idx_, msgs.size() - 1);
        const auto* m = msgs[idx];
        if (!m) return false;

        compose_mode_ = true;
        copy_to_buf(mail_to_buf_, "");
        const std::string subj = to_lower_copy(m->subject).starts_with("fwd:")
            ? m->subject
            : ("Fwd: " + m->subject);
        copy_to_buf(mail_subj_buf_, subj);
        const std::string fwd_body = "\n\n---------- Forwarded message ----------\nFrom: " + m->from +
                                     "\nSubject: " + m->subject + "\n\n" + m->body_plain;
        copy_to_buf(mail_body_buf_, fwd_body);
        compose_in_reply_to_.clear();
        compose_attachments_ = m->attachments;
        apply_mail_signature_to_compose();
        return true;
    }

    // --- BriansMail Contact Address Book Auto-Complete ---
    struct MailContact {
        std::string name;
        std::string email;
    };

    void add_mail_contact(std::string name, std::string email) {
        for (auto& c : mail_contacts_) {
            if (to_lower_copy(c.email) == to_lower_copy(email)) {
                c.name = std::move(name);
                return;
            }
        }
        mail_contacts_.push_back(MailContact{std::move(name), std::move(email)});
    }

    [[nodiscard]] std::vector<MailContact> suggest_mail_recipients(std::string_view prefix) const {
        const std::string q = to_lower_copy(prefix);
        std::vector<MailContact> merged = mail_contacts_;

        if (models_.mail_store) {
            for (const auto* m : models_.mail_store->search("")) {
                if (!m) continue;
                std::vector<std::string> known = bos::mail::mime::addresses(m->from);
                for (auto& a : bos::mail::mime::addresses(m->to + "," + m->cc)) known.push_back(std::move(a));
                for (const auto& addr : known) {
                    const bool exists = std::any_of(merged.begin(), merged.end(), [&](const MailContact& c) {
                        return to_lower_copy(c.email) == to_lower_copy(addr);
                    });
                    if (!exists) merged.push_back(MailContact{"", addr});
                }
            }
        }

        std::vector<MailContact> matches;
        for (const auto& c : merged) {
            if (q.empty() ||
                to_lower_copy(c.email).find(q) != std::string::npos ||
                to_lower_copy(c.name).find(q) != std::string::npos) {
                matches.push_back(c);
            }
        }
        return matches;
    }

    void apply_mail_recipient_suggestion(std::string_view email) {
        copy_to_buf(mail_to_buf_, email);
    }

    // --- BriansMail Unread / Read Status Toggle & Unread Badge Counter ---
    void set_mail_unread(size_t store_msg_index, bool unread) {
        if (unread) {
            explicitly_read_mail_indices_.erase(store_msg_index);
            explicitly_unread_mail_indices_.insert(store_msg_index);
        } else {
            explicitly_unread_mail_indices_.erase(store_msg_index);
            explicitly_read_mail_indices_.insert(store_msg_index);
        }
    }

    void toggle_mail_unread(size_t store_msg_index) {
        set_mail_unread(store_msg_index, !is_mail_unread(store_msg_index));
    }

    [[nodiscard]] bool is_mail_unread(size_t store_msg_index) const {
        if (explicitly_read_mail_indices_.find(store_msg_index) != explicitly_read_mail_indices_.end()) {
            return false;
        }
        if (explicitly_unread_mail_indices_.find(store_msg_index) != explicitly_unread_mail_indices_.end()) {
            return true;
        }
        if (!models_.mail_store) return false;
        if (store_msg_index >= models_.mail_store->message_count()) return false;
        const auto& m = models_.mail_store->messages()[store_msg_index];
        return !m.is_read && !is_own_mail(m);
    }

    void mark_all_mail_read() {
        if (!models_.mail_store) return;
        const auto all_msgs = models_.mail_store->search("");
        for (size_t i = 0; i < all_msgs.size(); ++i) {
            set_mail_unread(i, false);
        }
    }

    [[nodiscard]] size_t unread_mail_count(MailFolder folder) const {
        if (!models_.mail_store) return 0;
        size_t count = 0;
        for (size_t i = 0; i < models_.mail_store->message_count(); ++i) count += mail_in_folder(i, folder) && is_mail_unread(i) ? 1U : 0U;
        return count;
    }

    void set_mail_folder(MailFolder folder) noexcept {
        active_mail_folder_ = folder;
        selected_mail_idx_ = 0;
    }

    [[nodiscard]] MailFolder mail_folder() const noexcept {
        return active_mail_folder_;
    }

    void set_mail_starred(size_t store_msg_index, bool starred) {
        if (starred) starred_mail_indices_.insert(store_msg_index);
        else starred_mail_indices_.erase(store_msg_index);
    }

    void toggle_mail_starred(size_t store_msg_index) {
        if (is_mail_starred(store_msg_index)) starred_mail_indices_.erase(store_msg_index);
        else starred_mail_indices_.insert(store_msg_index);
    }

    [[nodiscard]] bool is_mail_starred(size_t store_msg_index) const {
        return starred_mail_indices_.find(store_msg_index) != starred_mail_indices_.end();
    }

    [[nodiscard]] std::vector<const bos::mail::MailMessage*> filtered_mail_messages() const {
        std::vector<const bos::mail::MailMessage*> out;
        if (!models_.mail_store || active_mail_folder_ == MailFolder::Drafts) return out;

        const auto& all = models_.mail_store->messages();
        const std::string needle = to_lower_copy(mail_search_buf_.data());
        std::vector<size_t> order;
        for (size_t i = 0; i < all.size(); ++i) {
            const auto& m = all[i];
            if (!mail_in_folder(i, active_mail_folder_)) continue;
            if (!needle.empty() && to_lower_copy(m.subject + "\n" + m.from + "\n" + m.to + "\n" + m.body_plain).find(needle) == std::string::npos) continue;
            if (!mail_sender_domain_filter_.empty()) {
                const auto from = bos::mail::mime::addresses(m.from);
                if (from.empty() || !to_lower_copy(from[0]).ends_with(mail_sender_domain_filter_)) continue;
            }
            const MailPriority p = mail_priority(i);
            if (active_mail_priority_filter_ == MailPriorityFilter::HighOnly && p != MailPriority::High) continue;
            if (active_mail_priority_filter_ == MailPriorityFilter::NormalOnly && p != MailPriority::Normal) continue;
            if (active_mail_priority_filter_ == MailPriorityFilter::LowOnly && p != MailPriority::Low) continue;
            order.push_back(i);
        }
        // Newest first; messages without a date keep their place behind the dated ones
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return all[a].timestamp_unix_ms > all[b].timestamp_unix_ms; });
        std::unordered_set<std::string> seen_threads;
        for (size_t i : order) {
            if (mail_thread_grouping_ && !seen_threads.insert(normalize_mail_thread_subject(all[i].subject)).second) continue;
            out.push_back(&all[i]);
        }
        return out;
    }

    // --- Unified Global Search (Cmd+Shift+F) Across Word, Sheets, Slides, & Mail ---
    struct GlobalSearchHit {
        ActiveApp app{ActiveApp::Word};
        std::string app_badge;
        std::string location;
        std::string snippet;
        size_t primary_index{0};
        uint32_t secondary_col{0};
        size_t tertiary_row{0};
    };

    void open_global_search(std::string_view initial_query = "") {
        global_search_open_ = true;
        if (!initial_query.empty()) {
            copy_to_buf(global_search_buf_, initial_query);
        }
        refresh_global_search_results();
    }

    void close_global_search() noexcept {
        global_search_open_ = false;
    }

    [[nodiscard]] bool is_global_search_open() const noexcept {
        return global_search_open_;
    }

    [[nodiscard]] std::vector<GlobalSearchHit> search_all_apps(std::string_view query, size_t max_hits = 32) const {
        std::vector<GlobalSearchHit> hits;
        if (query.empty()) return hits;

        const std::string q_low = to_lower_copy(query);

        if (models_.word_doc) {
            const std::string text = models_.word_doc->buffer().str();
            const std::string t_low = to_lower_copy(text);
            size_t pos = t_low.find(q_low);
            if (pos != std::string::npos) {
                const size_t snip_start = (pos > 16) ? (pos - 16) : 0;
                const size_t snip_len = std::min<size_t>(48, text.size() - snip_start);
                hits.push_back({
                    ActiveApp::Word,
                    "WORD",
                    "Offset " + std::to_string(pos),
                    text.substr(snip_start, snip_len),
                    pos, 0, 0
                });
            }
        }

        for (size_t s_idx = 0; s_idx < workbook_.sheet_count() && hits.size() < max_hits; ++s_idx) {
            const auto& tab = workbook_.sheets()[s_idx];
            tab.store.for_each_cell([&](uint32_t c, size_t r, const bos::sheets::CellValue&) {
                if (hits.size() >= max_hits) return;
                const std::string shown = format_sheet_cell_display(s_idx, c, r), text = inspect_workbook_cell_text(s_idx, c, r);
                if (to_lower_copy(shown).find(q_low) == std::string::npos && to_lower_copy(text).find(q_low) == std::string::npos) return;
                hits.push_back({ActiveApp::Sheets, "SHEETS", tab.name + "!" + format_cell_coord(c, r), shown == text ? shown : shown + "  " + text, s_idx, c, r});
            });
        }

        if (models_.slide_deck) {
            const auto& slides = models_.slide_deck->slides();
            for (size_t i = 0; i < slides.size() && hits.size() < max_hits; ++i) {
                std::string notes_txt;
                auto nit = slide_speaker_notes_.find(i);
                if (nit != slide_speaker_notes_.end()) notes_txt = nit->second;

                std::string elem_txt;
                for (const auto& el : slides[i].elements) {
                    if (!el.content.empty()) elem_txt += el.content + " ";
                }
                const std::string combined = slides[i].title + " " + elem_txt + " " + notes_txt;
                if (to_lower_copy(combined).find(q_low) != std::string::npos) {
                    hits.push_back({
                        ActiveApp::Slides,
                        "SLIDES",
                        "Slide " + std::to_string(i + 1) + ": " + slides[i].title,
                        !elem_txt.empty() ? elem_txt : notes_txt,
                        i, 0, 0
                    });
                }
            }
        }

        if (models_.mail_store) {
            const auto msgs = models_.mail_store->search(query);
            for (size_t k = 0; k < msgs.size() && hits.size() < max_hits; ++k) {
                const size_t i = static_cast<size_t>(msgs[k] - models_.mail_store->messages().data());
                hits.push_back({
                    ActiveApp::Mail,
                    "MAIL",
                    msgs[k]->subject,
                    msgs[k]->from + " - " + msgs[k]->body_plain.substr(0, 40),
                    i, 0, 0
                });
            }
        }

        return hits;
    }

    void refresh_global_search_results() {
        global_search_hits_ = search_all_apps(global_search_buf_.data());
    }

    [[nodiscard]] const std::vector<GlobalSearchHit>& global_search_results() const noexcept {
        return global_search_hits_;
    }

    void jump_to_global_hit(const GlobalSearchHit& hit) {
        switch_workspace(hit.app);
        if (hit.app == ActiveApp::Word && models_.word_doc) {
            word_caret_pos_ = std::min(hit.primary_index, models_.word_doc->buffer().str().size());
        } else if (hit.app == ActiveApp::Sheets) {
            (void)select_sheet_tab(hit.primary_index);
            select_sheet_cell(hit.secondary_col, hit.tertiary_row);
        } else if (hit.app == ActiveApp::Slides) {
            select_slide_with_transition(hit.primary_index);
        } else if (hit.app == ActiveApp::Mail) {
            set_mail_search_query("");
            clear_mail_sender_domain_filter();
            active_mail_priority_filter_ = MailPriorityFilter::All;
            for (const auto folder : {MailFolder::Inbox, MailFolder::Sent, MailFolder::Archive}) {
                if (hit.primary_index < models_.mail_store->message_count() && mail_in_folder(hit.primary_index, folder)) { set_mail_folder(folder); break; }
            }
            select_mail_by_store_index(hit.primary_index);
        }
        close_global_search();
    }

    // --- BriansMail Attachment Packing & Extraction (.bos / IGDC Encrypted Vault) ---
    bool attach_file_to_mail(uint64_t message_id,
                             const std::filesystem::path& filepath,
                             std::string mime_type = "") {
        return mail_attachments_.attach_file(message_id, filepath, std::move(mime_type));
    }

    void attach_bytes_to_mail(uint64_t message_id,
                              std::string filename,
                              std::vector<uint8_t> bytes,
                              std::string mime_type = "application/octet-stream") {
        mail_attachments_.attach_bytes(message_id, std::move(filename), std::move(bytes), std::move(mime_type));
    }

    [[nodiscard]] const std::vector<bos::mail::PackedMailAttachment>& mail_attachments_for(uint64_t message_id) const noexcept {
        return mail_attachments_.get_attachments(message_id);
    }

    bool extract_mail_attachment(uint64_t message_id,
                                 size_t attachment_idx,
                                 const std::filesystem::path& output_path) const {
        return mail_attachments_.extract_to_file(message_id, attachment_idx, output_path);
    }

    bool save_mail_attachments_bos(const std::filesystem::path& filepath) const {
        return write_doc_bos(filepath, mail_attachments_);
    }

    bool open_mail_attachments_bos(const std::filesystem::path& filepath) {
        return read_doc_bos(filepath, mail_attachments_);
    }

    // --- Export BriansSheets Live Chart directly into BriansSlides as Vector Chart Element ---
    bool export_live_chart_to_slide(bool create_new_slide_if_empty = true) {
        if (!live_chart_enabled_ || live_chart_.points.empty() || !models_.slide_deck) {
            return false;
        }
        sync_live_charts();

        // A slide that already shows something is left alone: the chart would cover it
        if (create_new_slide_if_empty && (models_.slide_deck->slides().empty() ||
            !models_.slide_deck->slides()[std::min(active_slide_idx_, models_.slide_deck->slides().size() - 1)].elements.empty())) {
            active_slide_idx_ = add_new_slide(live_chart_.title);
        }
        if (models_.slide_deck->slides().empty()) return false;

        const size_t target_idx = std::min(active_slide_idx_, models_.slide_deck->slides().size() - 1);
        const char* kind_tag = (live_chart_.kind == bos::sheets::LiveChartKind::Bar) ? "BAR"
                             : (live_chart_.kind == bos::sheets::LiveChartKind::Line) ? "LINE" : "PIE";

        std::string payload = std::string("CHART|") + kind_tag + "|" + live_chart_.title + "|";
        for (size_t i = 0; i < live_chart_.points.size(); ++i) {
            if (i > 0) payload += ",";
            char num_buf[64];
            std::snprintf(num_buf, sizeof(num_buf), "%.6g", live_chart_.points[i].value);
            std::string label = live_chart_.points[i].label;
            for (char& c : label) if (c == ',' || c == '|') c = ' '; // Separators of this format
            payload += label + ":" + num_buf;
        }

        bos::slides::SlideElement el{};
        el.position = {60.0f, 130.0f};
        el.size = {slide_width() - 120.0f, 520.0f};
        el.content = std::move(payload);
        push_slide_undo();
        models_.slide_deck->add_element(target_idx, std::move(el));
        exported_slide_charts_[target_idx] = live_chart_;

        switch_workspace(ActiveApp::Slides);
        select_slide_with_transition(target_idx);
        return true;
    }

    [[nodiscard]] bool slide_has_exported_chart(size_t slide_idx) const {
        return exported_slide_charts_.find(slide_idx) != exported_slide_charts_.end();
    }

    // --- BriansSheets Conditional Cell Formatting Rules ---
    void add_conditional_format_rule(uint32_t col, size_t row, std::string op, std::string threshold, uint32_t bg_argb) {
        cond_formats_.add_rule(workbook_.active_index(), col, row, std::move(op), std::move(threshold), bg_argb);
    }

    [[nodiscard]] std::optional<uint32_t> cell_conditional_bg_color(uint32_t col, size_t row) const {
        if (!models_.sheet_store) return std::nullopt;
        return cond_formats_.evaluate_cell_bg(
            workbook_.active_index(), col, row, models_.sheet_store->get_cell(col, row));
    }

    // --- BriansSheets Cell Data Validation & Dropdown List Constraints ---
    void set_cell_dropdown_validation(uint32_t col, size_t row, std::vector<std::string> allowed_items, bool case_sensitive = false) {
        cell_validation_.set_dropdown_list(workbook_.active_index(), col, row, std::move(allowed_items), case_sensitive);
    }

    void set_cell_numeric_validation(uint32_t col, size_t row, double min_val, double max_val) {
        cell_validation_.set_numeric_range(workbook_.active_index(), col, row, min_val, max_val);
    }

    void clear_cell_validation(uint32_t col, size_t row) {
        cell_validation_.clear_rule(workbook_.active_index(), col, row);
    }

    [[nodiscard]] std::vector<std::string> cell_dropdown_options(uint32_t col, size_t row) const {
        const auto* r = cell_validation_.find_rule(workbook_.active_index(), col, row);
        if (r && r->kind == bos::sheets::ValidationRuleKind::DropdownList) {
            return r->allowed_items;
        }
        return {};
    }

    // --- BriansSheets Live Chart Data-Range Auto-Sync (Bar, Line, Pie) ---
    void bind_live_chart(std::string title,
                         bos::sheets::LiveChartKind kind,
                         uint32_t label_col,
                         uint32_t value_col,
                         size_t start_row,
                         size_t end_row) {
        live_chart_.sheet_idx = workbook_.active_index();
        live_chart_.title = std::move(title);
        live_chart_.kind = kind;
        live_chart_.label_col = label_col;
        live_chart_.value_col = value_col;
        live_chart_.start_row = std::min(start_row, end_row);
        live_chart_.end_row = std::max(start_row, end_row);
        live_chart_enabled_ = true;
        sync_live_charts();
    }

    void set_live_chart_kind(bos::sheets::LiveChartKind kind) {
        live_chart_.kind = kind;
        if (live_chart_enabled_) sync_live_charts();
    }

    void sync_live_charts() {
        if (!live_chart_enabled_) return;
        if (live_chart_.sheet_idx < workbook_.sheet_count()) {
            bos::sheets::LiveChartSyncEngine::refresh_series(
                live_chart_, workbook_.sheets()[live_chart_.sheet_idx].store);
        }
    }

    [[nodiscard]] bool is_live_chart_enabled() const noexcept { return live_chart_enabled_; }
    [[nodiscard]] const bos::sheets::LiveChartSeries& live_chart() const noexcept { return live_chart_; }

    // --- BriansSheets Pivot Table & Group-By Aggregation (SUM, AVG, COUNT) ---
    size_t generate_pivot_table(const bos::sheets::PivotSpec& spec) {
        bos::sheets::ColumnStore scratch = *models_.sheet_store;
        const size_t groups = bos::sheets::PivotTableEngine::materialize(scratch, spec);
        std::vector<CellEdit> edits;
        for (size_t r = spec.dest_row; r <= spec.dest_row + groups; ++r) {
            for (uint32_t c = spec.dest_col; c <= spec.dest_col + 1; ++c) edits.push_back({{workbook_.active_index(), c, r}, {{}, scratch.get_cell(c, r), {}}});
        }
        edit_cells(edits);
        return groups;
    }

    // --- Split-Pane Dual-App Workspace Mode (Side-by-Side) ---
    void enable_split_pane(ActiveApp left_app, ActiveApp right_app) noexcept {
        active_app_ = left_app;
        split_pane_enabled_ = true;
        secondary_app_ = right_app;
    }

    void disable_split_pane() noexcept {
        split_pane_enabled_ = false;
        right_pane_focused_ = false;
    }

    [[nodiscard]] bool is_split_pane_enabled() const noexcept { return split_pane_enabled_; }
    [[nodiscard]] ActiveApp secondary_app() const noexcept { return secondary_app_; }

    // --- Interactive Dual-Pane Focus Switching (Tab / Click) ---
    void focus_split_pane(bool right_pane) noexcept {
        if (!split_pane_enabled_) {
            right_pane_focused_ = false;
            return;
        }
        right_pane_focused_ = right_pane;
    }

    void toggle_split_pane_focus() noexcept {
        if (split_pane_enabled_) {
            right_pane_focused_ = !right_pane_focused_;
        }
    }

    void focus_split_pane_at_x(int32_t x, int32_t viewport_width = 1280) noexcept {
        if (!split_pane_enabled_) return;
        focus_split_pane(x >= (viewport_width / 2));
    }

    [[nodiscard]] bool is_right_pane_focused() const noexcept {
        return split_pane_enabled_ && right_pane_focused_;
    }

    [[nodiscard]] ActiveApp focused_split_app() const noexcept {
        return (split_pane_enabled_ && right_pane_focused_) ? secondary_app_ : active_app_;
    }

    bool handle_split_pane_text_input(std::string_view utf8_text) {
        const ActiveApp target = focused_split_app();
        if (target == ActiveApp::Word && models_.word_doc) {
            word_caret_pos_ = std::min(word_caret_pos_, models_.word_doc->buffer().str().size());
            models_.word_doc->history().push_and_execute(
                std::make_unique<bos::core::InsertTextCommand>(*models_.word_doc, word_caret_pos_, std::string(utf8_text))
            );
            word_caret_pos_ += utf8_text.size();
            sync_word_buffer_from_model();
            return true;
        }
        if (target == ActiveApp::Sheets) {
            const std::string next = std::string(formula_bar_buf_.data()) + std::string(utf8_text);
            return commit_formula_bar(next);
        }
        return false;
    }

    // --- Command Palette (Cmd+K / Ctrl+K) ---
    struct PaletteCommand {
        std::string id;
        std::string title;
        std::string category;
    };

    void open_command_palette(std::string_view initial_query = "") {
        command_palette_open_ = true;
        copy_to_buf(command_palette_buf_, initial_query);
        refresh_command_palette();
    }

    void close_command_palette() noexcept {
        command_palette_open_ = false;
    }

    [[nodiscard]] bool is_command_palette_open() const noexcept {
        return command_palette_open_;
    }

    [[nodiscard]] std::vector<PaletteCommand> all_palette_commands() const {
        return {
            {"app.word", "Switch to BriansWord", "Workspace"},
            {"app.sheets", "Switch to BriansSheets", "Workspace"},
            {"app.slides", "Switch to BriansSlides", "Workspace"},
            {"app.mail", "Switch to BriansMail", "Workspace"},
            {"split.word_sheets", "Split-Pane: Word + Sheets Side-by-Side", "Layout"},
            {"split.sheets_slides", "Split-Pane: Sheets + Slides Side-by-Side", "Layout"},
            {"split.off", "Exit Split-Pane Dual-App Mode", "Layout"},
            {"word.insert_table", "BriansWord: Insert 3x3 Markdown Table", "BriansWord"},
            {"word.insert_toc", "BriansWord: Generate Table of Contents", "BriansWord"},
            {"word.print_preview", "BriansWord: Toggle Print Preview", "BriansWord"},
            {"word.page_break", "BriansWord: Insert Page Break (---)", "BriansWord"},
            {"file.save", "Save Active Document", "File"},
            {"file.open", "Open File...", "File"},
            {"edit.undo", "Undo", "Edit"},
            {"edit.redo", "Redo", "Edit"},
            {"word.export_pdf", "BriansWord: Export PDF (.pdf)", "BriansWord"},
            {"word.export_docx", "BriansWord: Export Microsoft Word (.docx)", "BriansWord"},
            {"sheets.export_xlsx", "BriansSheets: Export Microsoft Excel (.xlsx)", "BriansSheets"},
            {"slides.export_pdf", "BriansSlides: Export PDF (.pdf)", "BriansSlides"},
            {"slides.export_html", "BriansSlides: Export HTML5 Slideshow (.html)", "BriansSlides"},
            {"slides.delete", "BriansSlides: Delete Active Slide", "BriansSlides"},
            {"word.export_html", "BriansWord: Export Standalone HTML5", "BriansWord"},
            {"word.export_md", "BriansWord: Export Markdown (.md)", "BriansWord"},
            {"word.export_txt", "BriansWord: Export Plain Text (.txt)", "BriansWord"},
            {"word.export_rtf", "BriansWord: Export Rich Text Format (.rtf)", "BriansWord"},
            {"word.export_tex", "BriansWord: Export LaTeX Source (.tex)", "BriansWord"},
            {"word.export_xhtml", "BriansWord: Export Clean XHTML Book Chapter (.xhtml)", "BriansWord"},
            {"word.export_adoc", "BriansWord: Export AsciiDoc (.adoc)", "BriansWord"},
            {"word.export_rst", "BriansWord: Export reStructuredText (.rst)", "BriansWord"},
            {"word.export_wiki", "BriansWord: Export MediaWiki Markup (.wiki)", "BriansWord"},
            {"word.export_org", "BriansWord: Export Org-Mode (.org)", "BriansWord"},
            {"word.export_textile", "BriansWord: Export Textile Markup (.textile)", "BriansWord"},
            {"word.export_bbcode", "BriansWord: Export BBCode Forum Markup (.bbcode)", "BriansWord"},
            {"word.export_creole", "BriansWord: Export Creole Wiki Markup (.creole)", "BriansWord"},
            {"word.export_pod", "BriansWord: Export Perl POD (.pod)", "BriansWord"},
            {"word.export_man", "BriansWord: Export UNIX Man Page (.1)", "BriansWord"},
            {"word.export_typst", "BriansWord: Export Typst Markup (.typ)", "BriansWord"},
            {"word.export_reader_html", "BriansWord: Export Single-File HTML5 Reader (.html)", "BriansWord"},
            {"word.export_reveal_html", "BriansWord: Export Static HTML5 Slide Deck (.html)", "BriansWord"},
            {"word.export_mdx", "BriansWord: Export Static Docusaurus MDX (.mdx)", "BriansWord"},
            {"word.export_jekyll", "BriansWord: Export Static Jekyll Markdown (.md)", "BriansWord"},
            {"word.export_hugo", "BriansWord: Export Static Hugo Markdown (.md)", "BriansWord"},
            {"word.export_eleventy", "BriansWord: Export Static Eleventy Markdown (.md)", "BriansWord"},
            {"word.export_astro", "BriansWord: Export Static Astro Markdown (.md)", "BriansWord"},
            {"word.export_gmi", "BriansWord: Export Gemini Protocol Gemtext (.gmi)", "BriansWord"},
            {"word.export_ipynb", "BriansWord: Export Jupyter Notebook (.ipynb)", "BriansWord"},
            {"mail.export_md", "BriansMail: Export Selected Message to Markdown (.md)", "BriansMail"},
            {"mail.export_eml", "BriansMail: Export Selected Message to EML (.eml)", "BriansMail"},
            {"mail.reply", "BriansMail: Reply to Selected Message", "BriansMail"},
            {"mail.mark_all_read", "BriansMail: Mark All Filtered Messages Read", "BriansMail"},
            {"sheets.autosum", "BriansSheets: Auto-Sum Selection (Alt+=)", "BriansSheets"},
            {"sheets.export_chart_slide", "Export Live Chart to BriansSlides", "BriansSheets"},
            {"slides.theme_blueprint", "BriansSlides: Apply Blueprint Master Theme", "BriansSlides"},
            {"slides.duplicate", "BriansSlides: Duplicate Active Slide", "BriansSlides"},
            {"slides.move_up", "BriansSlides: Move Slide Up", "BriansSlides"},
            {"slides.move_down", "BriansSlides: Move Slide Down", "BriansSlides"},
            {"slides.theme_solarized", "BriansSlides: Apply Solarized Light Theme", "BriansSlides"},
            {"suite.global_search", "Open Unified Global Search (Cmd+Shift+F)", "Navigation"},
            {"suite.snapshot", "Write Crash-Recovery .bos Snapshot Now", "Storage"}
        };
    }

    void refresh_command_palette() {
        const std::string q_low = to_lower_copy(command_palette_buf_.data());
        filtered_palette_cmds_.clear();
        for (const auto& cmd : all_palette_commands()) {
            if (q_low.empty() ||
                to_lower_copy(cmd.title).find(q_low) != std::string::npos ||
                to_lower_copy(cmd.category).find(q_low) != std::string::npos) {
                filtered_palette_cmds_.push_back(cmd);
            }
        }
    }

    [[nodiscard]] const std::vector<PaletteCommand>& filtered_palette_commands() const noexcept {
        return filtered_palette_cmds_;
    }

    // Where command-palette exports are written (default: ~/Documents, else the home folder)
    void set_export_directory(std::filesystem::path dir) { export_dir_ = std::move(dir); }
    [[nodiscard]] const std::filesystem::path& last_export_path() const noexcept { return last_export_path_; }

    [[nodiscard]] std::filesystem::path export_target(const std::string& filename) {
        std::error_code ec;
        std::filesystem::path dir = export_dir_;
        if (dir.empty()) {
            dir = bos::core::CrashRecoveryDaemon::default_recovery_dir().parent_path().parent_path();
            if (std::filesystem::is_directory(dir / "Documents", ec)) dir /= "Documents";
        }
        last_export_path_ = dir / filename;
        return last_export_path_;
    }

    [[nodiscard]] static std::string today_text() {
        const auto today = bos::sheets::FormulaEngine::parse("=TODAY()");
        const bos::sheets::WorkbookStore empty;
        return bos::sheets::FormulaEngine::evaluate(*today, {&empty, 0, 0, 0, nullptr}).cells[0].to_text();
    }

    bool execute_palette_command(std::string_view cmd_id) {
        close_command_palette();
        if (cmd_id == "app.word") { disable_split_pane(); switch_workspace(ActiveApp::Word); return true; }
        if (cmd_id == "app.sheets") { disable_split_pane(); switch_workspace(ActiveApp::Sheets); return true; }
        if (cmd_id == "app.slides") { disable_split_pane(); switch_workspace(ActiveApp::Slides); return true; }
        if (cmd_id == "app.mail") { disable_split_pane(); switch_workspace(ActiveApp::Mail); return true; }
        if (cmd_id == "split.word_sheets") { enable_split_pane(ActiveApp::Word, ActiveApp::Sheets); return true; }
        if (cmd_id == "split.sheets_slides") { enable_split_pane(ActiveApp::Sheets, ActiveApp::Slides); return true; }
        if (cmd_id == "split.off") { disable_split_pane(); return true; }
        if (cmd_id == "word.insert_table") { switch_workspace(ActiveApp::Word); return insert_word_table(2, 3); }
        if (cmd_id == "word.insert_toc") { switch_workspace(ActiveApp::Word); return insert_word_table_of_contents(); }
        if (cmd_id == "word.print_preview") { switch_workspace(ActiveApp::Word); set_word_print_preview(!word_print_preview()); return true; }
        if (cmd_id == "word.page_break") { switch_workspace(ActiveApp::Word); return insert_word_page_break(); }
        if (cmd_id == "file.save") return save_workspace_bos(active_document_path());
        if (cmd_id == "file.open") return open_workspace_bos();
        if (cmd_id == "edit.undo") return undo();
        if (cmd_id == "edit.redo") return redo();
        if (cmd_id == "word.export_pdf") { switch_workspace(ActiveApp::Word); return export_word_to_pdf(export_target("briansword_export.pdf")); }
        if (cmd_id == "word.export_docx") { switch_workspace(ActiveApp::Word); return export_word_docx(export_target("briansword_export.docx")); }
        if (cmd_id == "sheets.export_xlsx") { switch_workspace(ActiveApp::Sheets); return bos::formats::OpenXml::export_xlsx(workbook_document(), export_target("brianssheets_export.xlsx")); }
        if (cmd_id == "slides.export_pdf") { switch_workspace(ActiveApp::Slides); return export_slides_to_pdf(export_target("briansslides_export.pdf")); }
        if (cmd_id == "slides.export_html") { switch_workspace(ActiveApp::Slides); return export_slides_html(export_target("briansslides_export.html")); }
        if (cmd_id == "slides.delete") { switch_workspace(ActiveApp::Slides); return delete_active_slide(); }
        if (cmd_id == "word.export_html") { switch_workspace(ActiveApp::Word); return export_word_html(export_target("briansword_export.html")); }
        if (cmd_id == "word.export_md") { switch_workspace(ActiveApp::Word); return export_word_markdown(export_target("briansword_export.md")); }
        if (cmd_id == "word.export_txt") { switch_workspace(ActiveApp::Word); return export_word_plaintext(export_target("briansword_export.txt")); }
        if (cmd_id == "word.export_rtf") { switch_workspace(ActiveApp::Word); return export_word_rtf(export_target("briansword_export.rtf")); }
        if (cmd_id == "word.export_tex") { switch_workspace(ActiveApp::Word); return export_word_latex(export_target("briansword_export.tex")); }
        if (cmd_id == "word.export_xhtml") { switch_workspace(ActiveApp::Word); return export_word_xhtml(export_target("briansword_chapter.xhtml")); }
        if (cmd_id == "word.export_adoc") { switch_workspace(ActiveApp::Word); return export_word_asciidoc(export_target("briansword_export.adoc")); }
        if (cmd_id == "word.export_rst") { switch_workspace(ActiveApp::Word); return export_word_rst(export_target("briansword_export.rst")); }
        if (cmd_id == "word.export_wiki") { switch_workspace(ActiveApp::Word); return export_word_mediawiki(export_target("briansword_export.wiki")); }
        if (cmd_id == "word.export_org") { switch_workspace(ActiveApp::Word); return export_word_org(export_target("briansword_export.org")); }
        if (cmd_id == "word.export_textile") { switch_workspace(ActiveApp::Word); return export_word_textile(export_target("briansword_export.textile")); }
        if (cmd_id == "word.export_bbcode") { switch_workspace(ActiveApp::Word); return export_word_bbcode(export_target("briansword_export.bbcode")); }
        if (cmd_id == "word.export_creole") { switch_workspace(ActiveApp::Word); return export_word_creole(export_target("briansword_export.creole")); }
        if (cmd_id == "word.export_pod") { switch_workspace(ActiveApp::Word); return export_word_pod(export_target("briansword_export.pod")); }
        if (cmd_id == "word.export_man") { switch_workspace(ActiveApp::Word); return export_word_manpage(export_target("briansword.1")); }
        if (cmd_id == "word.export_typst") { switch_workspace(ActiveApp::Word); return export_word_typst(export_target("briansword_export.typ")); }
        if (cmd_id == "word.export_reader_html") { switch_workspace(ActiveApp::Word); return export_word_reader_html(export_target("briansword_reader.html")); }
        if (cmd_id == "word.export_reveal_html") { switch_workspace(ActiveApp::Word); return export_word_reveal_html(export_target("briansword_slides.html")); }
        if (cmd_id == "word.export_mdx") { switch_workspace(ActiveApp::Word); return export_word_mdx(export_target("briansword_docs.mdx")); }
        if (cmd_id == "word.export_jekyll") { switch_workspace(ActiveApp::Word); return export_word_jekyll(export_target(today_text() + "-briansword-post.md")); }
        if (cmd_id == "word.export_hugo") { switch_workspace(ActiveApp::Word); return export_word_hugo(export_target("briansword_hugo.md")); }
        if (cmd_id == "word.export_eleventy") { switch_workspace(ActiveApp::Word); return export_word_eleventy(export_target("briansword_11ty.md")); }
        if (cmd_id == "word.export_astro") { switch_workspace(ActiveApp::Word); return export_word_astro(export_target("briansword_astro.md")); }
        if (cmd_id == "word.export_gmi") { switch_workspace(ActiveApp::Word); return export_word_gemtext(export_target("briansword_capsule.gmi")); }
        if (cmd_id == "word.export_ipynb") { switch_workspace(ActiveApp::Word); return export_word_ipynb(export_target("briansword_notebook.ipynb")); }
        if (cmd_id == "mail.export_md") { switch_workspace(ActiveApp::Mail); return export_selected_mail_markdown(export_target("briansmail_message.md")); }
        if (cmd_id == "mail.export_eml") { switch_workspace(ActiveApp::Mail); return export_selected_mail_eml(export_target("briansmail_message.eml")); }
        if (cmd_id == "mail.reply") { switch_workspace(ActiveApp::Mail); return reply_to_selected_mail(); }
        if (cmd_id == "mail.mark_all_read") { switch_workspace(ActiveApp::Mail); (void)mark_all_filtered_mail_read(); return true; }
        if (cmd_id == "sheets.autosum") { switch_workspace(ActiveApp::Sheets); return trigger_auto_sum(); }
        if (cmd_id == "sheets.export_chart_slide") { return export_live_chart_to_slide(true); }
        if (cmd_id == "slides.duplicate") { switch_workspace(ActiveApp::Slides); return duplicate_active_slide(); }
        if (cmd_id == "slides.move_up") { switch_workspace(ActiveApp::Slides); return move_active_slide_up(); }
        if (cmd_id == "slides.move_down") { switch_workspace(ActiveApp::Slides); return move_active_slide_down(); }
        if (cmd_id == "slides.theme_blueprint") {
            switch_workspace(ActiveApp::Slides);
            set_slide_master_theme(bos::slides::SlideThemeKind::Blueprint);
            return true;
        }
        if (cmd_id == "slides.theme_solarized") {
            switch_workspace(ActiveApp::Slides);
            set_slide_master_theme(bos::slides::SlideThemeKind::SolarizedLight);
            return true;
        }
        if (cmd_id == "suite.global_search") { open_global_search(); return true; }
        if (cmd_id == "suite.snapshot") { return write_autosave_snapshot(); }
        return false;
    }

    // --- BriansSlides Slide Master Custom Slide Background Grid Spacing ---
    void set_slide_grid_spacing_px(int32_t spacing_px) noexcept {
        slide_grid_spacing_px_ = std::clamp<int32_t>(spacing_px, 16, 160);
    }

    [[nodiscard]] int32_t slide_grid_spacing_px() const noexcept {
        return slide_grid_spacing_px_;
    }

    // --- BriansSlides Slide Master Custom Header Font Scale Slider ---
    void set_slide_title_scale(int scale) noexcept {
        slide_master_typo_.title_font_scale = static_cast<uint8_t>(std::clamp(scale, 1, 4));
    }

    [[nodiscard]] int slide_title_scale() const noexcept {
        return slide_master_typo_.title_font_scale;
    }

    // --- BriansSlides Slide Master Custom Slide Bullet Style (Disc, Square, Arrow) ---
    enum class SlideBulletStyle : uint8_t {
        Disc   = 0,
        Square = 1,
        Arrow  = 2
    };

    void set_slide_bullet_style(SlideBulletStyle style) noexcept {
        slide_bullet_style_ = style;
    }

    [[nodiscard]] SlideBulletStyle slide_bullet_style() const noexcept {
        return slide_bullet_style_;
    }

    [[nodiscard]] std::string_view slide_bullet_prefix() const noexcept {
        if (slide_bullet_style_ == SlideBulletStyle::Square) return "[#] ";
        if (slide_bullet_style_ == SlideBulletStyle::Arrow)  return "=> ";
        return "* ";
    }

    // --- BriansSlides Slide Master Custom Slide Subtitle Color Override ---
    void set_slide_subtitle_color(uint32_t argb) noexcept {
        slide_subtitle_color_override_ = argb;
    }

    void clear_slide_subtitle_color() noexcept {
        slide_subtitle_color_override_.reset();
    }

    [[nodiscard]] uint32_t effective_slide_subtitle_color() const noexcept {
        return slide_subtitle_color_override_.value_or(0xFFCBD5E1U);
    }

    // --- BriansSlides Slide Master Custom Footer Date Stamp Toggle ---
    void set_slide_date_visible(bool visible) noexcept {
        slide_date_visible_ = visible;
    }

    [[nodiscard]] bool slide_date_visible() const noexcept {
        return slide_date_visible_;
    }

    void set_slide_date_text(std::string date_str) {
        slide_date_text_ = std::move(date_str);
        copy_to_buf(slide_date_buf_, slide_date_text_);
    }

    [[nodiscard]] const std::string& slide_date_text() const noexcept {
        return slide_date_text_;
    }

    // --- BriansSlides Slide Master Custom Slide Border / Frame Toggle ---
    void set_slide_frame_visible(bool visible) noexcept {
        slide_frame_visible_ = visible;
    }

    [[nodiscard]] bool slide_frame_visible() const noexcept {
        return slide_frame_visible_;
    }

    // --- BriansSlides Slide Master Custom Slide Progress Bar Toggle ---
    void set_slide_progress_bar_visible(bool visible) noexcept {
        slide_progress_bar_visible_ = visible;
    }

    [[nodiscard]] bool slide_progress_bar_visible() const noexcept {
        return slide_progress_bar_visible_;
    }

    [[nodiscard]] float slide_progress_fraction() const noexcept {
        if (!models_.slide_deck || models_.slide_deck->slides().empty()) return 0.0f;
        const size_t total = models_.slide_deck->slides().size();
        const size_t cur = std::min(active_slide_idx_, total - 1) + 1;
        return static_cast<float>(cur) / static_cast<float>(total);
    }

    // --- BriansSlides Slide Master Custom Header / Title Alignment (Left, Center, Right) ---
    enum class SlideTitleAlignment : uint8_t {
        Left   = 0,
        Center = 1,
        Right  = 2
    };

    void set_slide_title_alignment(SlideTitleAlignment align) noexcept {
        slide_title_alignment_ = align;
    }

    [[nodiscard]] SlideTitleAlignment slide_title_alignment() const noexcept {
        return slide_title_alignment_;
    }

    [[nodiscard]] int32_t slide_title_x_offset(std::string_view title) const noexcept {
        const auto sr = slide_stage_bounds();
        const int32_t glyph_w = 6 * static_cast<int32_t>(slide_master_typo_.title_font_scale);
        const int32_t text_w = static_cast<int32_t>(std::min<size_t>(title.size(), 44)) * glyph_w;
        if (slide_title_alignment_ == SlideTitleAlignment::Center) {
            return std::max<int32_t>(sr.x + 12, sr.x + (sr.w - text_w) / 2);
        }
        if (slide_title_alignment_ == SlideTitleAlignment::Right) {
            return std::max<int32_t>(sr.x + 12, sr.x + sr.w - 16 - text_w);
        }
        return sr.x + 16;
    }

    // --- BriansSlides Slide Master Grid / Alignment Guides Overlay Toggle ---
    void set_slide_grid_guides_visible(bool visible) noexcept {
        slide_grid_guides_visible_ = visible;
    }

    [[nodiscard]] bool slide_grid_guides_visible() const noexcept {
        return slide_grid_guides_visible_;
    }

    // --- BriansSlides Slide Master Speaker Notes Overlay Toggle ---
    void set_slide_speaker_notes_visible(bool visible) noexcept {
        slide_speaker_notes_visible_ = visible;
    }

    [[nodiscard]] bool slide_speaker_notes_visible() const noexcept {
        return slide_speaker_notes_visible_;
    }

    // --- BriansSlides Slide Master Transition Duration Slider ---
    void set_slide_transition_duration_ms(uint32_t duration_ms) noexcept {
        slide_transition_duration_ms_ = std::clamp<uint32_t>(duration_ms, 50U, 5000U);
    }

    [[nodiscard]] uint32_t slide_transition_duration_ms() const noexcept {
        return slide_transition_duration_ms_;
    }

    // --- BriansSlides Slide Aspect Ratio Switcher (16:9 Widescreen vs 4:3 Classic) ---
    enum class SlideAspectRatio : uint8_t {
        Widescreen16x9 = 0,
        Classic4x3     = 1
    };

    struct SlideStageRect {
        int32_t x{60};
        int32_t y{129};
        int32_t w{680};
        int32_t h{382};
    };

    void set_slide_aspect_ratio(SlideAspectRatio ratio) noexcept {
        slide_aspect_ratio_ = ratio;
    }

    [[nodiscard]] SlideAspectRatio slide_aspect_ratio() const noexcept {
        return slide_aspect_ratio_;
    }

    [[nodiscard]] SlideStageRect slide_stage_bounds() const noexcept {
        if (slide_aspect_ratio_ == SlideAspectRatio::Classic4x3) {
            return SlideStageRect{123, 112, 554, 416};
        }
        return SlideStageRect{60, 129, 680, 382};
    }

    // --- BriansSlides Slide Master Custom Background Watermark / Badge Text ---
    void set_slide_watermark(std::string watermark) {
        slide_watermark_ = std::move(watermark);
        copy_to_buf(slide_watermark_buf_, slide_watermark_);
    }

    [[nodiscard]] const std::string& slide_watermark() const noexcept {
        return slide_watermark_;
    }

    void clear_slide_watermark() {
        slide_watermark_.clear();
        copy_to_buf(slide_watermark_buf_, "");
    }

    // --- BriansSlides Slide Grid Overview / Thumbnail Strip Mode ---
    void set_slide_overview_mode(bool enabled) noexcept {
        slide_overview_mode_ = enabled;
    }

    [[nodiscard]] bool slide_overview_mode() const noexcept {
        return slide_overview_mode_;
    }

    // --- BriansSlides Slide Master Footer Text & Slide Number Toggle ---
    void set_slide_footer_text(std::string footer) {
        slide_footer_text_ = std::move(footer);
    }

    [[nodiscard]] const std::string& slide_footer_text() const noexcept {
        return slide_footer_text_;
    }

    void set_slide_numbers_visible(bool visible) noexcept {
        show_slide_numbers_ = visible;
    }

    [[nodiscard]] bool slide_numbers_visible() const noexcept {
        return show_slide_numbers_;
    }

    // --- BriansSlides Slide Master Font Size & Accent Color Customization ---
    struct SlideMasterTypography {
        uint8_t title_font_scale{2};
        uint8_t body_font_scale{1};
        uint32_t accent_argb{0xFF38BDF8U};
    };

    void set_slide_master_font_scales(uint8_t title_scale, uint8_t body_scale) noexcept {
        slide_master_typo_.title_font_scale = std::clamp<uint8_t>(title_scale, 1, 4);
        slide_master_typo_.body_font_scale  = std::clamp<uint8_t>(body_scale, 1, 3);
    }

    void set_slide_master_accent_color(uint32_t argb) noexcept {
        slide_accent_custom_ = true;
        slide_master_typo_.accent_argb = argb;
    }

    void reset_slide_master_typography() noexcept {
        slide_accent_custom_ = false;
        slide_master_typo_ = SlideMasterTypography{};
    }

    [[nodiscard]] SlideMasterTypography slide_master_typography() const noexcept {
        return slide_master_typo_;
    }

    // --- BriansSlides Slide Background Color Picker & Gradient Presets ---
    enum class SlideGradientPreset : uint8_t {
        None          = 0,
        CosmicIndigo  = 1,
        SunsetHorizon = 2,
        EmeraldAurora = 3,
        MidnightSteel = 4
    };

    struct SlideBackgroundStyle {
        bool has_override{false};
        SlideGradientPreset gradient{SlideGradientPreset::None};
        uint32_t top_argb{0xFF0F172AU};
        uint32_t bottom_argb{0xFF0F172AU};
    };

    void set_slide_background_color(uint32_t argb) {
        slide_backgrounds_[active_slide_idx_] = SlideBackgroundStyle{
            true, SlideGradientPreset::None, argb, argb
        };
    }

    void set_slide_gradient_preset(SlideGradientPreset preset) {
        if (preset == SlideGradientPreset::None) {
            slide_backgrounds_.erase(active_slide_idx_);
            return;
        }
        uint32_t top = 0xFF1E1B4BU, bot = 0xFF0F172AU;
        if (preset == SlideGradientPreset::SunsetHorizon) {
            top = 0xFF7C2D12U; bot = 0xFF1E1B4BU;
        } else if (preset == SlideGradientPreset::EmeraldAurora) {
            top = 0xFF064E3BU; bot = 0xFF0F172AU;
        } else if (preset == SlideGradientPreset::MidnightSteel) {
            top = 0xFF1E293BU; bot = 0xFF020617U;
        }
        slide_backgrounds_[active_slide_idx_] = SlideBackgroundStyle{true, preset, top, bot};
    }

    void clear_slide_background_override() {
        slide_backgrounds_.erase(active_slide_idx_);
    }

    [[nodiscard]] SlideBackgroundStyle slide_background_style() const {
        const auto it = slide_backgrounds_.find(active_slide_idx_);
        return (it != slide_backgrounds_.end()) ? it->second : SlideBackgroundStyle{};
    }

    // --- BriansSlides Slide Layout Templates (Title, TwoColumn, FullChart) ---
    enum class SlideLayoutKind : uint8_t {
        Title     = 0,
        TwoColumn = 1,
        FullChart = 2
    };

    bool apply_slide_layout_template(SlideLayoutKind kind,
                                     std::string primary_text = "",
                                     std::string secondary_text = "") {
        if (!models_.slide_deck || models_.slide_deck->slides().empty()) return false;
        const size_t idx = std::min(active_slide_idx_, models_.slide_deck->slides().size() - 1);
        push_slide_undo();
        slide_layouts_[idx] = kind;
        const float w = slide_width();

        auto& slide = models_.slide_deck->slides()[idx];
        slide.elements.clear();

        if (kind == SlideLayoutKind::Title) {
            if (!primary_text.empty()) {
                bos::slides::SlideElement el{};
                el.kind = bos::slides::ElementKind::TextBox;
                el.position = {80.0f, 260.0f};
                el.size = {w - 160.0f, 240.0f};
                el.content = std::move(primary_text);
                slide.elements.push_back(std::move(el));
            }
        } else if (kind == SlideLayoutKind::TwoColumn) {
            bos::slides::SlideElement left_el{};
            left_el.kind = bos::slides::ElementKind::TextBox;
            left_el.position = {50.0f, 130.0f};
            left_el.size = {w / 2 - 70.0f, 520.0f};
            left_el.content = primary_text.empty() ? "Left Column: Key Metrics" : std::move(primary_text);
            slide.elements.push_back(std::move(left_el));

            bos::slides::SlideElement right_el{};
            right_el.kind = bos::slides::ElementKind::TextBox;
            right_el.position = {w / 2 + 20.0f, 130.0f};
            right_el.size = {w / 2 - 70.0f, 520.0f};
            right_el.content = secondary_text.empty() ? "Right Column: Analysis" : std::move(secondary_text);
            slide.elements.push_back(std::move(right_el));
        } else if (kind == SlideLayoutKind::FullChart) {
            bos::slides::SlideElement chart_el{};
            chart_el.kind = bos::slides::ElementKind::MermaidDiagram;
            chart_el.position = {40.0f, 110.0f};
            chart_el.size = {w - 80.0f, 560.0f};
            chart_el.content = primary_text.empty() ? "Full-Bleed Telemetry Chart" : std::move(primary_text);
            slide.elements.push_back(std::move(chart_el));
        }
        return true;
    }

    [[nodiscard]] SlideLayoutKind slide_layout_template() const noexcept {
        const auto it = slide_layouts_.find(active_slide_idx_);
        return (it != slide_layouts_.end()) ? it->second : SlideLayoutKind::Title;
    }

    // --- BriansSlides Export Presentation Deck to Standalone HTML5 Slideshow ---
    [[nodiscard]] std::string render_slides_html5() const {
        if (!models_.slide_deck) return {};
        return bos::slides::SlideHtmlExporter::to_html5_slideshow(*models_.slide_deck, slide_speaker_notes_, slide_styles());
    }

    bool export_slides_html(const std::filesystem::path& output_path) const {
        if (!models_.slide_deck) return false;
        return bos::slides::SlideHtmlExporter::export_file(output_path, *models_.slide_deck, slide_speaker_notes_, slide_styles());
    }

    // --- BriansSlides Duplicate Slide & Reorder Slide Up/Down Controls ---
    bool duplicate_active_slide() {
        if (!models_.slide_deck || models_.slide_deck->slides().empty()) return false;
        const size_t idx = std::min(active_slide_idx_, models_.slide_deck->slides().size() - 1);
        push_slide_undo();
        if (!models_.slide_deck->duplicate_slide(idx)) return false;
        active_slide_idx_ = idx + 1;
        load_slide_properties(); // Notes, background and transition travel inside the copied slide
        return true;
    }

    bool move_active_slide_up() {
        if (!models_.slide_deck || active_slide_idx_ == 0 || active_slide_idx_ >= models_.slide_deck->slides().size()) {
            return false;
        }
        const size_t a = active_slide_idx_;
        const size_t b = a - 1;
        push_slide_undo();
        if (!models_.slide_deck->move_slide(a, b)) return false;
        active_slide_idx_ = b;
        load_slide_properties();
        return true;
    }

    bool move_active_slide_down() {
        if (!models_.slide_deck || active_slide_idx_ + 1 >= models_.slide_deck->slides().size()) {
            return false;
        }
        const size_t a = active_slide_idx_;
        const size_t b = a + 1;
        push_slide_undo();
        if (!models_.slide_deck->move_slide(a, b)) return false;
        active_slide_idx_ = b;
        load_slide_properties();
        return true;
    }

    // --- BriansSlides Slide Master Themes (Dark Nebula, Solarized Light, Blueprint) ---
    void set_slide_master_theme(bos::slides::SlideThemeKind kind) noexcept {
        active_slide_theme_ = kind;
        if (!slide_accent_custom_) slide_master_typo_.accent_argb = slide_master_palette().accent_argb;
    }

    [[nodiscard]] bos::slides::SlideThemeKind slide_master_theme() const noexcept {
        return active_slide_theme_;
    }

    [[nodiscard]] bos::slides::SlideThemePalette slide_master_palette() const noexcept {
        return bos::slides::SlideMasterThemeEngine::palette_for(active_slide_theme_);
    }

    // --- BriansSlides Transition Effects (Fade, SlideLeft, Zoom) & Auto-Advance Rehearsal ---
    // duration_ms 0 means the deck's default duration
    void set_slide_transition(size_t slide_idx, bos::slides::TransitionEffect effect, uint32_t duration_ms = 0) {
        slide_transitions_[slide_idx] = {effect, duration_ms != 0 ? duration_ms : slide_transition_duration_ms_};
    }

    [[nodiscard]] bos::slides::SlideTransitionSpec get_slide_transition(size_t slide_idx) const {
        auto it = slide_transitions_.find(slide_idx);
        return (it != slide_transitions_.end()) ? it->second : bos::slides::SlideTransitionSpec{bos::slides::TransitionEffect::Fade, slide_transition_duration_ms_};
    }

    void select_slide_with_transition(size_t index) {
        select_slide(index);
        slide_animator_.trigger(get_slide_transition(active_slide_idx_));
    }

    void advance_slide_animation_ms(uint32_t dt_ms) noexcept {
        slide_animator_.advance_ms(dt_ms);
    }

    [[nodiscard]] const bos::slides::SlideTransitionAnimator& slide_animator() const noexcept {
        return slide_animator_;
    }

    void start_rehearsal_mode(uint32_t auto_advance_interval_ms = 3000) noexcept {
        rehearsal_mode_active_ = true;
        rehearsal_interval_ms_ = std::max<uint32_t>(100, auto_advance_interval_ms);
        rehearsal_accum_ms_ = 0;
        rehearsal_recorded_ms_.clear();
        start_presenter_timer();
    }

    void stop_rehearsal_mode() noexcept {
        rehearsal_mode_active_ = false;
        pause_presenter_timer();
    }

    [[nodiscard]] bool is_rehearsal_mode_active() const noexcept {
        return rehearsal_mode_active_;
    }

    // Advances rehearsal clock by dt_ms; auto-advances slides when interval elapses
    bool tick_rehearsal(uint32_t dt_ms) {
        slide_animator_.advance_ms(dt_ms);
        if (!rehearsal_mode_active_ || !models_.slide_deck) return false;

        rehearsal_accum_ms_ += dt_ms;
        if (rehearsal_accum_ms_ >= rehearsal_interval_ms_) {
            rehearsal_recorded_ms_[active_slide_idx_] = rehearsal_accum_ms_;
            rehearsal_accum_ms_ = 0;
            const size_t total = models_.slide_deck->slides().size();
            if (active_slide_idx_ + 1 < total) {
                select_slide_with_transition(active_slide_idx_ + 1);
                return true;
            } else {
                stop_rehearsal_mode();
            }
        }
        return false;
    }

    [[nodiscard]] uint32_t recorded_rehearsal_ms(size_t slide_idx) const {
        auto it = rehearsal_recorded_ms_.find(slide_idx);
        return (it != rehearsal_recorded_ms_.end()) ? it->second : 0U;
    }

    // --- BriansSlides Speaker Notes & Presenter Timer View ---
    void set_presenter_view(bool enabled) noexcept {
        presenter_view_open_ = enabled;
        sync_slide_notes_buffer();
    }

    [[nodiscard]] bool is_presenter_view_open() const noexcept {
        return presenter_view_open_;
    }

    void set_active_slide_notes(std::string_view notes) {
        slide_speaker_notes_[active_slide_idx_] = std::string(notes);
        copy_to_buf(slide_notes_buf_, notes);
    }

    [[nodiscard]] std::string active_slide_notes() const {
        auto it = slide_speaker_notes_.find(active_slide_idx_);
        return (it != slide_speaker_notes_.end()) ? it->second : std::string{};
    }

    void start_presenter_timer() noexcept {
        if (!presenter_timer_running_) {
            presenter_timer_running_ = true;
            presenter_timer_start_ = std::chrono::steady_clock::now();
        }
    }

    void pause_presenter_timer() noexcept {
        if (presenter_timer_running_) {
            const auto now = std::chrono::steady_clock::now();
            presenter_elapsed_ms_ += static_cast<uint64_t>(
                std::chrono::duration_cast<std::chrono::milliseconds>(now - presenter_timer_start_).count());
            presenter_timer_running_ = false;
        }
    }

    void reset_presenter_timer() noexcept {
        presenter_timer_running_ = false;
        presenter_elapsed_ms_ = 0;
    }

    void advance_presenter_timer_seconds(uint64_t seconds) noexcept {
        presenter_elapsed_ms_ += seconds * 1000ULL;
    }

    [[nodiscard]] uint64_t presenter_elapsed_seconds() const noexcept {
        uint64_t total_ms = presenter_elapsed_ms_;
        if (presenter_timer_running_) {
            const auto now = std::chrono::steady_clock::now();
            total_ms += static_cast<uint64_t>(
                std::chrono::duration_cast<std::chrono::milliseconds>(now - presenter_timer_start_).count());
        }
        return total_ms / 1000ULL;
    }

    [[nodiscard]] std::string formatted_presenter_clock() const {
        const uint64_t total_sec = presenter_elapsed_seconds();
        const uint64_t mins = total_sec / 60ULL;
        const uint64_t secs = total_sec % 60ULL;
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%02llu:%02llu",
                      static_cast<unsigned long long>(mins),
                      static_cast<unsigned long long>(secs));
        return std::string(buf);
    }

    // --- BriansWord Spellcheck & Custom Dictionary ---
    void add_word_to_custom_dictionary(std::string_view word) {
        spell_checker_.add_custom_word(word);
        spelling_valid_ = false;
        if (!custom_dict_path_.empty()) {
            (void)spell_checker_.save_custom_dictionary(custom_dict_path_);
        }
    }

    [[nodiscard]] std::vector<bos::core::MisspelledSpan> check_word_spelling() const {
        if (!models_.word_doc || !spellcheck_enabled_) return {};
        // Checked again only when the text or the dictionary has changed
        std::string text = models_.word_doc->buffer().str();
        if (!spelling_valid_ || text != spelling_text_) {
            spelling_spans_ = spell_checker_.check_text(text, false);
            spelling_text_ = std::move(text);
            spelling_valid_ = true;
        }
        return spelling_spans_;
    }

    bool apply_spelling_correction(const bos::core::MisspelledSpan& span, std::string_view replacement) {
        if (!models_.word_doc) return false;
        const std::string cur = models_.word_doc->buffer().str();
        if (span.offset + span.length > cur.size()) return false;

        std::string after = cur;
        after.replace(span.offset, span.length, replacement);
        edit_word_text(after);
        word_caret_pos_ = span.offset + replacement.size();
        sync_word_buffer_from_model();
        return true;
    }

    // --- BriansWord Live Word Count, Character Count, & Reading Time ---
    struct WordDocStats {
        size_t words{0};
        size_t chars_with_spaces{0};
        size_t chars_no_spaces{0};
        size_t lines{1};
        size_t reading_seconds{0};
    };

    [[nodiscard]] WordDocStats compute_word_stats() const {
        WordDocStats stats;
        if (!models_.word_doc) return stats;
        const std::string text = models_.word_doc->buffer().str();
        stats.chars_with_spaces = text.size();

        bool in_word = false;
        for (unsigned char ch : text) {
            if (ch == '\n') ++stats.lines;
            if (std::isspace(ch)) {
                in_word = false;
            } else {
                ++stats.chars_no_spaces;
                if (!in_word) {
                    ++stats.words;
                    in_word = true;
                }
            }
        }
        stats.reading_seconds = (stats.words == 0) ? 0 : std::max<size_t>(1, (stats.words * 60 + 100) / 200);
        return stats;
    }

    // --- BriansSheets Cell Formatting & Number Styles (Currency, %, Scientific, Decimals) ---
    void set_selection_number_format(bos::sheets::CellNumberFormat fmt) {
        const uint32_t c0 = std::min(selection_anchor_col_, selected_col_);
        const uint32_t c1 = std::max(selection_anchor_col_, selected_col_);
        const size_t r0 = std::min(selection_anchor_row_, selected_row_);
        const size_t r1 = std::max(selection_anchor_row_, selected_row_);
        const size_t s_idx = workbook_.active_index();

        for (size_t r = r0; r <= r1; ++r) {
            for (uint32_t c = c0; c <= c1; ++c) {
                cell_number_formats_[make_sheet_cell_key(s_idx, c, r)] = fmt;
            }
        }
    }

    void adjust_selection_decimal_places(int delta) {
        const auto cur = get_cell_number_format(workbook_.active_index(), selected_col_, selected_row_);
        const int next_dec = std::clamp(static_cast<int>(cur.decimal_places) + delta, 0, 6);
        bos::sheets::CellNumberFormat updated = cur;
        if (updated.kind == bos::sheets::NumberStyleKind::General) {
            updated.kind = bos::sheets::NumberStyleKind::Fixed;
        }
        updated.decimal_places = static_cast<uint8_t>(next_dec);
        set_selection_number_format(updated);
    }

    [[nodiscard]] bos::sheets::CellNumberFormat get_cell_number_format(size_t sheet_idx, uint32_t col, size_t row) const {
        auto it = cell_number_formats_.find(make_sheet_cell_key(sheet_idx, col, row));
        if (it != cell_number_formats_.end()) return it->second;
        return {};
    }

    [[nodiscard]] std::string format_sheet_cell_display(size_t sheet_idx, uint32_t col, size_t row) const {
        if (sheet_idx >= workbook_.sheet_count()) return {};
        const auto cell = workbook_.sheets()[sheet_idx].store.get_cell(col, row);
        if (std::holds_alternative<double>(cell)) {
            return bos::sheets::CellNumberFormatter::format(
                std::get<double>(cell), get_cell_number_format(sheet_idx, col, row));
        }
        if (std::holds_alternative<std::string>(cell)) {
            return std::get<std::string>(cell);
        }
        return {};
    }

    // --- BriansWord Table Insertion & Markdown Pipe-Table Rendering ---
    bool insert_word_table(size_t data_rows = 2, size_t cols = 3) {
        if (!models_.word_doc) return false;
        const std::string tpl = bos::word::MarkdownTableParser::build_template(data_rows, cols);
        word_caret_pos_ = std::min(word_caret_pos_, models_.word_doc->buffer().str().size());
        models_.word_doc->history().push_and_execute(
            std::make_unique<bos::core::InsertTextCommand>(*models_.word_doc, word_caret_pos_, tpl)
        );
        word_caret_pos_ += tpl.size();
        sync_word_buffer_from_model();
        return true;
    }

    [[nodiscard]] std::vector<bos::word::MarkdownTable> parsed_word_tables() const {
        if (!models_.word_doc) return {};
        return bos::word::MarkdownTableParser::parse_tables(models_.word_doc->buffer().str());
    }

    bool export_word_to_pdf(const std::filesystem::path& filepath = "BriansWord_Export.pdf") const {
        if (!models_.word_doc) return false;
        return bos::formats::PDFExporter::export_word(models_.word_doc->metadata().title, models_.word_doc->buffer().str(), filepath);
    }

    bool export_word_docx(const std::filesystem::path& filepath) const {
        return models_.word_doc && bos::formats::OpenXml::export_docx(*models_.word_doc, filepath);
    }

    // --- BriansSheets Freeze Panes (Frozen Header Rows & Columns) ---
    void set_frozen_panes(size_t frozen_rows, uint32_t frozen_cols) noexcept {
        frozen_rows_ = frozen_rows;
        frozen_cols_ = frozen_cols;
        if (sheet_scroll_row_ < frozen_rows_) sheet_scroll_row_ = frozen_rows_;
        if (sheet_scroll_col_ < frozen_cols_) sheet_scroll_col_ = frozen_cols_;
    }

    void freeze_panes_at_selection() noexcept {
        set_frozen_panes(selected_row_, selected_col_);
    }

    void unfreeze_panes() noexcept {
        frozen_rows_ = 0;
        frozen_cols_ = 0;
        sheet_scroll_row_ = 0;
        sheet_scroll_col_ = 0;
    }

    [[nodiscard]] size_t frozen_rows() const noexcept { return frozen_rows_; }
    [[nodiscard]] uint32_t frozen_cols() const noexcept { return frozen_cols_; }

    void scroll_sheet_viewport(int d_col, int d_row) noexcept {
        const int64_t next_c = std::max<int64_t>(
            static_cast<int64_t>(frozen_cols_),
            static_cast<int64_t>(sheet_scroll_col_) + d_col);
        const int64_t next_r = std::max<int64_t>(
            static_cast<int64_t>(frozen_rows_),
            static_cast<int64_t>(sheet_scroll_row_) + d_row);
        sheet_scroll_col_ = static_cast<uint32_t>(next_c);
        sheet_scroll_row_ = static_cast<size_t>(next_r);
    }

    [[nodiscard]] std::pair<uint32_t, size_t> resolve_viewport_cell(uint32_t vis_c, size_t vis_r) const noexcept {
        const uint32_t actual_c = (vis_c < frozen_cols_)
            ? vis_c
            : (sheet_scroll_col_ + (vis_c - frozen_cols_));
        const size_t actual_r = (vis_r < frozen_rows_)
            ? vis_r
            : (sheet_scroll_row_ + (vis_r - frozen_rows_));
        return {actual_c, actual_r};
    }

    // --- BriansSheets Conditional Formatting Rules (> Threshold, < Threshold, Color Scales) ---
    void add_conditional_format_rule(bos::sheets::ConditionalFormatRule rule) {
        cond_format_rules_.push_back(rule);
    }

    void clear_conditional_format_rules() noexcept {
        cond_format_rules_.clear();
    }

    [[nodiscard]] std::optional<uint32_t> evaluate_cell_highlight_argb(uint32_t col, size_t row) const noexcept {
        if (!models_.sheet_store || cond_format_rules_.empty()) return std::nullopt;
        return bos::sheets::ConditionalFormatEngine::evaluate_cell_bg(
            *models_.sheet_store, cond_format_rules_, col, row);
    }

    // --- BriansSheets Cell Range Drag-Selection (A1:C4) & Auto-Sum (Alt+=) ---
    void select_sheet_range(uint32_t c0, size_t r0, uint32_t c1, size_t r1) {
        selection_anchor_col_ = c0;
        selection_anchor_row_ = r0;
        selected_col_ = c1;
        selected_row_ = r1;
        sync_formula_bar_from_selection();
    }

    [[nodiscard]] bool is_cell_in_selection(uint32_t col, size_t row) const noexcept {
        const uint32_t min_c = std::min(selection_anchor_col_, selected_col_);
        const uint32_t max_c = std::max(selection_anchor_col_, selected_col_);
        const size_t min_r = std::min(selection_anchor_row_, selected_row_);
        const size_t max_r = std::max(selection_anchor_row_, selected_row_);
        return col >= min_c && col <= max_c && row >= min_r && row <= max_r;
    }

    [[nodiscard]] std::string selected_range_label() const {
        const uint32_t min_c = std::min(selection_anchor_col_, selected_col_);
        const uint32_t max_c = std::max(selection_anchor_col_, selected_col_);
        const size_t min_r = std::min(selection_anchor_row_, selected_row_);
        const size_t max_r = std::max(selection_anchor_row_, selected_row_);
        const std::string start_lbl = format_cell_coord(min_c, min_r);
        if (min_c == max_c && min_r == max_r) return start_lbl;
        return start_lbl + ":" + format_cell_coord(max_c, max_r);
    }

    // Auto-Sum (Alt+=): sums active multi-cell range into bottom-adjacent cell,
    // or scans upward/leftward contiguous numeric cells from the active cell.
    bool trigger_auto_sum() {
        if (!models_.sheet_store) return false;

        const uint32_t min_c = std::min(selection_anchor_col_, selected_col_);
        const uint32_t max_c = std::max(selection_anchor_col_, selected_col_);
        const size_t min_r = std::min(selection_anchor_row_, selected_row_);
        const size_t max_r = std::max(selection_anchor_row_, selected_row_);

        // Case A: Multi-cell range selected -> write =SUM(min:max) into cell immediately below range
        if (min_c != max_c || min_r != max_r) {
            const std::string range_str = format_cell_coord(min_c, min_r) + ":" + format_cell_coord(max_c, max_r);
            const size_t target_r = max_r + 1;
            select_sheet_cell(min_c, target_r);
            return commit_formula_bar("=SUM(" + range_str + ")");
        }

        // Case B: Single cell selected -> scan upward for contiguous numeric cells
        if (selected_row_ > 0 &&
            std::holds_alternative<double>(models_.sheet_store->get_cell(selected_col_, selected_row_ - 1))) {
            size_t top_r = selected_row_ - 1;
            while (top_r > 0 &&
                   std::holds_alternative<double>(models_.sheet_store->get_cell(selected_col_, top_r - 1))) {
                --top_r;
            }
            const std::string range_str = format_cell_coord(selected_col_, top_r) + ":" +
                                          format_cell_coord(selected_col_, selected_row_ - 1);
            return commit_formula_bar("=SUM(" + range_str + ")");
        }

        // Case C: Scan leftward for contiguous numeric cells
        if (selected_col_ > 0 &&
            std::holds_alternative<double>(models_.sheet_store->get_cell(selected_col_ - 1, selected_row_))) {
            uint32_t left_c = selected_col_ - 1;
            while (left_c > 0 &&
                   std::holds_alternative<double>(models_.sheet_store->get_cell(left_c - 1, selected_row_))) {
                --left_c;
            }
            const std::string range_str = format_cell_coord(left_c, selected_row_) + ":" +
                                          format_cell_coord(selected_col_ - 1, selected_row_);
            return commit_formula_bar("=SUM(" + range_str + ")");
        }
        return false;
    }

    // --- BriansSheets Keyboard Cell Navigation & Formula Bar Commit ---
    void move_sheet_selection(int d_col, int d_row) {
        const int64_t next_c = std::max<int64_t>(0, static_cast<int64_t>(selected_col_) + d_col);
        const int64_t next_r = std::max<int64_t>(0, static_cast<int64_t>(selected_row_) + d_row);
        select_sheet_cell(static_cast<uint32_t>(next_c), static_cast<size_t>(next_r));
    }

    bool commit_formula_bar_and_advance() {
        if (!commit_formula_bar(formula_bar_buf_.data())) return false;
        move_sheet_selection(0, 1);
        return true;
    }

    // --- BriansSheets Multi-Column Sorting (A->Z / Z->A) & Auto-Filter ---
    bool sort_active_sheet(const std::vector<bos::sheets::SortKey>& keys, bool has_header = true) {
        if (!models_.sheet_store || keys.empty()) return false;
        const auto [cols, rows] = models_.sheet_store->used_extent();
        const size_t first = has_header ? 1 : 0;
        if (rows <= first + 1) return true;
        const auto order = bos::sheets::SheetSortFilterEngine::sorted_rows(*models_.sheet_store, keys, first, rows - 1);
        const size_t sheet = workbook_.active_index();
        std::vector<CellEdit> edits;
        for (size_t i = 0; i < order.size(); ++i) {
            if (order[i] == first + i) continue;
            for (uint32_t c = 0; c < cols; ++c) {
                CellContent content = cell_content({sheet, c, order[i]});
                if (!content.formula.empty()) {
                    content.formula = bos::sheets::FormulaEngine::shift_references(content.formula, 0, static_cast<int64_t>(first + i) - static_cast<int64_t>(order[i]));
                }
                edits.push_back({{sheet, c, first + i}, std::move(content)});
            }
        }
        edit_cells(edits);
        return true;
    }

    bool sort_active_column(bool ascending, bool has_header = true) {
        return sort_active_sheet({{selected_col_, ascending}}, has_header);
    }

    void set_sheet_auto_filter(uint32_t col, std::string_view query) {
        sheet_filter_col_ = col;
        copy_to_buf(sheet_filter_buf_, query);
        active_sheet_filters_.clear();
        if (!query.empty()) {
            active_sheet_filters_.push_back({col, std::string(query)});
        }
    }

    void clear_sheet_auto_filter() noexcept {
        sheet_filter_buf_[0] = '\0';
        active_sheet_filters_.clear();
    }

    [[nodiscard]] std::vector<size_t> visible_sheet_rows(size_t total_rows = 32) const {
        if (!models_.sheet_store) return {};
        return bos::sheets::SheetSortFilterEngine::filter_visible_rows(
            *models_.sheet_store, active_sheet_filters_, total_rows, true);
    }

    // --- BriansSheets CSV / TSV Export & Import ---
    bool export_active_sheet_csv(std::string_view path_override = "", char delimiter = 0) const {
        if (!models_.sheet_store) return false;
        const std::string default_fn = workbook_.active_sheet().name + ".csv";
        auto target = bos::core::NativeFileDialog::save_csv_dialog(default_fn, path_override);
        if (!target) return false;

        char delim = delimiter;
        if (delim == 0) {
            const std::string ext = target->extension().string();
            delim = (ext == ".tsv" || ext == ".TSV") ? '\t' : ',';
        }
        return bos::sheets::CsvCodec::write_file(*target, *models_.sheet_store, delim);
    }

    bool import_active_sheet_csv(std::string_view path_override = "", char delimiter = 0) {
        if (!models_.sheet_store) return false;
        auto target = bos::core::NativeFileDialog::open_csv_dialog(path_override);
        if (!target) return false;

        char delim = delimiter;
        if (delim == 0) {
            const std::string ext = target->extension().string();
            delim = (ext == ".tsv" || ext == ".TSV") ? '\t' : ',';
        }

        std::vector<std::vector<std::string>> grid;
        if (!bos::sheets::CsvCodec::read_file_grid(*target, grid, delim)) return false;

        // The file replaces the contents of the active tab
        const size_t sheet = workbook_.active_index();
        std::map<bos::sheets::FormulaKey, CellContent> cells;
        models_.sheet_store->for_each_cell([&](uint32_t c, size_t r, const bos::sheets::CellValue&) { cells[{sheet, c, r}] = {}; });
        for (size_t r = 0; r < grid.size(); ++r) {
            for (uint32_t c = 0; c < grid[r].size(); ++c) {
                if (!grid[r][c].empty()) cells[{sheet, c, r}] = parse_cell_input(grid[r][c]);
            }
        }
        edit_cells({cells.begin(), cells.end()});
        return true;
    }

    // --- BriansDB (.bdb) browser and query builder ---
    void refresh_bdb_browser(const std::filesystem::path& dir) {
        bdb_scan_dir_ = dir;
        bdb_files_ = bos::sheets::BDBCatalog::scan_directory(dir);
        selected_bdb_idx_ = 0;
        if (!bdb_files_.empty()) select_bdb_file(0);
        if (models_.sql_driver) models_.sql_driver->set_search_directory(dir);
    }

    void select_bdb_file(size_t index) {
        if (index >= bdb_files_.size()) return;
        selected_bdb_idx_ = index;
        selected_bdb_table_idx_ = 0;
        query_spec_ = {};
        query_spec_.db_path = bdb_files_[index].full_path.string();
        if (!bdb_files_[index].tables.empty()) {
            query_spec_.table_name = bdb_files_[index].tables[0].table_name;
            query_spec_.selected_columns = bdb_files_[index].tables[0].columns;
        }
    }

    [[nodiscard]] const std::vector<bos::sheets::BDBFileEntry>& bdb_files() const noexcept { return bdb_files_; }

    // Puts the built =SQL(...) formula into the selected cell
    bool execute_query_builder_into_selection() {
        const std::string formula = bos::sheets::BDBCatalog::build_sql_formula(query_spec_);
        return !formula.empty() && commit_formula_bar(formula);
    }

    // Writes the active tab as a .bdb table: the first row holds the column names
    bool export_active_sheet_bdb(const std::filesystem::path& path) const {
        const auto& tab = workbook_.active_sheet();
        const auto [cols, rows] = tab.store.used_extent();
        if (cols == 0 || rows == 0) return false;
        bos::sheets::SQLResultTable table;
        for (uint32_t c = 0; c < cols; ++c) {
            const std::string name = inspect_value_text(tab.store.get_cell(c, 0));
            table.column_names.push_back(name.empty() ? bos::sheets::FormulaEngine::column_name(c) : name);
        }
        for (size_t r = 1; r < rows; ++r) {
            std::vector<bos::sheets::SQLFieldValue> row;
            for (uint32_t c = 0; c < cols; ++c) row.push_back(tab.store.get_cell(c, r));
            table.rows.push_back(std::move(row));
        }
        return bos::sheets::BriansDBDriver::write_binary_bdb_file(path, tab.name, table);
    }

    // --- Cell editing: every change goes through edit_cells, is undoable and recalculates ---
    struct CellContent {
        std::string formula; // "=..." or empty
        bos::sheets::CellValue value;
        std::optional<bos::sheets::CellNumberFormat> format;
    };
    using CellEdit = std::pair<bos::sheets::FormulaKey, CellContent>;

    [[nodiscard]] CellContent cell_content(const bos::sheets::FormulaKey& k) const {
        CellContent out;
        const std::string key = k.str();
        if (const auto f = workbook_formulas_.find(key); f != workbook_formulas_.end()) out.formula = f->second;
        else if (!calculator_.is_spilled(k)) out.value = workbook_.sheets()[k.sheet].store.get_cell(k.col, k.row);
        if (const auto f = cell_number_formats_.find(key); f != cell_number_formats_.end()) out.format = f->second;
        return out;
    }

    // What typing `text` into a cell means: formula, number, 12%, $1,234.50, TRUE or text.
    // A leading apostrophe keeps anything as text.
    [[nodiscard]] static CellContent parse_cell_input(std::string_view text) {
        CellContent out;
        if (text.empty()) return out;
        if (text.front() == '\'') { out.value = std::string(text.substr(1)); return out; }
        if (text.front() == '=' && text.size() > 1) { out.formula = std::string(text); return out; }
        std::string plain(text);
        if (const auto n = bos::sheets::CsvCodec::parse_plain_number(plain)) { out.value = *n; return out; }
        const bool percent = plain.ends_with('%');
        const bool dollar = plain.starts_with('$') || plain.starts_with("-$");
        if (percent) plain.pop_back();
        if (dollar) plain.erase(plain.find('$'), 1);
        const size_t comma = plain.find(',');
        // Commas count only as thousands separators: 1,234,567.5 but not 1,2,3 or 1234,5
        bool grouped = comma != std::string::npos;
        if (grouped) {
            const size_t first = plain.starts_with('-') ? 1 : 0;
            const size_t end = std::min(plain.find('.'), plain.size());
            size_t group = 0;
            bool leading = true;
            for (size_t i = first; i < end; ++i) {
                if (plain[i] != ',') { ++group; continue; }
                grouped = grouped && (leading ? group >= 1 && group <= 3 : group == 3);
                leading = false;
                group = 0;
            }
            grouped = grouped && comma < end && group == 3 && plain.find(',', end) == std::string::npos;
        }
        if (grouped) std::erase(plain, ',');
        if (!plain.empty() && (percent || dollar || comma != std::string::npos)) {
            if (const auto n = bos::sheets::CsvCodec::parse_plain_number(plain)) {
                const size_t dot = plain.find('.');
                const auto places = static_cast<uint8_t>(dot == std::string::npos ? 0 : std::min<size_t>(plain.size() - dot - 1, 6));
                out.value = percent ? *n / 100.0 : *n;
                out.format = bos::sheets::CellNumberFormat{percent ? bos::sheets::NumberStyleKind::Percentage : dollar ? bos::sheets::NumberStyleKind::Currency : bos::sheets::NumberStyleKind::Fixed, places, '$'};
                return out;
            }
        }
        const std::string up = to_upper_copy(text);
        out.value = up == "TRUE" || up == "FALSE" ? up : std::string(text);
        return out;
    }

    void edit_cells(const std::vector<CellEdit>& edits) {
        if (edits.empty()) return;
        SheetUndo undo;
        for (const auto& [key, content] : edits) undo.push_back({key, cell_content(key), content});
        for (const auto& [key, content] : edits) put_cell(key, content);
        sheet_undo_.push_back(std::move(undo));
        if (sheet_undo_.size() > 200) sheet_undo_.erase(sheet_undo_.begin());
        sheet_redo_.clear();
        recalculate_workbook();
    }

    bool sheet_undo() { return replay_sheet_edit(sheet_undo_, sheet_redo_, true); }
    bool sheet_redo() { return replay_sheet_edit(sheet_redo_, sheet_undo_, false); }

    // Undo and redo for whichever app is active
    bool undo() {
        if (active_app_ == ActiveApp::Word) return word_undo();
        if (active_app_ == ActiveApp::Sheets) return sheet_undo();
        return active_app_ == ActiveApp::Slides && slide_undo();
    }
    bool redo() {
        if (active_app_ == ActiveApp::Word) return word_redo();
        if (active_app_ == ActiveApp::Sheets) return sheet_redo();
        return active_app_ == ActiveApp::Slides && slide_redo();
    }

    // --- Find & Replace Engine (Cmd+F / Cmd+H) across BriansWord & BriansSheets ---
    void open_find_replace(bool focus_replace = false) noexcept {
        find_replace_open_ = true;
        find_replace_focus_replace_ = focus_replace;
    }

    void close_find_replace() noexcept {
        find_replace_open_ = false;
    }

    [[nodiscard]] bool is_find_replace_open() const noexcept {
        return find_replace_open_;
    }

    void set_find_replace_terms(std::string_view find_term, std::string_view replace_term = "") {
        copy_to_buf(find_term_buf_, find_term);
        copy_to_buf(replace_term_buf_, replace_term);
    }

    bool find_next_match() {
        const std::string_view needle(find_term_buf_.data());
        if (needle.empty()) return false;

        if (active_app_ == ActiveApp::Word && models_.word_doc) {
            const std::string text = models_.word_doc->buffer().str();
            const size_t search_from = (word_caret_pos_ < text.size()) ? word_caret_pos_ : 0;
            auto match = bos::core::FindReplaceEngine::find_next_text(text, needle, search_from);
            if (!match) {
                copy_to_buf(find_status_buf_, "No matches found");
                return false;
            }
            word_caret_pos_ = match->offset + match->length;
            copy_to_buf(find_status_buf_, "Found at offset " + std::to_string(match->offset));
            return true;
        }

        if (active_app_ == ActiveApp::Sheets) {
            // From the cell after the selection through all tabs and back to it
            const size_t start = workbook_.active_index();
            const auto after_selection = [&](size_t r, uint32_t c) { return r > selected_row_ || (r == selected_row_ && c > selected_col_); };
            for (size_t step = 0; step <= workbook_.sheet_count(); ++step) {
                const size_t s_idx = (start + step) % workbook_.sheet_count();
                std::optional<std::pair<size_t, uint32_t>> best;
                workbook_.sheets()[s_idx].store.for_each_cell([&](uint32_t c, size_t r, const bos::sheets::CellValue&) {
                    if (step == 0 && !after_selection(r, c)) return;
                    if (step == workbook_.sheet_count() && after_selection(r, c)) return;
                    if (best && *best <= std::make_pair(r, c)) return;
                    if (inspect_workbook_cell_text(s_idx, c, r).find(needle) != std::string::npos) best = {r, c};
                });
                if (!best) continue;
                (void)select_sheet_tab(s_idx);
                select_sheet_cell(best->second, best->first);
                copy_to_buf(find_status_buf_, "Matched " + workbook_.sheets()[s_idx].name + "!" + selected_cell_label());
                return true;
            }
            copy_to_buf(find_status_buf_, "No cell matches");
            return false;
        }
        return false;
    }

    size_t replace_all_matches() {
        const std::string_view needle(find_term_buf_.data());
        const std::string_view repl(replace_term_buf_.data());
        if (needle.empty()) return 0;

        if (active_app_ == ActiveApp::Word && models_.word_doc) {
            const std::string original = models_.word_doc->buffer().str();
            const auto matches = bos::core::FindReplaceEngine::find_all_text(original, needle);
            if (matches.empty()) {
                copy_to_buf(find_status_buf_, "0 replacements");
                return 0;
            }
            std::string after = original;
            (void)bos::core::FindReplaceEngine::replace_all_in_string(after, needle, repl);
            edit_word_text(after);
            word_caret_pos_ = std::min(word_caret_pos_, models_.word_doc->buffer().str().size());
            copy_to_buf(find_status_buf_, "Replaced " + std::to_string(matches.size()) + " match(es)");
            return matches.size();
        }

        if (active_app_ == ActiveApp::Sheets) {
            size_t replaced_cells = 0;
            std::vector<CellEdit> edits;
            for (size_t s_idx = 0; s_idx < workbook_.sheet_count(); ++s_idx) {
                workbook_.sheets()[s_idx].store.for_each_cell([&](uint32_t c, size_t r, const bos::sheets::CellValue&) {
                    const bos::sheets::FormulaKey key{s_idx, c, r};
                    if (calculator_.is_spilled(key)) return;
                    std::string text = inspect_workbook_cell_text(s_idx, c, r);
                    const size_t n = bos::core::FindReplaceEngine::replace_all_in_string(text, needle, repl);
                    if (n == 0) return;
                    replaced_cells += n;
                    CellContent content = parse_cell_input(text);
                    if (!content.format) content.format = cell_content(key).format;
                    edits.push_back({key, std::move(content)});
                });
            }
            edit_cells(edits);
            copy_to_buf(find_status_buf_, "Replaced " + std::to_string(replaced_cells) + " cell match(es)");
            return replaced_cells;
        }
        return 0;
    }

    // --- Cross-Platform & TriadOS IPC Clipboard (Cmd+C / Cmd+V) ---
    bool copy_active_selection_to_clipboard() {
        if (active_app_ == ActiveApp::Word && models_.word_doc) {
            return bos::core::SystemClipboard::copy_text(models_.word_doc->buffer().str());
        }
        if (active_app_ == ActiveApp::Sheets && models_.sheet_store) {
            const auto [c0, r0, c1, r1] = selection_bounds();
            const size_t sheet = workbook_.active_index();
            std::string text;
            sheet_clipboard_ = {};
            sheet_clipboard_.col = c0;
            sheet_clipboard_.row = r0;
            for (size_t r = r0; r <= r1; ++r) {
                sheet_clipboard_.rows.emplace_back();
                for (uint32_t c = c0; c <= c1; ++c) {
                    if (c > c0) text.push_back('\t');
                    const auto v = models_.sheet_store->get_cell(c, r);
                    if (std::holds_alternative<double>(v)) text += bos::sheets::CsvCodec::number_text(std::get<double>(v));
                    else if (std::holds_alternative<std::string>(v)) text += tsv_field(std::get<std::string>(v));
                    sheet_clipboard_.rows.back().push_back(cell_content({sheet, c, r}));
                }
                if (r < r1) text.push_back('\n');
            }
            sheet_clipboard_.text = text;
            return bos::core::SystemClipboard::copy_text(text);
        }
        if (active_app_ == ActiveApp::Slides && models_.slide_deck && !models_.slide_deck->slides().empty()) {
            const size_t idx = std::min(active_slide_idx_, models_.slide_deck->slides().size() - 1);
            const auto& slide = models_.slide_deck->slides()[idx];
            if (selected_slide_element_ && *selected_slide_element_ < slide.elements.size()) {
                return bos::core::SystemClipboard::copy_text(slide.elements[*selected_slide_element_].content);
            }
            return bos::core::SystemClipboard::copy_text(slide.title);
        }
        return false;
    }

    bool paste_clipboard_into_active() {
        const std::string text = bos::core::SystemClipboard::paste_text();
        if (text.empty()) return false;

        if (active_app_ == ActiveApp::Word && models_.word_doc) {
            word_caret_pos_ = std::min(word_caret_pos_, models_.word_doc->buffer().str().size());
            models_.word_doc->history().push_and_execute(
                std::make_unique<bos::core::InsertTextCommand>(*models_.word_doc, word_caret_pos_, text)
            );
            word_caret_pos_ += text.size();
            sync_word_buffer_from_model();
            return true;
        }
        if (active_app_ == ActiveApp::Sheets && models_.sheet_store) {
            return paste_text_into_sheet(text);
        }
        if (active_app_ == ActiveApp::Slides && models_.slide_deck) {
            add_new_slide("Pasted Slide");
            add_text_element(text);
            return true;
        }
        return false;
    }

    // Pastes a block of cells at the selection. A block copied here keeps its formulas,
    // with their relative references moved along.
    bool paste_text_into_sheet(const std::string& text) {
        if (text.empty()) return false;
        const auto [c0, r0, c1, r1] = selection_bounds();
        const size_t sheet = workbook_.active_index();
        std::vector<CellEdit> edits;
        const auto put = [&](uint32_t c, size_t r, CellContent content) {
            if (c0 + c < bos::sheets::kMaxSheetCols && r0 + r < bos::sheets::kMaxSheetRows) edits.push_back({{sheet, c0 + c, r0 + r}, std::move(content)});
        };
        std::string normalized = text;
        std::erase(normalized, '\r');
        while (normalized.ends_with('\n')) normalized.pop_back();
        std::string own = sheet_clipboard_.text;
        while (own.ends_with('\n')) own.pop_back();
        if (!sheet_clipboard_.rows.empty() && own == normalized) {
            for (size_t r = 0; r < sheet_clipboard_.rows.size(); ++r) {
                for (uint32_t c = 0; c < sheet_clipboard_.rows[r].size(); ++c) {
                    CellContent content = sheet_clipboard_.rows[r][c];
                    if (!content.formula.empty()) {
                        content.formula = bos::sheets::FormulaEngine::shift_references(content.formula, static_cast<int64_t>(c0) - sheet_clipboard_.col,
                                                                                       static_cast<int64_t>(r0) - static_cast<int64_t>(sheet_clipboard_.row));
                    }
                    put(c, r, std::move(content));
                }
            }
        } else {
            const auto grid = bos::sheets::CsvCodec::parse_grid(normalized, '\t');
            for (size_t r = 0; r < grid.size(); ++r) for (uint32_t c = 0; c < grid[r].size(); ++c) put(c, r, parse_cell_input(grid[r][c]));
        }
        edit_cells(edits);
        return !edits.empty();
    }

    // Repeats the top (or left) cells of the selection over the rest of it
    bool fill_selection(bool down) {
        const auto [c0, r0, c1, r1] = selection_bounds();
        const size_t sheet = workbook_.active_index();
        std::vector<CellEdit> edits;
        for (size_t r = down ? r0 + 1 : r0; r <= r1; ++r) {
            for (uint32_t c = down ? c0 : c0 + 1; c <= c1; ++c) {
                CellContent content = cell_content({sheet, down ? c : c0, down ? r0 : r});
                if (!content.formula.empty()) {
                    content.formula = bos::sheets::FormulaEngine::shift_references(content.formula, down ? 0 : static_cast<int64_t>(c) - c0,
                                                                                   down ? static_cast<int64_t>(r) - static_cast<int64_t>(r0) : 0);
                }
                edits.push_back({{sheet, c, r}, std::move(content)});
            }
        }
        edit_cells(edits);
        return !edits.empty();
    }

    void clear_selection() {
        const auto [c0, r0, c1, r1] = selection_bounds();
        std::vector<CellEdit> edits;
        for (size_t r = r0; r <= r1; ++r) {
            for (uint32_t c = c0; c <= c1; ++c) {
                const bos::sheets::FormulaKey key{workbook_.active_index(), c, r};
                CellContent content;
                content.format = cell_content(key).format;
                edits.push_back({key, std::move(content)});
            }
        }
        edit_cells(edits);
    }

    // --- Live BriansMail Search Filter & HTML/Markdown Preview API ---
    void set_mail_search_query(std::string_view query) {
        copy_to_buf(mail_search_buf_, query);
        selected_mail_idx_ = 0;
    }

    [[nodiscard]] std::string mail_search_query() const {
        return std::string(mail_search_buf_.data());
    }


    [[nodiscard]] std::vector<bos::mail::MailPreviewLine> render_selected_mail_preview() const {
        const auto msgs = filtered_mail_messages();
        if (msgs.empty()) return {};
        const size_t idx = std::min(selected_mail_idx_, msgs.size() - 1);
        return bos::mail::MailPreviewRenderer::render_body(msgs[idx]->body_html.empty() ? msgs[idx]->body_plain : msgs[idx]->body_html);
    }

    // --- Multi-Sheet Workbook Tabs (Sheet1, Sheet2, + Add Sheet) ---
    size_t add_sheet_tab(std::string name = "") {
        const size_t idx = workbook_.add_sheet(std::move(name));
        models_.sheet_store = &workbook_.active_sheet().store;
        sync_formula_bar_from_selection();
        return idx;
    }

    // Renames a tab and every formula reference to it
    bool rename_sheet_tab(size_t index, const std::string& name) {
        const auto clash = workbook_.find_sheet(name);
        if (index >= workbook_.sheet_count() || name.empty() || name.find_first_of("'!") != std::string::npos || (clash && *clash != index)) return false;
        const std::string old = workbook_.sheets()[index].name;
        for (auto& [key, formula] : workbook_formulas_) formula = bos::sheets::FormulaEngine::rename_sheet(formula, old, name);
        workbook_.sheet_at(index).name = name;
        recalculate_workbook();
        return true;
    }

    bool select_sheet_tab(size_t index) {
        if (!workbook_.select_sheet(index)) return false;
        models_.sheet_store = &workbook_.active_sheet().store;
        sync_formula_bar_from_selection();
        return true;
    }

    [[nodiscard]] const bos::sheets::WorkbookStore& workbook() const noexcept { return workbook_; }

    bool export_slides_to_pdf(const std::filesystem::path& filepath = "BriansSlides_Export.pdf") const {
        if (!models_.slide_deck) return false;
        return bos::formats::PDFExporter::export_slides(*models_.slide_deck, slide_styles(), filepath);
    }

    // --- Native .bos Container Save / Open Dialogs (Cmd+S / Cmd+O) ---
    template <typename DocT>
    static bool write_doc_bos(const std::filesystem::path& target_path, const DocT& doc) {
        return bos::core::IGDCCodecBridge::save_document(doc, target_path);
    }

    template <typename DocT>
    static bool read_doc_bos(const std::filesystem::path& target_path, DocT& doc) {
        return bos::core::IGDCCodecBridge::load_document(doc, target_path);
    }

    // Saves the document of the active app. The file kind follows the extension, so
    // Word also writes .docx/.md/.txt and Sheets also writes .xlsx/.csv/.tsv.
    bool save_workspace_bos(std::string_view path_override = "") {
        static constexpr const char* kNames[] = {"Document.bos", "Workbook.bos", "Slides.bos", "Mail.bos"};
        const auto target = bos::core::NativeFileDialog::save_bos_dialog(kNames[static_cast<size_t>(active_app_)], path_override);
        if (!target) return false;
        const std::string ext = to_lower_copy(target->extension().string());
        bool ok = false;
        bool native = false;
        if (active_app_ == ActiveApp::Word && models_.word_doc) {
            if (ext == ".docx") ok = export_word_docx(*target);
            else if (ext == ".md" || ext == ".txt") ok = export_word_markdown(*target);
            else { stamp_metadata(*models_.word_doc, *target); native = true; ok = write_doc_bos(*target, *models_.word_doc); }
        } else if (active_app_ == ActiveApp::Sheets) {
            auto wb = workbook_document();
            if (ext == ".xlsx") ok = bos::formats::OpenXml::export_xlsx(wb, *target);
            else if (ext == ".csv" || ext == ".tsv") ok = export_active_sheet_csv(target->string());
            else { stamp_metadata(wb, *target); native = true; ok = write_doc_bos(*target, wb); }
        } else if (active_app_ == ActiveApp::Slides && models_.slide_deck) {
            store_slide_properties();
            stamp_metadata(*models_.slide_deck, *target);
            native = true;
            ok = write_doc_bos(*target, *models_.slide_deck);
        } else if (active_app_ == ActiveApp::Mail && models_.mail_store) {
            store_mail_properties();
            stamp_metadata(*models_.mail_store, *target);
            native = true;
            ok = write_doc_bos(*target, *models_.mail_store);
        }
        if (ok && native) {
            last_bos_path_ = target->string();
            document_paths_[static_cast<size_t>(active_app_)] = last_bos_path_;
        }
        return ok;
    }

    // Opens a file into the active app. .docx/.md/.txt, .xlsx/.csv/.tsv and .eml/.mbox
    // files and any .bos file switch to the app they belong to.
    bool open_workspace_bos(std::string_view path_override = "") {
        const auto target = bos::core::NativeFileDialog::open_bos_dialog(path_override);
        if (!target) return false;
        const std::string ext = to_lower_copy(target->extension().string());
        const auto opened = [&](ActiveApp app, bool native) {
            switch_workspace(app);
            document_paths_[static_cast<size_t>(app)] = native ? target->string() : std::string();
            if (native) last_bos_path_ = target->string();
            return true;
        };
        if (models_.word_doc && (ext == ".docx" || ext == ".md" || ext == ".txt")) {
            if (ext == ".docx") {
                if (!bos::formats::OpenXml::import_docx(*target, *models_.word_doc)) return false;
            } else {
                std::ifstream in(*target, std::ios::binary);
                if (!in) return false;
                models_.word_doc->buffer() = bos::word::PieceTable(std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()));
                models_.word_doc->history().clear();
            }
            models_.word_doc->metadata().title = target->stem().string();
            word_caret_pos_ = 0;
            return opened(ActiveApp::Word, false);
        }
        if (ext == ".xlsx" || ext == ".csv" || ext == ".tsv") {
            bos::sheets::WorkbookDocument wb;
            if (ext == ".xlsx") {
                if (!bos::formats::OpenXml::import_xlsx(*target, wb)) return false;
            } else {
                std::vector<std::vector<std::string>> grid;
                if (!bos::sheets::CsvCodec::read_file_grid(*target, grid, ext == ".tsv" ? '\t' : ',')) return false;
                bos::sheets::CsvCodec::load_grid(wb.workbook().active_sheet().store, grid);
            }
            adopt_workbook(std::move(wb));
            return opened(ActiveApp::Sheets, false);
        }
        if (models_.mail_store && ext == ".eml") {
            std::ifstream in(*target, std::ios::binary);
            if (!in) return false;
            models_.mail_store->ingest_raw_mime(std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()));
            switch_workspace(ActiveApp::Mail);
            return true;
        }

        const auto header = bos::core::IGDCCodecBridge::read_header(*target);
        if (!header) return false;
        if (header->doc_type == bos::core::DocumentType::Word && models_.word_doc) {
            if (!read_doc_bos(*target, *models_.word_doc)) return false;
            models_.word_doc->history().clear();
            word_caret_pos_ = 0;
            return opened(ActiveApp::Word, true);
        }
        if (header->doc_type == bos::core::DocumentType::Sheets) {
            bos::sheets::WorkbookDocument wb;
            if (!read_doc_bos(*target, wb)) return false;
            adopt_workbook(std::move(wb));
            return opened(ActiveApp::Sheets, true);
        }
        if (header->doc_type == bos::core::DocumentType::Slides && models_.slide_deck) {
            if (!read_doc_bos(*target, *models_.slide_deck)) return false;
            load_slide_properties();
            slide_undo_.clear();
            slide_redo_.clear();
            return opened(ActiveApp::Slides, true);
        }
        if (header->doc_type == bos::core::DocumentType::Mail && models_.mail_store) {
            if (!read_doc_bos(*target, *models_.mail_store)) return false;
            load_mail_properties();
            return opened(ActiveApp::Mail, true);
        }
        return false;
    }

    // File the active document was saved to or opened from; empty if none yet
    [[nodiscard]] const std::string& active_document_path() const noexcept { return document_paths_[static_cast<size_t>(active_app_)]; }

    void set_mail_encryption_password(std::string password) {
        if (models_.mail_store) models_.mail_store->set_encryption_key(std::move(password));
    }

    [[nodiscard]] bos::sheets::WorkbookDocument workbook_document() const {
        bos::sheets::WorkbookDocument wb;
        wb.workbook() = workbook_;
        wb.formulas() = workbook_formulas_;
        wb.number_formats() = cell_number_formats_;
        wb.properties()["frozen"] = std::to_string(frozen_rows_) + ":" + std::to_string(frozen_cols_);
        return wb;
    }

    void adopt_workbook(bos::sheets::WorkbookDocument wb) {
        workbook_ = std::move(wb.workbook());
        workbook_formulas_ = std::move(wb.formulas());
        cell_number_formats_ = std::move(wb.number_formats());
        unsigned long long rows = 0, cols = 0;
        if (std::sscanf(bos::slides::property(wb.properties(), "frozen").c_str(), "%llu:%llu", &rows, &cols) != 2) rows = cols = 0;
        set_frozen_panes(static_cast<size_t>(rows), static_cast<uint32_t>(cols));
        calculator_.reset();
        sheet_undo_.clear();
        sheet_redo_.clear();
        models_.sheet_store = &workbook_.active_sheet().store;
        select_sheet_cell(0, 0);
        recalculate_workbook();
    }

    [[nodiscard]] const std::string& last_bos_file_path() const noexcept { return last_bos_path_; }

    // --- Interactive Slide Drag-and-Drop & Element Inspector API ---
    std::optional<size_t> select_slide_element_at(float px, float py) {
        if (!models_.slide_deck || models_.slide_deck->slides().empty()) return std::nullopt;
        const size_t s_idx = std::min(active_slide_idx_, models_.slide_deck->slides().size() - 1);
        const auto& slide = models_.slide_deck->slides()[s_idx];
        auto hit = TriadHitTester::hit_slide_element(slide, px, py);
        selected_slide_element_ = hit;
        if (hit) {
            dragging_slide_element_ = true;
            drag_offset_x_ = px - slide.elements[*hit].position.x;
            drag_offset_y_ = py - slide.elements[*hit].position.y;
        }
        return hit;
    }

    bool drag_selected_element_to(float px, float py) {
        if (!dragging_slide_element_ || !selected_slide_element_ ||
            !models_.slide_deck || models_.slide_deck->slides().empty()) {
            return false;
        }
        auto& slides = models_.slide_deck->slides();
        auto& slide = slides[std::min(active_slide_idx_, slides.size() - 1)];
        if (*selected_slide_element_ >= slide.elements.size()) return false;

        auto& el = slide.elements[*selected_slide_element_];
        el.position.x = std::max(0.0f, px - drag_offset_x_);
        el.position.y = std::max(48.0f, py - drag_offset_y_);
        return true;
    }

    void end_element_drag() noexcept {
        dragging_slide_element_ = false;
    }

    bool update_selected_element_geometry(float x, float y, float w, float h) {
        if (!selected_slide_element_ || !models_.slide_deck || models_.slide_deck->slides().empty()) return false;
        auto& slides = models_.slide_deck->slides();
        auto& slide = slides[std::min(active_slide_idx_, slides.size() - 1)];
        if (*selected_slide_element_ >= slide.elements.size()) return false;
        slide.elements[*selected_slide_element_].position = {x, y};
        slide.elements[*selected_slide_element_].size = {w, h};
        return true;
    }

    [[nodiscard]] std::optional<size_t> selected_slide_element() const noexcept { return selected_slide_element_; }

    // --- Live BriansSheets Chart & Sparkline API ---
    void set_active_sheet_chart(bos::sheets::SheetChartSpec spec) {
        active_chart_spec_ = std::move(spec);
        has_active_chart_ = true;
    }

    [[nodiscard]] std::vector<bos::sheets::ChartPoint> compute_active_chart_points() const {
        if (!models_.sheet_store || !has_active_chart_) return {};
        return bos::sheets::SheetChartEngine::extract_series(*models_.sheet_store, active_chart_spec_);
    }

    void commit_word_editor_text(std::string_view updated_text) { edit_word_text(updated_text); }

    bool word_undo() {
        if (!models_.word_doc || !models_.word_doc->history().undo()) return false;
        sync_word_buffer_from_model();
        return true;
    }

    bool word_redo() {
        if (!models_.word_doc || !models_.word_doc->history().redo()) return false;
        sync_word_buffer_from_model();
        return true;
    }

    [[nodiscard]] float slide_width() const noexcept { return slide_aspect_ratio_ == SlideAspectRatio::Classic4x3 ? 960.0f : 1280.0f; }

    // --- Slide undo: whole-deck snapshots, taken before each change ---
    void push_slide_undo() {
        if (!models_.slide_deck) return;
        store_slide_properties();
        slide_undo_.push_back({models_.slide_deck->slides(), models_.slide_deck->properties(), active_slide_idx_});
        if (slide_undo_.size() > 100) slide_undo_.erase(slide_undo_.begin());
        slide_redo_.clear();
    }
    bool slide_undo() { return swap_slide_state(slide_undo_, slide_redo_); }
    bool slide_redo() { return swap_slide_state(slide_redo_, slide_undo_); }

    bool delete_active_slide() {
        if (!models_.slide_deck || models_.slide_deck->slides().empty()) return false;
        push_slide_undo(); // Also writes notes, transitions etc. into the slides
        const size_t idx = std::min(active_slide_idx_, models_.slide_deck->slides().size() - 1);
        (void)models_.slide_deck->remove_slide(idx);
        active_slide_idx_ = idx > 0 ? idx - 1 : 0;
        load_slide_properties();
        return true;
    }

    bool add_text_element(std::string text) {
        if (!models_.slide_deck || models_.slide_deck->slides().empty()) return false;
        push_slide_undo();
        auto& slide = models_.slide_deck->slides()[std::min(active_slide_idx_, models_.slide_deck->slides().size() - 1)];
        const float y = 130.0f + 40.0f * static_cast<float>(slide.elements.size() % 8);
        slide.add_textbox({60.0f, y}, {slide_width() - 120.0f, 240.0f}, std::move(text));
        selected_slide_element_ = slide.elements.size() - 1;
        return true;
    }

    bool delete_selected_element() {
        if (!models_.slide_deck || models_.slide_deck->slides().empty() || !selected_slide_element_) return false;
        auto& slide = models_.slide_deck->slides()[std::min(active_slide_idx_, models_.slide_deck->slides().size() - 1)];
        if (*selected_slide_element_ >= slide.elements.size()) return false;
        push_slide_undo();
        slide.elements.erase(slide.elements.begin() + static_cast<std::ptrdiff_t>(*selected_slide_element_));
        selected_slide_element_.reset();
        return true;
    }

    // The look of every slide, as drawn in the window, in PDFs and in HTML
    [[nodiscard]] std::vector<bos::slides::SlideStyle> slide_styles() const {
        if (!models_.slide_deck) return {};
        const_cast<WorkspaceShell*>(this)->store_slide_properties();
        return bos::slides::styles_from_properties(*models_.slide_deck);
    }

    // Copies the shell's slide settings into the deck, which is what gets saved
    void store_slide_properties() {
        if (!models_.slide_deck) return;
        auto& d = models_.slide_deck->properties();
        const auto flag = [](bool b) { return std::string(b ? "1" : "0"); };
        d["theme"] = std::to_string(static_cast<int>(active_slide_theme_));
        d["aspect"] = slide_aspect_ratio_ == SlideAspectRatio::Classic4x3 ? "4:3" : "16:9";
        if (slide_accent_custom_) d["accent"] = bos::slides::color_text(slide_master_typo_.accent_argb); else d.erase("accent");
        if (slide_subtitle_color_override_) d["body_color"] = bos::slides::color_text(*slide_subtitle_color_override_); else d.erase("body_color");
        d["title_scale"] = std::to_string(slide_master_typo_.title_font_scale);
        d["body_scale"] = std::to_string(slide_master_typo_.body_font_scale);
        d["title_align"] = std::to_string(static_cast<int>(slide_title_alignment_));
        d["frame"] = flag(slide_frame_visible_);
        d["progress_bar"] = flag(slide_progress_bar_visible_);
        d["numbers"] = flag(show_slide_numbers_);
        d["bullet"] = std::to_string(static_cast<int>(slide_bullet_style_));
        d["footer"] = slide_footer_text_;
        d["watermark"] = slide_watermark_;
        if (slide_date_visible_) d["date"] = slide_date_text_; else d.erase("date");
        auto& slides = models_.slide_deck->slides();
        for (size_t i = 0; i < slides.size(); ++i) {
            auto& p = slides[i].props;
            p.clear();
            if (const auto n = slide_speaker_notes_.find(i); n != slide_speaker_notes_.end() && !n->second.empty()) p["notes"] = n->second;
            if (const auto t = slide_transitions_.find(i); t != slide_transitions_.end()) {
                p["transition"] = std::to_string(static_cast<int>(t->second.effect)) + ":" + std::to_string(t->second.duration_ms);
            }
            if (const auto b = slide_backgrounds_.find(i); b != slide_backgrounds_.end()) {
                p["bg_top"] = bos::slides::color_text(b->second.top_argb);
                p["bg_bottom"] = bos::slides::color_text(b->second.bottom_argb);
                p["bg_preset"] = std::to_string(static_cast<int>(b->second.gradient));
            }
            if (const auto l = slide_layouts_.find(i); l != slide_layouts_.end()) p["layout"] = std::to_string(static_cast<int>(l->second));
        }
    }

    void load_slide_properties() {
        if (!models_.slide_deck) return;
        using bos::slides::property;
        const auto& d = models_.slide_deck->properties();
        const auto number = [&](const char* key, int fallback) { const std::string v = property(d, key); return v.empty() ? fallback : std::atoi(v.c_str()); };
        active_slide_theme_ = static_cast<bos::slides::SlideThemeKind>(std::clamp(number("theme", 0), 0, 2));
        slide_aspect_ratio_ = property(d, "aspect") == "4:3" ? SlideAspectRatio::Classic4x3 : SlideAspectRatio::Widescreen16x9;
        slide_accent_custom_ = d.contains("accent");
        slide_master_typo_ = {};
        slide_master_typo_.accent_argb = bos::slides::color_property(d, "accent", slide_master_palette().accent_argb);
        slide_master_typo_.title_font_scale = static_cast<uint8_t>(std::clamp(number("title_scale", 2), 1, 4));
        slide_master_typo_.body_font_scale = static_cast<uint8_t>(std::clamp(number("body_scale", 1), 1, 3));
        slide_subtitle_color_override_.reset();
        if (d.contains("body_color")) slide_subtitle_color_override_ = bos::slides::color_property(d, "body_color", 0);
        slide_title_alignment_ = static_cast<SlideTitleAlignment>(std::clamp(number("title_align", 0), 0, 2));
        slide_frame_visible_ = number("frame", 1) != 0;
        slide_progress_bar_visible_ = number("progress_bar", 1) != 0;
        show_slide_numbers_ = number("numbers", 1) != 0;
        slide_bullet_style_ = static_cast<SlideBulletStyle>(std::clamp(number("bullet", 0), 0, 2));
        slide_footer_text_ = property(d, "footer");
        set_slide_watermark(property(d, "watermark"));
        slide_date_visible_ = d.contains("date");
        if (slide_date_visible_) set_slide_date_text(property(d, "date"));

        slide_speaker_notes_ = bos::slides::notes_from_properties(*models_.slide_deck);
        slide_transitions_.clear();
        slide_backgrounds_.clear();
        slide_layouts_.clear();
        exported_slide_charts_.clear();
        const auto& slides = models_.slide_deck->slides();
        for (size_t i = 0; i < slides.size(); ++i) {
            const auto& p = slides[i].props;
            int effect = 0;
            unsigned ms = 0;
            if (std::sscanf(property(p, "transition").c_str(), "%d:%u", &effect, &ms) == 2) {
                slide_transitions_[i] = {static_cast<bos::slides::TransitionEffect>(std::clamp(effect, 0, 3)), ms};
            }
            if (p.contains("bg_top")) {
                slide_backgrounds_[i] = {true, static_cast<SlideGradientPreset>(std::clamp(std::atoi(property(p, "bg_preset", "0").c_str()), 0, 4)),
                                         bos::slides::color_property(p, "bg_top", 0xFF0F172AU), bos::slides::color_property(p, "bg_bottom", 0xFF0F172AU)};
            }
            if (p.contains("layout")) slide_layouts_[i] = static_cast<SlideLayoutKind>(std::clamp(std::atoi(property(p, "layout").c_str()), 0, 2));
            for (const auto& el : slides[i].elements) {
                const auto chart = bos::slides::SlideScene::parse_chart(el.content);
                if (!chart) continue;
                bos::sheets::LiveChartSeries series;
                series.title = chart->title;
                series.kind = chart->kind == "LINE" ? bos::sheets::LiveChartKind::Line : chart->kind == "PIE" ? bos::sheets::LiveChartKind::Pie : bos::sheets::LiveChartKind::Bar;
                for (const auto& [label, value] : chart->points) {
                    series.points.push_back({label, value, 0.0});
                    series.max_value = std::max(series.max_value, value);
                    series.total_value += value;
                }
                exported_slide_charts_[i] = std::move(series);
            }
        }
        selected_slide_element_.reset();
        active_slide_idx_ = slides.empty() ? 0 : std::min(active_slide_idx_, slides.size() - 1);
        sync_slide_buffers_from_model();
        sync_slide_notes_buffer();
    }

    size_t add_new_slide(std::string title, std::string initial_mermaid = "") {
        if (!models_.slide_deck) return 0;
        push_slide_undo();
        auto& slide = models_.slide_deck->add_slide(std::move(title));
        if (!initial_mermaid.empty()) {
            slide.add_mermaid({60.0f, 130.0f}, {slide_width() - 120.0f, 520.0f}, std::move(initial_mermaid));
        }
        active_slide_idx_ = models_.slide_deck->slides().size() - 1;
        sync_slide_buffers_from_model();
        return active_slide_idx_;
    }
    void sync_slide_notes_buffer() {
        copy_to_buf(slide_notes_buf_, active_slide_notes());
    }


    void select_slide(size_t index) {
        if (!models_.slide_deck || models_.slide_deck->slides().empty()) return;
        active_slide_idx_ = std::min(index, models_.slide_deck->slides().size() - 1);
        sync_slide_buffers_from_model();
        sync_slide_notes_buffer();
    }

    void update_active_slide(std::string_view new_title, std::string_view new_mermaid) {
        if (!models_.slide_deck || models_.slide_deck->slides().empty()) return;
        auto& slides = models_.slide_deck->slides();
        auto& slide = slides[active_slide_idx_];
        slide.title = std::string(new_title);

        bool updated_existing = false;
        for (auto& el : slide.elements) {
            if (el.kind == bos::slides::ElementKind::MermaidDiagram) {
                el.content = std::string(new_mermaid);
                updated_existing = true;
                break;
            }
        }
        if (!updated_existing && !new_mermaid.empty()) {
            slide.add_mermaid({60.0f, 130.0f}, {slide_width() - 120.0f, 520.0f}, std::string(new_mermaid));
        }
        sync_slide_buffers_from_model();
    }

    [[nodiscard]] size_t active_slide_index() const noexcept { return active_slide_idx_; }

    void select_sheet_cell(uint32_t col, size_t row) {
        selection_anchor_col_ = col;
        selection_anchor_row_ = row;
        selected_col_ = col;
        selected_row_ = row;
        sync_formula_bar_from_selection();
    }

    [[nodiscard]] std::string selected_cell_label() const {
        std::string col_str;
        uint32_t c = selected_col_ + 1;
        while (c > 0) {
            uint32_t rem = (c - 1) % 26;
            col_str.insert(col_str.begin(), static_cast<char>('A' + rem));
            c = (c - 1) / 26;
        }
        return col_str + std::to_string(selected_row_ + 1);
    }

    // Puts `input` into the selected cell. Returns false if a validation rule refuses
    // it or a formula cannot be read (the cell then shows #ERROR!).
    bool commit_formula_bar(std::string_view input) {
        const size_t sheet = workbook_.active_index();
        if (!cell_validation_.validate_input(sheet, selected_col_, selected_row_, input)) return false;
        const bos::sheets::FormulaKey key{sheet, selected_col_, selected_row_};
        CellContent content = parse_cell_input(input);
        const auto old = cell_content(key);
        if (old.format && (!content.format || old.format->kind != bos::sheets::NumberStyleKind::General)) content.format = old.format;
        const bool valid = content.formula.empty() || bos::sheets::FormulaEngine::parse(content.formula) != nullptr;
        edit_cells({{key, std::move(content)}});
        return valid;
    }

    // Text to edit in the selected cell: its formula, or its value in full precision
    [[nodiscard]] std::string cell_edit_text(size_t sheet, uint32_t col, size_t row) const {
        const auto f = workbook_formulas_.find(make_sheet_cell_key(sheet, col, row));
        if (f != workbook_formulas_.end()) return f->second;
        if (sheet >= workbook_.sheet_count()) return {};
        const auto v = workbook_.sheets()[sheet].store.get_cell(col, row);
        if (std::holds_alternative<double>(v)) return bos::sheets::CsvCodec::number_text(std::get<double>(v));
        if (!std::holds_alternative<std::string>(v)) return {};
        // Text that would turn into something else when typed again gets its apostrophe back
        const std::string& text = std::get<std::string>(v);
        const CellContent again = parse_cell_input(text);
        return !again.formula.empty() || again.value != v ? "'" + text : text;
    }

    [[nodiscard]] const std::unordered_map<std::string, std::string>& workbook_formulas() const noexcept { return workbook_formulas_; }

    [[nodiscard]] std::vector<bos::slides::VectorDiagramScene> build_active_slide_diagrams() const {
        std::vector<bos::slides::VectorDiagramScene> scenes;
        if (!models_.slide_deck || models_.slide_deck->slides().empty()) return scenes;

        const size_t idx = std::min(active_slide_idx_, models_.slide_deck->slides().size() - 1);
        const auto& slide = models_.slide_deck->slides()[idx];
        for (const auto& el : slide.elements) {
            if (el.kind == bos::slides::ElementKind::MermaidDiagram) {
                scenes.push_back(bos::slides::MermaidLayoutEngine::layout_flowchart(el.content, el.position));
            }
        }
        return scenes;
    }

    // Processes a single TriadOS pointer click or keyboard event via TriadHitTester
    void handle_triados_event(const TriadWindowEvent& ev) {
        if (ev.kind == TriadEventKind::WindowResize) {
            (void)triados_backend_.resize_window(ev.new_width, ev.new_height);
            return;
        }
        if (ev.kind == TriadEventKind::SwitchApp && ev.app_index < 4) {
            switch_workspace(static_cast<ActiveApp>(ev.app_index));
            return;
        }
        if (ev.kind == TriadEventKind::PointerMove) {
            if (active_app_ == ActiveApp::Sheets && dragging_sheet_range_) {
                if (auto cell = TriadHitTester::hit_sheet_cell(ev.pointer_x, ev.pointer_y)) {
                    selected_col_ = cell->first;
                    selected_row_ = cell->second;
                }
            } else {
                const auto v = slide_view();
                (void)drag_selected_element_to(static_cast<float>(ev.pointer_x - v.x) / v.scale, static_cast<float>(ev.pointer_y - v.y) / v.scale);
            }
            return;
        }
        if (ev.kind == TriadEventKind::PointerUp) {
            dragging_sheet_range_ = false;
            end_element_drag();
            return;
        }
        if (ev.kind == TriadEventKind::NextSlide && models_.slide_deck) {
            if (active_slide_idx_ + 1 < models_.slide_deck->slides().size()) {
                select_slide(active_slide_idx_ + 1);
            }
            return;
        }
        if (ev.kind == TriadEventKind::PrevSlide && active_slide_idx_ > 0) {
            select_slide(active_slide_idx_ - 1);
            return;
        }
        if (ev.kind == TriadEventKind::PointerClick) {
            if (auto tab = TriadHitTester::hit_ribbon_tab(ev.pointer_x, ev.pointer_y)) {
                switch_workspace(static_cast<ActiveApp>(*tab));
                return;
            }
            if (active_app_ == ActiveApp::Sheets) {
                if (auto cell = TriadHitTester::hit_sheet_cell(ev.pointer_x, ev.pointer_y)) {
                    select_sheet_cell(cell->first, cell->second);
                    return;
                }
            } else if (active_app_ == ActiveApp::Slides && models_.slide_deck) {
                const int nav = TriadHitTester::hit_slide_nav_button(ev.pointer_x, ev.pointer_y);
                if (nav < 0 && active_slide_idx_ > 0) {
                    select_slide(active_slide_idx_ - 1);
                } else if (nav > 0 && active_slide_idx_ + 1 < models_.slide_deck->slides().size()) {
                    select_slide(active_slide_idx_ + 1);
                } else {
                    const auto v = slide_view();
                    (void)select_slide_element_at(static_cast<float>(ev.pointer_x - v.x) / v.scale, static_cast<float>(ev.pointer_y - v.y) / v.scale);
                }
            } else if (active_app_ == ActiveApp::Mail && models_.mail_store) {
                const size_t msg_cnt = std::min<size_t>(filtered_mail_messages().size(), 12);
                if (auto row = TriadHitTester::hit_mail_row(ev.pointer_x, ev.pointer_y, msg_cnt)) {
                    selected_mail_idx_ = *row;
                }
            }
            return;
        }

        // Keyboard editing inside TriadOS framebuffer mode
        if (active_app_ == ActiveApp::Word && models_.word_doc) {
            std::string cur = models_.word_doc->buffer().str();
            word_caret_pos_ = std::min(word_caret_pos_, cur.size());

            if (ev.kind == TriadEventKind::CursorLeft) {
                word_caret_pos_ = previous_char(cur, word_caret_pos_);
            } else if (ev.kind == TriadEventKind::CursorRight) {
                do { if (word_caret_pos_ < cur.size()) ++word_caret_pos_; } while (word_caret_pos_ < cur.size() && (static_cast<unsigned char>(cur[word_caret_pos_]) & 0xC0U) == 0x80U);
            } else if (ev.kind == TriadEventKind::CursorUp) {
                word_caret_pos_ = move_caret_vertical(cur, word_caret_pos_, -1);
            } else if (ev.kind == TriadEventKind::CursorDown) {
                word_caret_pos_ = move_caret_vertical(cur, word_caret_pos_, 1);
            } else if (ev.kind == TriadEventKind::CharInput && ev.ascii_char != 0) {
                models_.word_doc->history().push_and_execute(
                    std::make_unique<bos::core::InsertTextCommand>(*models_.word_doc, word_caret_pos_, std::string(1, ev.ascii_char))
                );
                ++word_caret_pos_;
                sync_word_buffer_from_model();
            } else if (ev.kind == TriadEventKind::Backspace && word_caret_pos_ > 0) {
                const size_t from = previous_char(cur, word_caret_pos_);
                models_.word_doc->history().push_and_execute(
                    std::make_unique<bos::core::DeleteTextCommand>(*models_.word_doc, from, word_caret_pos_ - from)
                );
                word_caret_pos_ = from;
                sync_word_buffer_from_model();
            } else if (ev.kind == TriadEventKind::Enter) {
                models_.word_doc->history().push_and_execute(
                    std::make_unique<bos::core::InsertTextCommand>(*models_.word_doc, word_caret_pos_, "\n")
                );
                ++word_caret_pos_;
                sync_word_buffer_from_model();
            }
        } else if (active_app_ == ActiveApp::Sheets && models_.sheet_store) {
            if (ev.kind == TriadEventKind::CursorLeft) {
                move_sheet_selection(-1, 0);
            } else if (ev.kind == TriadEventKind::CursorRight) {
                move_sheet_selection(1, 0);
            } else if (ev.kind == TriadEventKind::CursorUp) {
                move_sheet_selection(0, -1);
            } else if (ev.kind == TriadEventKind::CursorDown) {
                move_sheet_selection(0, 1);
            } else if (ev.kind == TriadEventKind::CharInput && ev.ascii_char != 0) {
                std::string cur(formula_bar_buf_.data());
                cur.push_back(ev.ascii_char);
                copy_to_buf(formula_bar_buf_, cur);
            } else if (ev.kind == TriadEventKind::Backspace) {
                std::string cur(formula_bar_buf_.data());
                if (!cur.empty()) {
                    cur.pop_back();
                    copy_to_buf(formula_bar_buf_, cur);
                }
            } else if (ev.kind == TriadEventKind::Enter) {
                (void)commit_formula_bar_and_advance();
            }
        }
    }

    TriadOSWindowBackend& triados_backend() noexcept { return triados_backend_; }

    // Where render_triados_frame puts the slide
    struct SlideView { int32_t x; int32_t y; float scale; };
    [[nodiscard]] SlideView slide_view() const noexcept { return {40, 100, 0.85f}; }

    // Renders the active workspace directly into the TriadOS ARGB8888 linear framebuffer
    TriadFramebufferSurface& render_triados_frame() {
        auto& fb = triados_backend_.surface();
        uint32_t bg = 0xFF121826U;
        switch (active_app_) {
            case ActiveApp::Word:   bg = 0xFF121826U; break;
            case ActiveApp::Sheets: bg = 0xFF10241CU; break;
            case ActiveApp::Slides: bg = 0xFF241426U; break;
            case ActiveApp::Mail:   bg = 0xFF221C12U; break;
        }
        fb.clear(bg);

        // Top 48px Ribbon Bar + Active Tab Highlight + Crisp Bitmap Labels
        fb.fill_rect(0, 0, static_cast<int32_t>(fb.width()), 48, 0xFF1A2234U);
        const int32_t tab_x = static_cast<int32_t>(active_app_) * 140 + 8;
        fb.fill_rect(tab_x, 6, 132, 36, 0xFF2A76F6U);

        const char* tab_names[] = {"BriansWord", "BriansSheets", "BriansSlides", "BriansMail"};
        for (int t = 0; t < 4; ++t) {
            fb.draw_text(t * 140 + 24, 16, tab_names[t], (static_cast<int>(active_app_) == t) ? 0xFFFFFFFFU : 0xFF9AA8C7U, 1);
        }

        if (active_app_ == ActiveApp::Word && models_.word_doc) {
            const auto wstats = word_document_stats();
            fb.draw_text(64, 548,
                         "WORDS: " + std::to_string(wstats.word_count) +
                         "  PARAS: " + std::to_string(wstats.paragraph_count) +
                         "  SENT: " + std::to_string(wstats.sentence_count) +
                         "  READ: ~" + std::to_string(wstats.reading_time_minutes) + " MIN",
                         0xFF38BDF8U, 1);
            const int32_t m_x = word_layout_.left_margin_px();
            fb.fill_rect(m_x - 4, 108, 2, 420, 0xFF38BDF8U);
            fb.fill_rect(fb.width() - m_x + 2, 108, 2, 420, 0xFF38BDF8U);
            {
                const auto misspellings = check_word_spelling();
                for (const auto& m : misspellings) {
                    const int32_t ux = 28 + static_cast<int32_t>(m.offset % 96) * 8;
                    const int32_t uy = 86 + static_cast<int32_t>(m.offset / 96) * 16;
                    const int32_t uw = std::max<int32_t>(8, static_cast<int32_t>(m.length) * 8);
                    fb.fill_rect(ux, uy, uw, 2, 0xFFEF4444U);
                }
            }
            ++triados_frame_counter_;
            const bool caret_on = ((triados_frame_counter_ / 15) % 2) == 0;
            const std::string doc_str = models_.word_doc->buffer().str();
            word_caret_pos_ = std::min(word_caret_pos_, doc_str.size());
            fb.draw_text_with_caret(28, 72, doc_str, word_caret_pos_, caret_on, 0xFFE8EEF8U, 0xFF00E5FFU, 1);
        } else if (active_app_ == ActiveApp::Sheets && models_.sheet_store) {
            for (size_t r = 0; r < 12; ++r) {
                for (uint32_t c = 0; c < 6; ++c) {
                    if (const auto bg = cell_conditional_bg_color(c, r); bg.has_value()) {
                        fb.fill_rect(48 + static_cast<int32_t>(c) * 116, 128 + static_cast<int32_t>(r) * 28, 112, 24, *bg);
                    }
                }
            }
            if (live_chart_enabled_ && !live_chart_.points.empty()) {
                const int32_t cx = 780;
                const int32_t cy = 120;
                const int32_t cw = 460;
                const int32_t ch = 260;
                fb.fill_rect(cx, cy, cw, ch, 0xFF0F172AU);
                fb.stroke_rect(cx, cy, cw, ch, 0xFF38BDF8U);
                fb.draw_text(cx + 12, cy + 10, live_chart_.title + " (Gen " + std::to_string(live_chart_.sync_generation) + ")", 0xFF7DD3FCU, 1);

                const size_t n = live_chart_.points.size();
                const int32_t slot_w = std::max<int32_t>(24, (cw - 40) / static_cast<int32_t>(n));
                for (size_t i = 0; i < n; ++i) {
                    const double norm = (live_chart_.max_value > 0.0)
                        ? std::clamp(live_chart_.points[i].value / live_chart_.max_value, 0.0, 1.0)
                        : 0.0;
                    const int32_t bar_h = std::max<int32_t>(4, static_cast<int32_t>(norm * 170.0));
                    const int32_t bx = cx + 20 + static_cast<int32_t>(i) * slot_w;
                    const int32_t by = cy + ch - 28 - bar_h;
                    fb.fill_rect(bx, by, slot_w - 8, bar_h, 0xFF34D399U);
                }
            }
            for (size_t s = 0; s < std::min<size_t>(workbook_.sheet_count(), 6); ++s) {
                const int32_t sx = 540 + static_cast<int32_t>(s) * 96;
                const bool cur = (workbook_.active_index() == s);
                fb.fill_rect(sx, 58, 90, 22, cur ? 0xFF059669U : 0xFF1E293BU);
                fb.draw_text(sx + 10, 61, workbook_.sheets()[s].name, 0xFFFFFFFFU, 1);
            }
            fb.draw_text(28, 64, "Formula: " + std::string(formula_bar_buf_.data()), 0xFF6EE7B7U, 1);
            for (int r = 0; r < 10; ++r) {
                for (int c = 0; c < 6; ++c) {
                    const int32_t cx = 28 + c * 150;
                    const int32_t cy = 96 + r * 28;
                    const bool is_sel = (static_cast<uint32_t>(c) == selected_col_ && static_cast<size_t>(r) == selected_row_);
                    if (is_sel) fb.fill_rect(cx + 1, cy + 1, 146, 24, 0xFF1D4ED8U);
                    fb.stroke_rect(cx, cy, 148, 26, is_sel ? 0xFF60A5FAU : 0xFF2B4C3FU);
                    auto val = models_.sheet_store->get_cell(static_cast<uint32_t>(c), static_cast<size_t>(r));
                    if (std::holds_alternative<double>(val)) {
                        fb.draw_text(cx + 8, cy + 5, format_sheet_cell_display(workbook_.active_index(), static_cast<uint32_t>(c), static_cast<size_t>(r)), 0xFFFFFFFFU, 1);
                    } else if (std::holds_alternative<std::string>(val)) {
                        fb.draw_text(cx + 8, cy + 5, std::get<std::string>(val), 0xFFD1FAE5U, 1);
                    }
                }
            }
            if (has_active_chart_) {
                fb.render_sheet_chart(active_chart_spec_, compute_active_chart_points());
            }
        } else if (active_app_ == ActiveApp::Slides && models_.slide_deck && !models_.slide_deck->slides().empty()) {
            const size_t idx = std::min(active_slide_idx_, models_.slide_deck->slides().size() - 1);
            const auto view = slide_view();
            const auto styles = slide_styles();
            fb.render_slide(models_.slide_deck->slides()[idx], styles[idx], view.x + slide_animator_.compute_offset_x(1200), view.y, view.scale);
            fb.fill_rect(980, 60, 80, 28, 0xFF334155U);
            fb.draw_text(1002, 66, "Prev", 0xFFFFFFFFU, 1);
            fb.fill_rect(1070, 60, 80, 28, 0xFF334155U);
            fb.draw_text(1092, 66, "Next", 0xFFFFFFFFU, 1);
            if (presenter_view_open_ || slide_speaker_notes_visible_) {
                const int32_t py = static_cast<int32_t>(fb.height()) - 60;
                fb.fill_rect(0, py, static_cast<int32_t>(fb.width()), 60, 0xFF020617U);
                const std::string notes = active_slide_notes();
                fb.draw_text(16, py + 8, (presenter_view_open_ ? "PRESENTER " + formatted_presenter_clock() + "  " : std::string()) + "NOTES: " + (notes.empty() ? "(none)" : notes), 0xFF38BDF8U, 1);
            }
        } else if (active_app_ == ActiveApp::Mail && models_.mail_store) {
            const uint32_t pill_col = selected_mail_priority_argb();
            fb.fill_rect(648, 134, 88, 18, pill_col);
            fb.draw_text(656, 139,
                         pill_col == 0xFFEF4444U ? "HIGH" : (pill_col == 0xFF94A3B8U ? "LOW" : "NORMAL"),
                         0xFF020617U, 1);
            if (!mail_body_find_query_.empty()) {
                fb.draw_text(340, 548,
                             "FIND MATCHES: " + std::to_string(count_selected_mail_matches()),
                             0xFFF59E0BU, 1);
            }
            const auto mstats = selected_mail_stats();
            fb.draw_text(64, 548,
                         "MSG WORDS: " + std::to_string(mstats.word_count) +
                         "  READ: ~" + std::to_string(mstats.reading_time_minutes) + " MIN",
                         0xFF38BDF8U, 1);
            if (const auto snz = mail_snooze_reminder(selected_mail_store_index().value_or(SIZE_MAX)); snz.has_value()) {
                fb.draw_text(480, 128, "SNOOZED: " + snz->substr(0, 18), 0xFFF59E0BU, 1);
            }
            const char* folder_lbl = (active_mail_folder_ == MailFolder::Inbox) ? "INBOX"
                                   : (active_mail_folder_ == MailFolder::Starred) ? "STARRED"
                                   : (active_mail_folder_ == MailFolder::Drafts) ? "DRAFTS" : (active_mail_folder_ == MailFolder::Archive) ? "ARCHIVE" : "SENT";
            fb.draw_text(40, 72, std::string("FOLDER: ") + folder_lbl + " (" + std::to_string(filtered_mail_messages().size()) + " | " + std::to_string(unread_mail_count(active_mail_folder_)) + " UNREAD)", 0xFFFBBF24U, 1);
            fb.draw_text(28, 60, "Search: " + std::string(mail_search_buf_.data()), 0xFF93C5FDU, 1);
            const auto msgs = filtered_mail_messages();
            for (size_t i = 0; i < std::min<size_t>(msgs.size(), 12); ++i) {
                const int32_t ry = 88 + static_cast<int32_t>(i) * 28;
                if (i == selected_mail_idx_) fb.fill_rect(24, ry - 2, 560, 24, 0xFF3B2F1EU);
                fb.draw_text(28, ry, msgs[i]->from + " - " + msgs[i]->subject, 0xFFFDE68AU, 1);
            }
            if (!msgs.empty()) {
                const size_t idx = std::min(selected_mail_idx_, msgs.size() - 1);
                const int32_t pane_w = std::max<int32_t>(220, static_cast<int32_t>(fb.width()) - 630);
                const int32_t pane_h = std::max<int32_t>(180, static_cast<int32_t>(fb.height()) - 120);
                fb.stroke_rect(600, 84, pane_w, pane_h, 0xFF78350FU);
                const auto lines = bos::mail::MailPreviewRenderer::render_body(msgs[idx]->body_html.empty() ? msgs[idx]->body_plain : msgs[idx]->body_html);
                for (size_t l = 0; l < std::min<size_t>(lines.size(), 24); ++l) {
                    const uint32_t col = (lines[l].kind == bos::mail::PreviewLineKind::Heading)
                        ? 0xFF38BDF8U : 0xFFFEF3C7U;
                    fb.draw_text(616, 98 + static_cast<int32_t>(l) * 22, lines[l].text, col, 1);
                }
            }
        }
        if (global_search_open_) {
            fb.fill_rect(220, 120, 840, 320, 0xFF0F172AU);
            fb.stroke_rect(220, 120, 840, 320, 0xFF38BDF8U);
            fb.draw_text(240, 134, std::string("GLOBAL SEARCH: ") + global_search_buf_.data(), 0xFF7DD3FCU, 1);
            for (size_t i = 0; i < std::min<size_t>(6, global_search_hits_.size()); ++i) {
                const auto& h = global_search_hits_[i];
                const int32_t hy = 166 + static_cast<int32_t>(i) * 38;
                fb.fill_rect(236, hy, 808, 30, 0xFF1E293BU);
                fb.draw_text(246, hy + 7, "[" + h.app_badge + "] " + h.location + " -> " + h.snippet, 0xFFF8FAFCU, 1);
            }
        }
                if (split_pane_enabled_) {
            const int32_t mid_x = static_cast<int32_t>(fb.width()) / 2;
            const int32_t pane_h = static_cast<int32_t>(fb.height()) - 96;
            fb.fill_rect(mid_x, 56, 640 - 24, pane_h, 0xFF111827U);
            fb.fill_rect(mid_x - 2, 56, 4, pane_h, 0xFF38BDF8U);
            const int32_t focus_x = right_pane_focused_ ? (mid_x + 2) : 24;
            const int32_t focus_w = right_pane_focused_ ? (640 - 26) : (mid_x - 26);
            fb.stroke_rect(focus_x, 56, focus_w, pane_h, 0xFF34D399U);
            const char* sec_lbl = (secondary_app_ == ActiveApp::Word) ? "BriansWord"
                                : (secondary_app_ == ActiveApp::Sheets) ? "BriansSheets"
                                : (secondary_app_ == ActiveApp::Slides) ? "BriansSlides" : "BriansMail";
            fb.draw_text(mid_x + 14, 68, std::string("SPLIT PANE: ") + sec_lbl, 0xFF7DD3FCU, 1);
        }
        if (command_palette_open_) {
            fb.fill_rect(260, 100, 760, 340, 0xFF1E1B4BU);
            fb.stroke_rect(260, 100, 760, 340, 0xFFA855F7U);
            fb.draw_text(280, 114, std::string("COMMAND PALETTE (Cmd+K): ") + command_palette_buf_.data(), 0xFFF3E8FFU, 1);
            for (size_t i = 0; i < std::min<size_t>(7, filtered_palette_cmds_.size()); ++i) {
                const auto& cmd = filtered_palette_cmds_[i];
                const int32_t cy = 148 + static_cast<int32_t>(i) * 36;
                fb.fill_rect(276, cy, 728, 28, 0xFF312E81U);
                fb.draw_text(286, cy + 6, "[" + cmd.category + "] " + cmd.title, 0xFFFFFFFFU, 1);
            }
        }
        return fb;
    }

    int run_triados_compositor_loop() {
        if (!triados_backend_.create_window("BriansOfficeSuite [TriadOS Native]", 1280, 800)) {
            return 1;
        }
        bool running = true;
        TriadWindowEvent ev{};
        while (running) {
            while (triados_backend_.poll_event(ev)) {
                if (ev.kind == TriadEventKind::Quit) running = false;
                else handle_triados_event(ev);
            }
            render_triados_frame();
            triados_backend_.present_frame();
#if !defined(BOS_TRIADOS_SYS_HEADERS)
            running = false; // Single-frame offscreen render when TriadOS compositor daemon is absent
#endif
        }
        triados_backend_.destroy_window();
        return 0;
    }

    [[nodiscard]] size_t word_caret_position() const noexcept { return word_caret_pos_; }

private:
    [[nodiscard]] std::string inspect_workbook_cell_text(size_t sheet_idx, uint32_t col, size_t row) const {
        if (sheet_idx >= workbook_.sheet_count()) return {};
        const std::string key = make_sheet_cell_key(sheet_idx, col, row);
        auto fit = workbook_formulas_.find(key);
        if (fit != workbook_formulas_.end()) return fit->second;
        const auto val = workbook_.sheets()[sheet_idx].store.get_cell(col, row);
        if (std::holds_alternative<std::string>(val)) return std::get<std::string>(val);
        if (std::holds_alternative<double>(val)) return bos::sheets::CsvCodec::number_text(std::get<double>(val));
        return {};
    }

    [[nodiscard]] static std::string inspect_value_text(const bos::sheets::CellValue& v) {
        if (std::holds_alternative<std::string>(v)) return std::get<std::string>(v);
        return std::holds_alternative<double>(v) ? bos::sheets::CsvCodec::number_text(std::get<double>(v)) : std::string();
    }

    struct CellChange {
        bos::sheets::FormulaKey key;
        CellContent before;
        CellContent after;
    };
    using SheetUndo = std::vector<CellChange>;

    // Changes one cell without recalculating
    void put_cell(const bos::sheets::FormulaKey& k, const CellContent& content) {
        if (k.sheet >= workbook_.sheet_count()) return;
        const std::string key = k.str();
        calculator_.forget(workbook_, k);
        if (content.formula.empty()) {
            workbook_formulas_.erase(key);
            workbook_.sheet_at(k.sheet).store.set_value(k.col, k.row, content.value);
        } else {
            workbook_formulas_[key] = content.formula;
        }
        if (content.format) cell_number_formats_[key] = *content.format;
        else cell_number_formats_.erase(key);
    }

    bool replay_sheet_edit(std::vector<SheetUndo>& from, std::vector<SheetUndo>& to, bool backwards) {
        if (from.empty()) return false;
        SheetUndo step = std::move(from.back());
        from.pop_back();
        if (backwards) for (auto it = step.rbegin(); it != step.rend(); ++it) put_cell(it->key, it->before);
        else for (const auto& c : step) put_cell(c.key, c.after);
        if (!step.empty()) {
            (void)select_sheet_tab(step.front().key.sheet);
            select_sheet_cell(step.front().key.col, step.front().key.row);
        }
        to.push_back(std::move(step));
        recalculate_workbook();
        return true;
    }

    [[nodiscard]] std::tuple<uint32_t, size_t, uint32_t, size_t> selection_bounds() const noexcept {
        return {std::min(selection_anchor_col_, selected_col_), std::min(selection_anchor_row_, selected_row_),
                std::max(selection_anchor_col_, selected_col_), std::max(selection_anchor_row_, selected_row_)};
    }

    [[nodiscard]] static std::string tsv_field(const std::string& s) {
        if (s.find_first_of("\t\n\"") == std::string::npos) return s;
        std::string out = "\"";
        for (char c : s) { if (c == '"') out.push_back('"'); out.push_back(c); }
        return out + "\"";
    }

    [[nodiscard]] static std::string to_upper_copy(std::string_view sv) {
        std::string out(sv);
        for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        return out;
    }

    template <typename DocT>
    static void stamp_metadata(DocT& doc, const std::filesystem::path& path) {
        const auto now = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count());
        auto& m = doc.metadata();
        m.title = path.stem().string();
        if (m.created_unix_ms == 0) m.created_unix_ms = now;
        m.modified_unix_ms = now;
    }

    [[nodiscard]] static std::string make_sheet_cell_key(size_t sheet_idx, uint32_t col, size_t row) {
        return std::to_string(sheet_idx) + ":" + std::to_string(col) + ":" + std::to_string(row);
    }

    void recalculate_workbook() {
        calculator_.recalculate(workbook_, workbook_formulas_, models_.sql_driver);
        models_.sheet_store = &workbook_.active_sheet().store;
        sync_live_charts();
        sync_formula_bar_from_selection();
    }

    [[nodiscard]] static size_t previous_char(std::string_view text, size_t pos) noexcept {
        pos = std::min(pos, text.size());
        while (pos > 0 && (static_cast<unsigned char>(text[--pos]) & 0xC0U) == 0x80U) {}
        return pos;
    }

    [[nodiscard]] static size_t move_caret_vertical(std::string_view text, size_t pos, int dir) noexcept {
        pos = std::min(pos, text.size());
        size_t line_start = text.rfind('\n', pos == 0 ? 0 : pos - 1);
        line_start = (line_start == std::string_view::npos || pos == 0) ? 0 : (line_start + 1);
        const size_t col = pos - line_start;

        if (dir < 0) {
            if (line_start == 0) return 0;
            const size_t prev_end = line_start - 1;
            size_t prev_start = text.rfind('\n', prev_end == 0 ? 0 : prev_end - 1);
            prev_start = (prev_start == std::string_view::npos || prev_end == 0) ? 0 : (prev_start + 1);
            return std::min(prev_start + col, prev_end);
        } else {
            const size_t next_nl = text.find('\n', pos);
            if (next_nl == std::string_view::npos) return text.size();
            const size_t next_start = next_nl + 1;
            const size_t next_end = text.find('\n', next_start);
            const size_t line_len = (next_end == std::string_view::npos ? text.size() : next_end) - next_start;
            return next_start + std::min(col, line_len);
        }
    }
    template <size_t N>
    static void copy_to_buf(std::array<char, N>& dst, std::string_view src) noexcept {
        dst.fill('\0');
        size_t n = std::min(src.size(), N - 1);
        while (n > 0 && n < src.size() && (static_cast<unsigned char>(src[n]) & 0xC0U) == 0x80U) --n; // Never cut a character in half
        std::copy_n(src.data(), n, dst.data());
    }

    void sync_word_buffer_from_model() {
        word_editor_text_.clear();
        if (!models_.word_doc) return;
        word_editor_text_ = models_.word_doc->buffer().str();
    }

    void sync_slide_buffers_from_model() {
        slide_title_buf_.fill('\0');
        mermaid_editor_buf_.fill('\0');
        if (!models_.slide_deck || models_.slide_deck->slides().empty()) return;
        active_slide_idx_ = std::min(active_slide_idx_, models_.slide_deck->slides().size() - 1);
        const auto& slide = models_.slide_deck->slides()[active_slide_idx_];

        copy_to_buf(slide_title_buf_, slide.title);
        for (const auto& el : slide.elements) {
            if (el.kind == bos::slides::ElementKind::MermaidDiagram) {
                copy_to_buf(mermaid_editor_buf_, el.content);
                break;
            }
        }
    }

    void sync_formula_bar_from_selection() {
        formula_bar_buf_.fill('\0');
        copy_to_buf(formula_bar_buf_, cell_edit_text(workbook_.active_index(), selected_col_, selected_row_));
    }

    ActiveApp active_app_{ActiveApp::Word};
    TriadOSWindowBackend triados_backend_;
    std::vector<DockPanel> panels_;
    WorkspaceModels models_{};
    std::array<char, 32768> formula_bar_buf_{};
    std::string word_editor_text_;
    std::array<char, 256> slide_title_buf_{};
    std::array<char, 16384> mermaid_editor_buf_{};
    std::array<char, 256> mail_from_buf_{};
    std::array<char, 2048> mail_to_buf_{};
    std::array<char, 1024> mail_subj_buf_{};
    std::array<char, 262144> mail_body_buf_{};
    uint32_t sheet_filter_col_{0};
    std::array<char, 128> sheet_filter_buf_{};
    std::vector<bos::sheets::AutoFilterRule> active_sheet_filters_;
    bool find_replace_open_{false};
    bool find_replace_focus_replace_{false};
    std::array<char, 256> find_term_buf_{};
    std::array<char, 256> replace_term_buf_{};
    std::array<char, 128> find_status_buf_{};
    std::array<char, 256> mail_search_buf_{};
    std::unordered_map<std::string, std::string> workbook_formulas_;
    std::array<char, 512> mail_status_buf_{};
    bool compose_mode_{false};
    bos::sheets::WorkbookCalculator calculator_;
    std::vector<SheetUndo> sheet_undo_;
    std::vector<SheetUndo> sheet_redo_;
    struct SheetClipboard {
        std::string text;
        uint32_t col{0};
        size_t row{0};
        std::vector<std::vector<CellContent>> rows;
    } sheet_clipboard_;
    struct SlideState {
        std::vector<bos::slides::Slide> slides;
        bos::core::PropertyMap properties;
        size_t active{0};
    };
    std::vector<SlideState> slide_undo_;
    std::vector<SlideState> slide_redo_;
    bool slide_accent_custom_{false};
    std::array<std::string, 4> document_paths_;
    uint32_t selected_col_{0};
    size_t selected_row_{0};

    bool swap_slide_state(std::vector<SlideState>& from, std::vector<SlideState>& to) {
        if (from.empty() || !models_.slide_deck) return false;
        store_slide_properties();
        to.push_back({models_.slide_deck->slides(), models_.slide_deck->properties(), active_slide_idx_});
        SlideState st = std::move(from.back());
        from.pop_back();
        models_.slide_deck->slides() = std::move(st.slides);
        models_.slide_deck->properties() = std::move(st.properties);
        active_slide_idx_ = st.active;
        load_slide_properties();
        return true;
    }
    size_t selected_mail_idx_{0};
    size_t active_slide_idx_{0};
    size_t word_caret_pos_{0};
    uint64_t triados_frame_counter_{0};
    std::string last_bos_path_;
    std::optional<size_t> selected_slide_element_;
    bool dragging_slide_element_{false};
    float drag_offset_x_{0.0f};
    float drag_offset_y_{0.0f};
    bos::sheets::WorkbookStore workbook_{};
    bos::sheets::SheetChartSpec active_chart_spec_{};
    bool has_active_chart_{false};
    std::filesystem::path bdb_scan_dir_{"."};
    std::vector<bos::sheets::BDBFileEntry> bdb_files_;
    size_t selected_bdb_idx_{0};
    size_t selected_bdb_table_idx_{0};
    bos::sheets::QueryBuilderSpec query_spec_{};

private:
    [[nodiscard]] static std::string format_cell_coord(uint32_t col, size_t row) {
        std::string col_str;
        uint32_t c = col + 1;
        while (c > 0) {
            const uint32_t rem = (c - 1) % 26;
            col_str.insert(col_str.begin(), static_cast<char>('A' + rem));
            c = (c - 1) / 26;
        }
        return col_str + std::to_string(row + 1);
    }

    uint32_t selection_anchor_col_{0};
    size_t selection_anchor_row_{0};
    bool dragging_sheet_range_{false};
    std::vector<bos::sheets::ConditionalFormatRule> cond_format_rules_;

private:
    size_t frozen_rows_{0};
    uint32_t frozen_cols_{0};
    size_t sheet_scroll_row_{0};
    uint32_t sheet_scroll_col_{0};

private:
    std::unordered_map<std::string, bos::sheets::CellNumberFormat> cell_number_formats_;

private:
    bool spellcheck_enabled_{true};
    std::filesystem::path custom_dict_path_;
    bos::core::SpellChecker spell_checker_;
    mutable std::string spelling_text_;
    mutable std::vector<bos::core::MisspelledSpan> spelling_spans_;
    mutable bool spelling_valid_{false};

private:
    bool presenter_view_open_{false};
    bool presenter_timer_running_{false};
    uint64_t presenter_elapsed_ms_{0};
    std::chrono::steady_clock::time_point presenter_timer_start_{};
    std::unordered_map<size_t, std::string> slide_speaker_notes_;
    std::array<char, 16384> slide_notes_buf_{};

private:
    bos::mail::MailAttachmentVault mail_attachments_;

private:
    bos::slides::SlideTransitionAnimator slide_animator_;
    std::unordered_map<size_t, bos::slides::SlideTransitionSpec> slide_transitions_;
    bool rehearsal_mode_active_{false};
    uint32_t rehearsal_interval_ms_{3000};
    uint32_t rehearsal_accum_ms_{0};
    std::unordered_map<size_t, uint32_t> rehearsal_recorded_ms_;

private:
    [[nodiscard]] static std::string to_lower_copy(std::string_view sv) {
        std::string out(sv);
        std::transform(out.begin(), out.end(), out.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        return out;
    }

    bool global_search_open_{false};
    std::array<char, 256> global_search_buf_{};
    std::vector<GlobalSearchHit> global_search_hits_;

private:
    bos::core::CrashRecoveryDaemon recovery_daemon_;
    bool pending_crash_recovery_{false};

private:
    bos::slides::SlideThemeKind active_slide_theme_{bos::slides::SlideThemeKind::DarkNebula};

private:
    bool split_pane_enabled_{false};
    ActiveApp secondary_app_{ActiveApp::Sheets};
    bool command_palette_open_{false};
    std::array<char, 128> command_palette_buf_{};
    std::vector<PaletteCommand> filtered_palette_cmds_;

private:
    bool right_pane_focused_{false};

private:
    bool live_chart_enabled_{false};
    bos::sheets::LiveChartSeries live_chart_;

private:
    std::unordered_map<size_t, bos::sheets::LiveChartSeries> exported_slide_charts_;

private:
    MailFolder active_mail_folder_{MailFolder::Inbox};
    std::unordered_set<size_t> starred_mail_indices_;

private:
    std::unordered_set<size_t> explicitly_read_mail_indices_;
    std::unordered_set<size_t> explicitly_unread_mail_indices_;

private:
    std::vector<MailContact> mail_contacts_;
    MailAccount mail_account_;
    std::vector<bos::mail::MailAttachment> compose_attachments_;
    std::string compose_in_reply_to_;
    std::filesystem::path export_dir_;
    std::filesystem::path last_export_path_;

private:
    bos::sheets::CellValidationStore cell_validation_;

private:
    bos::sheets::ConditionalFormatStore cond_formats_;

private:
    std::vector<MailDraft> mail_drafts_;
    uint64_t active_draft_id_{0};
    uint64_t next_draft_id_{1};

private:
    bos::word::PageLayoutConfig word_layout_{};

private:
    bool word_print_preview_{false};
    size_t word_current_page_{0};

private:
    std::unordered_map<size_t, SlideLayoutKind> slide_layouts_;

private:
    std::unordered_map<size_t, MailPriority> mail_priorities_;
    MailPriorityFilter active_mail_priority_filter_{MailPriorityFilter::All};

private:
    std::unordered_map<size_t, SlideBackgroundStyle> slide_backgrounds_;

private:
    SlideMasterTypography slide_master_typo_{};

private:
    std::string mail_signature_;

private:
    std::string slide_footer_text_;
    bool show_slide_numbers_{true};

private:
    std::array<char, 2048> mail_cc_buf_{};
    std::array<char, 2048> mail_bcc_buf_{};

private:
    bool slide_overview_mode_{false};

private:
    std::unordered_set<size_t> archived_mail_indices_;

private:
    std::string slide_watermark_;
    std::array<char, 128> slide_watermark_buf_{};

private:
    std::unordered_map<size_t, std::string> snoozed_mail_reminders_;

private:
    SlideAspectRatio slide_aspect_ratio_{SlideAspectRatio::Widescreen16x9};

private:
    std::string custom_mail_quick_reply_;

private:
    uint32_t slide_transition_duration_ms_{350U};

private:
    bool mail_thread_grouping_{false};

private:
    bool slide_speaker_notes_visible_{false};

private:
    bool slide_grid_guides_visible_{false};
    int32_t slide_grid_spacing_px_{40};

private:
    SlideTitleAlignment slide_title_alignment_{SlideTitleAlignment::Left};

private:
    std::vector<MailAutoPriorityRule> mail_auto_priority_rules_;

private:
    bool slide_progress_bar_visible_{true};

private:
    std::string mail_sender_domain_filter_;
    std::string mail_body_find_query_;
    std::array<char, 128> mail_body_find_buf_{};
    bool mail_cc_bcc_visible_{false};

private:
    bool slide_frame_visible_{true};

private:
    bool slide_date_visible_{false};
    std::optional<uint32_t> slide_subtitle_color_override_;
    SlideBulletStyle slide_bullet_style_{SlideBulletStyle::Disc};
    std::string slide_date_text_{today_text()};
    std::array<char, 64> slide_date_buf_{};
};

} // namespace bos::ui
