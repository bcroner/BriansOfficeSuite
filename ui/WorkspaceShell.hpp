#include "AstroExporter.hpp"
#include "EleventyExporter.hpp"
#include "HugoExporter.hpp"
#include "JekyllExporter.hpp"
#include "MdxExporter.hpp"
#include "RevealHtmlExporter.hpp"
#include "IpynbExporter.hpp"
#include "GemtextExporter.hpp"
#include "ReaderHtmlExporter.hpp"
#include "TypstExporter.hpp"
#include "ManPageExporter.hpp"
#include "PodExporter.hpp"
#include "CreoleExporter.hpp"
#include "BbCodeExporter.hpp"
#include "TextileExporter.hpp"
#include "OrgModeExporter.hpp"
#include "MediaWikiExporter.hpp"
#include "RstExporter.hpp"
#include "AsciiDocExporter.hpp"
#include "XhtmlBookExporter.hpp"
#include "LookupBranchFunctions.hpp"
#include "LatexExporter.hpp"
#include "FinancialFormulaFunctions.hpp"
#include "StatFormulaFunctions.hpp"
#include "WordPageLayout.hpp"
#include "RtfExporter.hpp"
#include "SlideHtmlExporter.hpp"
#include "ConditionalFormatting.hpp"
#include "DateFormulaFunctions.hpp"
#include "CellValidation.hpp"
#include "MathFormulaFunctions.hpp"
#include "HtmlExporter.hpp"
#include "LogicalFormulaFunctions.hpp"
#include "TextFormulaFunctions.hpp"
#include "MarkdownTocGenerator.hpp"
#include "ConditionalAggFunctions.hpp"
#include "LiveChartSync.hpp"
#include "LookupFunctions.hpp"
#include "PivotTable.hpp"
#include "SlideMasterTheme.hpp"
#include "CrashRecoveryDaemon.hpp"
#include "SlideTransitions.hpp"
#include "MailAttachmentVault.hpp"
#include <chrono>
#include "SpellChecker.hpp"
#include "CellNumberFormat.hpp"
#include "MarkdownTable.hpp"
#include "ConditionalFormat.hpp"
#include "SheetSortFilter.hpp"
#include "CsvCodec.hpp"
#include "FindReplaceEngine.hpp"
#include "WorkbookDocument.hpp"
#include "CrossSheetEvaluator.hpp"
#include "SystemClipboard.hpp"
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>
#include "EditCommands.hpp"
#include "PDFExporter.hpp"
#include "WordEngine.hpp"
#include "ColumnStore.hpp"
#include "DependencyGraph.hpp"
#include "BriansDBDriver.hpp"
#include "BDBCatalog.hpp"
#include "SlideDeck.hpp"
#include "MermaidLayout.hpp"
#include "MailEngine.hpp"
#include "MailNetClient.hpp"
#include "MailPreviewRenderer.hpp"
#include "TriadOSBackend.hpp"
#include "SheetChart.hpp"
#include "NativeFileDialog.hpp"
#include "IGDCCodecBridge.hpp"

#if __has_include(<SDL2/SDL.h>)
  #include <SDL2/SDL.h>
  #define BOS_HAS_SDL2 1
#elif __has_include(<SDL.h>)
  #include <SDL.h>
  #define BOS_HAS_SDL2 1
#endif

#if __has_include(<imgui.h>)
  #include <imgui.h>
  #define BOS_HAS_IMGUI 1
#endif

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
    bos::sheets::ColumnStore* sheet_store{nullptr};
    bos::sheets::DependencyGraph* dep_graph{nullptr};
    bos::sheets::BriansDBDriver* sql_driver{nullptr};
    bos::slides::SlideDeckDocument* slide_deck{nullptr};
    bos::mail::MailStoreDocument* mail_store{nullptr};
};

class WorkspaceShell {
public:
    explicit WorkspaceShell(std::filesystem::path custom_dict_path = bos::core::SpellChecker::default_custom_dict_path())
        : custom_dict_path_(std::move(custom_dict_path)) {
        formula_bar_buf_.fill('\0');
        word_editor_buf_.fill('\0');
        slide_title_buf_.fill('\0');
        mermaid_editor_buf_.fill('\0');
        mail_from_buf_.fill('\0');
        mail_to_buf_.fill('\0');
        mail_subj_buf_.fill('\0');
        mail_body_buf_.fill('\0');
        mail_search_buf_.fill('\0');
        (void)spell_checker_.load_custom_dictionary(custom_dict_path_);
        sync_formula_bar_from_selection();
    }

    void set_custom_dictionary_path(std::filesystem::path filepath) {
        custom_dict_path_ = std::move(filepath);
        (void)spell_checker_.load_custom_dictionary(custom_dict_path_);
    }

    [[nodiscard]] const std::filesystem::path& custom_dictionary_path() const noexcept {
        return custom_dict_path_;
    }

    void bind_models(WorkspaceModels models) noexcept {
        models_ = models;
        if (!models_.sheet_store) {
            models_.sheet_store = &workbook_.active_sheet().store;
        }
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

    bool send_composed_mail(bool attempt_network_smtp = false) {
        if (!models_.mail_store) return false;
        bos::mail::MailMessage msg;
        msg.message_id = "<bos-" + std::to_string(models_.mail_store->message_count() + 1) + "@brians.dev>";
        msg.from = mail_from_buf_.data();
        msg.to = mail_to_buf_.data();
        msg.subject = mail_subj_buf_.data();
        msg.body_plain = mail_body_buf_.data();

        if (msg.to.empty() || msg.subject.empty()) {
            std::snprintf(mail_status_buf_.data(), mail_status_buf_.size(), "Error: Recipient and Subject required");
            return false;
        }

        if (attempt_network_smtp) {
            bos::mail::ServerEndpoint ep{
                smtp_host_buf_.data(), smtp_port_, msg.from, "", bos::mail::SecurityMode::ImplicitTLS
            };
            bos::mail::SMTPClient client;
            const bool net_ok = client.send_message(ep, msg);
            std::snprintf(mail_status_buf_.data(), mail_status_buf_.size(),
                          net_ok ? "Sent via TLS SMTP & archived locally" : "Archived locally (SMTP offline)");
        } else {
            std::snprintf(mail_status_buf_.data(), mail_status_buf_.size(), "Message saved to Sent (.bos)");
        }

        std::string extra_hdrs;
        if (mail_cc_buf_[0] != '\0') extra_hdrs += "Cc: " + std::string(mail_cc_buf_.data()) + "\n";
        if (mail_bcc_buf_[0] != '\0') extra_hdrs += "Bcc: " + std::string(mail_bcc_buf_.data()) + "\n";
        if (!extra_hdrs.empty()) msg.body_plain = extra_hdrs + "\n" + msg.body_plain;
        mail_cc_buf_[0] = '\0';
        mail_bcc_buf_[0] = '\0';
        models_.mail_store->add_message(std::move(msg));
        mail_subj_buf_.fill('\0');
        mail_body_buf_.fill('\0');
        return true;
    }

    bool sync_remote_inbox(std::string_view username, std::string_view password) {
        if (!models_.mail_store) return false;
        bos::mail::ServerEndpoint ep{
            imap_host_buf_.data(), imap_port_, std::string(username), std::string(password),
            bos::mail::SecurityMode::ImplicitTLS
        };
        bos::mail::IMAPClient client;
        const bool ok = client.sync_inbox(ep, *models_.mail_store, 25);
        std::snprintf(mail_status_buf_.data(), mail_status_buf_.size(),
                      ok ? "IMAP TLS Sync Complete" : "IMAP Sync Unreachable (Offline Mode)");
        return ok;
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
        bool ok = false;
        if (models_.word_doc) {
            ok |= recovery_daemon_.write_slot_with("word", [&](const auto& p) { return write_doc_bos(p, *models_.word_doc); });
        }
        ok |= recovery_daemon_.write_slot_with("sheets", [&](const auto& p) {
            return export_active_sheet_csv(p.string());
        });
        if (models_.slide_deck) {
            ok |= recovery_daemon_.write_slot_with("slides", [&](const auto& p) { return write_doc_bos(p, *models_.slide_deck); });
        }
        if (models_.mail_store) {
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

    bool recover_from_crash_snapshot() {
        bool restored = false;
        if (models_.word_doc) {
            if (recovery_daemon_.restore_slot_with("word", [&](const auto& p) { return read_doc_bos(p, *models_.word_doc); })) {
                sync_word_buffer_from_model();
                restored = true;
            }
        }
        if (recovery_daemon_.restore_slot_with("sheets", [&](const auto& p) {
            return import_active_sheet_csv(p.string());
        })) {
            models_.sheet_store = &workbook_.active_sheet().store;
            recalculate_cross_sheet_cascade();
            sync_formula_bar_from_selection();
            restored = true;
        }
        if (models_.slide_deck) {
            restored |= recovery_daemon_.restore_slot_with("slides", [&](const auto& p) { return read_doc_bos(p, *models_.slide_deck); });
        }
        if (models_.mail_store) {
            restored |= recovery_daemon_.restore_slot_with("mail", [&](const auto& p) { return read_doc_bos(p, *models_.mail_store); });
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

        // Apply replacements from back to front so earlier indices stay valid on Undo/Redo stack
        for (auto it = positions.rbegin(); it != positions.rend(); ++it) {
            const size_t idx = *it;
            models_.word_doc->history().push_and_execute(
                std::make_unique<bos::core::DeleteTextCommand>(*models_.word_doc, idx, find_str.size())
            );
            if (!replace_str.empty()) {
                models_.word_doc->history().push_and_execute(
                    std::make_unique<bos::core::InsertTextCommand>(*models_.word_doc, idx, std::string(replace_str))
                );
            }
        }
        word_caret_pos_ = std::min(word_caret_pos_, models_.word_doc->buffer().str().size());
        sync_word_buffer_from_model();
        return positions.size();
    }

    // --- BriansWord Document Print Preview & Page Break (---) Pagination ---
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

    // --- BriansMail Starred / Flagged Messages & Folder Filter (Inbox, Starred, Sent) ---
    enum class MailFolder : uint8_t {
        Inbox   = 0,
        Starred = 1,
        Sent    = 2,
        Drafts  = 3,
        Archive = 4
    };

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
        const auto it = mail_cc_bcc_map_.find(store_msg_index);
        if (it == mail_cc_bcc_map_.end()) return std::nullopt;
        return it->second;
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

        std::string eml;
        eml.reserve(m->body_plain.size() + 320);
        eml += "Date: Sun, 27 Dec 2026 16:36:00 -0800\r\n";
        eml += "From: " + m->from + "\r\n";
        eml += "To: " + m->to + "\r\n";
        eml += "Subject: " + m->subject + "\r\n";
        eml += "Message-ID: <bos-msg-" + std::to_string(idx + 1) + "@triados.org>\r\n";
        eml += "MIME-Version: 1.0\r\n";
        eml += "Content-Type: text/plain; charset=UTF-8\r\n";
        eml += "Content-Transfer-Encoding: 8bit\r\n";
        eml += "\r\n";
        eml += m->body_plain;
        if (!eml.ends_with("\n")) eml += "\r\n";
        return eml;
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
        const auto all_msgs = models_.mail_store->search("");
        size_t cnt = 0;
        for (size_t i = 0; i < all_msgs.size(); ++i) {
            const auto* m = all_msgs[i];
            if (!m) continue;
            const bool is_arch = (archived_mail_indices_.count(i) > 0);
            if (folder == MailFolder::Archive) {
                if (is_arch) ++cnt;
                continue;
            }
            if (is_arch) continue;
            const bool is_sent = (m->from == "brian@triados.org");
            if (folder == MailFolder::Inbox && !is_sent) ++cnt;
            else if (folder == MailFolder::Starred && starred_mail_indices_.count(i) > 0) ++cnt;
            else if (folder == MailFolder::Sent && is_sent) ++cnt;
        }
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
                    return i;
                }
            }
        }

        const uint64_t new_id = next_draft_id_++;
        active_draft_id_ = new_id;
        mail_drafts_.push_back(MailDraft{new_id, to_str, subj_str, body_str});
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
        const std::string quoted = "\n\n> On thread, " + m->from + " wrote:\n> " + m->body_plain;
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
                for (const auto& addr : {m->from, m->to}) {
                    if (addr.empty()) continue;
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
        const auto all_msgs = models_.mail_store->search("");
        if (store_msg_index >= all_msgs.size() || all_msgs[store_msg_index] == nullptr) return false;

        const std::string self_addr = to_lower_copy(mail_from_buf_.data());
        const std::string from_low = to_lower_copy(all_msgs[store_msg_index]->from);
        const bool is_sent = (!self_addr.empty() && from_low == self_addr) ||
                             (self_addr.empty() && from_low.find("brian@") != std::string::npos);
        return !is_sent;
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
        const auto all_msgs = models_.mail_store->search("");
        const std::string self_addr = to_lower_copy(mail_from_buf_.data());
        size_t count = 0;

        for (size_t i = 0; i < all_msgs.size(); ++i) {
            const auto* m = all_msgs[i];
            if (m == nullptr) continue;
            const bool is_sent = (!self_addr.empty() && to_lower_copy(m->from) == self_addr) ||
                                 (self_addr.empty() && to_lower_copy(m->from).find("brian@") != std::string::npos);

            const bool is_arch = (archived_mail_indices_.count(i) > 0);
            if (active_mail_folder_ == MailFolder::Archive) {
                if (!is_arch) continue;
            } else if (is_arch) {
                continue;
            }
            if (folder == MailFolder::Starred && !is_mail_starred(i)) continue;
            if (folder == MailFolder::Sent && !is_sent) continue;
            if (folder == MailFolder::Inbox && is_sent && to_lower_copy(m->to) != to_lower_copy(m->from)) continue;

            if (is_mail_unread(i)) ++count;
        }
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

        const auto all_msgs = models_.mail_store->search(mail_search_buf_.data());
        const std::string self_addr = to_lower_copy(mail_from_buf_.data());

        std::unordered_set<std::string> seen_thread_keys;
        for (size_t i = 0; i < all_msgs.size(); ++i) {
            const auto* m = all_msgs[i];
            if (m == nullptr) continue;

            const bool is_sent = (!self_addr.empty() && to_lower_copy(m->from) == self_addr) ||
                                 (self_addr.empty() && to_lower_copy(m->from).find("brian@") != std::string::npos);

            if (active_mail_folder_ == MailFolder::Starred) {
                if (!is_mail_starred(i)) continue;
            } else if (active_mail_folder_ == MailFolder::Sent) {
                if (!is_sent) continue;
            } else {
                if (is_sent && to_lower_copy(m->to) != to_lower_copy(m->from)) continue;
            }
            const MailPriority p = mail_priority(i);
            if (active_mail_priority_filter_ == MailPriorityFilter::HighOnly && p != MailPriority::High) continue;
            if (active_mail_priority_filter_ == MailPriorityFilter::NormalOnly && p != MailPriority::Normal) continue;
            if (active_mail_priority_filter_ == MailPriorityFilter::LowOnly && p != MailPriority::Low) continue;
            if (mail_thread_grouping_) {
                const std::string tkey = normalize_mail_thread_subject(m->subject);
                if (!seen_thread_keys.insert(tkey).second) continue;
            }
            out.push_back(m);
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
            for (size_t r = 0; r < 128 && hits.size() < max_hits; ++r) {
                for (uint32_t c = 0; c < 32 && hits.size() < max_hits; ++c) {
                    std::string cell_txt = inspect_workbook_cell_text(s_idx, c, r);
                    if (cell_txt.empty()) {
                        const auto v = tab.store.get_cell(c, r);
                        if (std::holds_alternative<double>(v)) {
                            cell_txt = format_sheet_cell_display(s_idx, c, r);
                        }
                    }
                    if (!cell_txt.empty() && to_lower_copy(cell_txt).find(q_low) != std::string::npos) {
                        hits.push_back({
                            ActiveApp::Sheets,
                            "SHEETS",
                            tab.name + "!" + format_cell_coord(c, r),
                            cell_txt,
                            s_idx, c, r
                        });
                    }
                }
            }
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
            for (size_t i = 0; i < msgs.size() && hits.size() < max_hits; ++i) {
                hits.push_back({
                    ActiveApp::Mail,
                    "MAIL",
                    msgs[i]->subject,
                    msgs[i]->from + " - " + msgs[i]->body_plain.substr(0, 40),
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
            selected_mail_idx_ = hit.primary_index;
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

        if (models_.slide_deck->slides().empty() && create_new_slide_if_empty) {
            add_new_slide(live_chart_.title, "Auto-exported vector chart from BriansSheets");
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
            payload += live_chart_.points[i].label + ":" + num_buf;
        }

        bos::slides::SlideElement el{};
        el.content = std::move(payload);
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
        if (!models_.sheet_store) return 0;
        const size_t rows_written = bos::sheets::PivotTableEngine::materialize(*models_.sheet_store, spec);
        recalculate_cross_sheet_cascade();
        sync_formula_bar_from_selection();
        return rows_written;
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
        if (cmd_id == "word.export_html") { switch_workspace(ActiveApp::Word); return export_word_html("briansword_export.html"); }
        if (cmd_id == "word.export_md") { switch_workspace(ActiveApp::Word); return export_word_markdown("briansword_export.md"); }
        if (cmd_id == "word.export_txt") { switch_workspace(ActiveApp::Word); return export_word_plaintext("briansword_export.txt"); }
        if (cmd_id == "word.export_rtf") { switch_workspace(ActiveApp::Word); return export_word_rtf("briansword_export.rtf"); }
        if (cmd_id == "word.export_tex") { switch_workspace(ActiveApp::Word); return export_word_latex("briansword_export.tex"); }
        if (cmd_id == "word.export_xhtml") { switch_workspace(ActiveApp::Word); return export_word_xhtml("briansword_chapter.xhtml"); }
        if (cmd_id == "word.export_adoc") { switch_workspace(ActiveApp::Word); return export_word_asciidoc("briansword_export.adoc"); }
        if (cmd_id == "word.export_rst") { switch_workspace(ActiveApp::Word); return export_word_rst("briansword_export.rst"); }
        if (cmd_id == "word.export_wiki") { switch_workspace(ActiveApp::Word); return export_word_mediawiki("briansword_export.wiki"); }
        if (cmd_id == "word.export_org") { switch_workspace(ActiveApp::Word); return export_word_org("briansword_export.org"); }
        if (cmd_id == "word.export_textile") { switch_workspace(ActiveApp::Word); return export_word_textile("briansword_export.textile"); }
        if (cmd_id == "word.export_bbcode") { switch_workspace(ActiveApp::Word); return export_word_bbcode("briansword_export.bbcode"); }
        if (cmd_id == "word.export_creole") { switch_workspace(ActiveApp::Word); return export_word_creole("briansword_export.creole"); }
        if (cmd_id == "word.export_pod") { switch_workspace(ActiveApp::Word); return export_word_pod("briansword_export.pod"); }
        if (cmd_id == "word.export_man") { switch_workspace(ActiveApp::Word); return export_word_manpage("briansword.1"); }
        if (cmd_id == "word.export_typst") { switch_workspace(ActiveApp::Word); return export_word_typst("briansword_export.typ"); }
        if (cmd_id == "word.export_reader_html") { switch_workspace(ActiveApp::Word); return export_word_reader_html("briansword_reader.html"); }
        if (cmd_id == "word.export_reveal_html") { switch_workspace(ActiveApp::Word); return export_word_reveal_html("briansword_slides.html"); }
        if (cmd_id == "word.export_mdx") { switch_workspace(ActiveApp::Word); return export_word_mdx("briansword_docs.mdx"); }
        if (cmd_id == "word.export_jekyll") { switch_workspace(ActiveApp::Word); return export_word_jekyll("2026-12-27-briansword-post.md"); }
        if (cmd_id == "word.export_hugo") { switch_workspace(ActiveApp::Word); return export_word_hugo("briansword_hugo.md"); }
        if (cmd_id == "word.export_eleventy") { switch_workspace(ActiveApp::Word); return export_word_eleventy("briansword_11ty.md"); }
        if (cmd_id == "word.export_astro") { switch_workspace(ActiveApp::Word); return export_word_astro("briansword_astro.md"); }
        if (cmd_id == "word.export_gmi") { switch_workspace(ActiveApp::Word); return export_word_gemtext("briansword_capsule.gmi"); }
        if (cmd_id == "word.export_ipynb") { switch_workspace(ActiveApp::Word); return export_word_ipynb("briansword_notebook.ipynb"); }
        if (cmd_id == "mail.export_md") { switch_workspace(ActiveApp::Mail); return export_selected_mail_markdown("briansmail_message.md"); }
        if (cmd_id == "mail.export_eml") { switch_workspace(ActiveApp::Mail); return export_selected_mail_eml("briansmail_message.eml"); }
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
        slide_master_typo_.title_font_scale = std::clamp(scale, 1, 4);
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
        slide_master_typo_.accent_argb = argb;
    }

    void reset_slide_master_typography() noexcept {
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
        slide_layouts_[idx] = kind;

        auto& slide = const_cast<bos::slides::Slide&>(models_.slide_deck->slides()[idx]);
        slide.elements.clear();

        if (kind == SlideLayoutKind::Title) {
            if (!primary_text.empty()) {
                bos::slides::SlideElement el{};
                el.kind = bos::slides::ElementKind::TextBox;
                el.content = std::move(primary_text);
                slide.elements.push_back(std::move(el));
            }
        } else if (kind == SlideLayoutKind::TwoColumn) {
            bos::slides::SlideElement left_el{};
            left_el.kind = bos::slides::ElementKind::TextBox;
            left_el.content = primary_text.empty() ? "Left Column: Key Metrics" : std::move(primary_text);
            slide.elements.push_back(std::move(left_el));

            bos::slides::SlideElement right_el{};
            right_el.kind = bos::slides::ElementKind::TextBox;
            right_el.content = secondary_text.empty() ? "Right Column: Analysis" : std::move(secondary_text);
            slide.elements.push_back(std::move(right_el));
        } else if (kind == SlideLayoutKind::FullChart) {
            bos::slides::SlideElement chart_el{};
            chart_el.kind = bos::slides::ElementKind::MermaidDiagram;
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
        return bos::slides::SlideHtmlExporter::to_html5_slideshow(
            *models_.slide_deck, slide_speaker_notes_, (slide_master_theme() == bos::slides::SlideThemeKind::Blueprint ? "Blueprint" : (slide_master_theme() == bos::slides::SlideThemeKind::SolarizedLight ? "Solarized Light" : "Dark Nebula")));
    }

    bool export_slides_html(const std::filesystem::path& output_path) const {
        if (!models_.slide_deck) return false;
        return bos::slides::SlideHtmlExporter::export_file(
            output_path, *models_.slide_deck, slide_speaker_notes_, (slide_master_theme() == bos::slides::SlideThemeKind::Blueprint ? "Blueprint" : (slide_master_theme() == bos::slides::SlideThemeKind::SolarizedLight ? "Solarized Light" : "Dark Nebula")));
    }

    // --- BriansSlides Duplicate Slide & Reorder Slide Up/Down Controls ---
    bool duplicate_active_slide() {
        if (!models_.slide_deck || models_.slide_deck->slides().empty()) return false;
        const size_t idx = std::min(active_slide_idx_, models_.slide_deck->slides().size() - 1);
        if (!models_.slide_deck->duplicate_slide(idx)) return false;

        if (auto nit = slide_speaker_notes_.find(idx); nit != slide_speaker_notes_.end()) {
            slide_speaker_notes_[idx + 1] = nit->second;
        }
        if (auto tit = slide_transitions_.find(idx); tit != slide_transitions_.end()) {
            slide_transitions_[idx + 1] = tit->second;
        }
        if (auto cit = exported_slide_charts_.find(idx); cit != exported_slide_charts_.end()) {
            exported_slide_charts_[idx + 1] = cit->second;
        }
        if (auto bit = slide_backgrounds_.find(idx); bit != slide_backgrounds_.end()) {
            slide_backgrounds_[idx + 1] = bit->second;
        }
        active_slide_idx_ = idx + 1;
        return true;
    }

    bool move_active_slide_up() {
        if (!models_.slide_deck || active_slide_idx_ == 0 || active_slide_idx_ >= models_.slide_deck->slides().size()) {
            return false;
        }
        const size_t a = active_slide_idx_;
        const size_t b = a - 1;
        if (!models_.slide_deck->move_slide(a, b)) return false;
        swap_slide_metadata(a, b);
        active_slide_idx_ = b;
        return true;
    }

    bool move_active_slide_down() {
        if (!models_.slide_deck || active_slide_idx_ + 1 >= models_.slide_deck->slides().size()) {
            return false;
        }
        const size_t a = active_slide_idx_;
        const size_t b = a + 1;
        if (!models_.slide_deck->move_slide(a, b)) return false;
        swap_slide_metadata(a, b);
        active_slide_idx_ = b;
        return true;
    }

    void swap_slide_metadata(size_t a, size_t b) {
        auto swap_map_entry = [](auto& m, size_t k1, size_t k2) {
            const auto it1 = m.find(k1);
            const auto it2 = m.find(k2);
            const bool has1 = (it1 != m.end());
            const bool has2 = (it2 != m.end());
            if (has1 && has2) {
                std::swap(it1->second, it2->second);
            } else if (has1) {
                auto v = std::move(it1->second);
                m.erase(it1);
                m[k2] = std::move(v);
            } else if (has2) {
                auto v = std::move(it2->second);
                m.erase(it2);
                m[k1] = std::move(v);
            }
        };
        swap_map_entry(slide_speaker_notes_, a, b);
        swap_map_entry(slide_transitions_, a, b);
        swap_map_entry(exported_slide_charts_, a, b);
        swap_map_entry(slide_backgrounds_, a, b);
    }

    // --- BriansSlides Slide Master Themes (Dark Nebula, Solarized Light, Blueprint) ---
    void set_slide_master_theme(bos::slides::SlideThemeKind kind) noexcept {
        active_slide_theme_ = kind;
    }

    [[nodiscard]] bos::slides::SlideThemeKind slide_master_theme() const noexcept {
        return active_slide_theme_;
    }

    [[nodiscard]] bos::slides::SlideThemePalette slide_master_palette() const noexcept {
        return bos::slides::SlideMasterThemeEngine::palette_for(active_slide_theme_);
    }

    // --- BriansSlides Transition Effects (Fade, SlideLeft, Zoom) & Auto-Advance Rehearsal ---
    void set_slide_transition(size_t slide_idx, bos::slides::TransitionEffect effect, uint32_t duration_ms = 400) {
        slide_transitions_[slide_idx] = {effect, duration_ms};
    }

    [[nodiscard]] bos::slides::SlideTransitionSpec get_slide_transition(size_t slide_idx) const {
        auto it = slide_transitions_.find(slide_idx);
        return (it != slide_transitions_.end()) ? it->second : bos::slides::SlideTransitionSpec{};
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
        advance_presenter_timer_seconds(dt_ms / 1000ULL);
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
        if (!custom_dict_path_.empty()) {
            (void)spell_checker_.save_custom_dictionary(custom_dict_path_);
        }
    }

    [[nodiscard]] std::vector<bos::core::MisspelledSpan> check_word_spelling() const {
        if (!models_.word_doc || !spellcheck_enabled_) return {};
        return spell_checker_.check_text(models_.word_doc->buffer().str());
    }

    bool apply_spelling_correction(const bos::core::MisspelledSpan& span, std::string_view replacement) {
        if (!models_.word_doc) return false;
        const std::string cur = models_.word_doc->buffer().str();
        if (span.offset + span.length > cur.size()) return false;

        models_.word_doc->history().push_and_execute(
            std::make_unique<bos::core::DeleteTextCommand>(*models_.word_doc, span.offset, span.length)
        );
        if (!replacement.empty()) {
            models_.word_doc->history().push_and_execute(
                std::make_unique<bos::core::InsertTextCommand>(*models_.word_doc, span.offset, std::string(replacement))
            );
        }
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
        return bos::core::PDFExporter::export_word_markdown_pdf(
            "BriansWord Document", models_.word_doc->buffer().str(), filepath);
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
        bos::sheets::SheetSortFilterEngine::sort_range(*models_.sheet_store, keys, has_header ? 1 : 0);
        recalculate_cross_sheet_cascade();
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

        const uint32_t orig_col = selected_col_;
        const size_t orig_row = selected_row_;

        for (size_t r = 0; r < grid.size(); ++r) {
            for (uint32_t c = 0; c < grid[r].size(); ++c) {
                if (grid[r][c].empty()) continue;
                select_sheet_cell(c, r);
                (void)commit_formula_bar(grid[r][c]);
            }
        }
        select_sheet_cell(orig_col, orig_row);
        return true;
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
            const size_t total_sheets = workbook_.sheet_count();
            for (size_t s_off = 0; s_off < total_sheets; ++s_off) {
                const size_t s_idx = (workbook_.active_index() + s_off) % total_sheets;
                for (size_t r = 0; r < 256; ++r) {
                    for (uint32_t c = 0; c < 32; ++c) {
                        if (s_off == 0 && (r < selected_row_ || (r == selected_row_ && c <= selected_col_))) {
                            continue;
                        }
                        const std::string cell_repr = inspect_workbook_cell_text(s_idx, c, r);
                        if (cell_repr.find(needle) != std::string::npos) {
                            (void)select_sheet_tab(s_idx);
                            select_sheet_cell(c, r);
                            copy_to_buf(find_status_buf_, "Matched " + workbook_.sheets()[s_idx].name + "!" + selected_cell_label());
                            return true;
                        }
                    }
                }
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
            for (size_t i = matches.size(); i > 0; --i) {
                const auto& m = matches[i - 1];
                models_.word_doc->history().push_and_execute(
                    std::make_unique<bos::core::DeleteTextCommand>(*models_.word_doc, m.offset, m.length)
                );
                if (!repl.empty()) {
                    models_.word_doc->history().push_and_execute(
                        std::make_unique<bos::core::InsertTextCommand>(*models_.word_doc, m.offset, std::string(repl))
                    );
                }
            }
            sync_word_buffer_from_model();
            word_caret_pos_ = std::min(word_caret_pos_, models_.word_doc->buffer().str().size());
            copy_to_buf(find_status_buf_, "Replaced " + std::to_string(matches.size()) + " match(es)");
            return matches.size();
        }

        if (active_app_ == ActiveApp::Sheets) {
            size_t replaced_cells = 0;
            const size_t prev_tab = workbook_.active_index();
            const uint32_t prev_col = selected_col_;
            const size_t prev_row = selected_row_;

            for (size_t s_idx = 0; s_idx < workbook_.sheet_count(); ++s_idx) {
                for (size_t r = 0; r < 256; ++r) {
                    for (uint32_t c = 0; c < 32; ++c) {
                        std::string current = inspect_workbook_cell_text(s_idx, c, r);
                        if (current.empty() || current.find(needle) == std::string::npos) continue;

                        const size_t n = bos::core::FindReplaceEngine::replace_all_in_string(current, needle, repl);
                        if (n > 0) {
                            (void)select_sheet_tab(s_idx);
                            select_sheet_cell(c, r);
                            (void)commit_formula_bar(current);
                            replaced_cells += n;
                        }
                    }
                }
            }
            (void)select_sheet_tab(prev_tab);
            select_sheet_cell(prev_col, prev_row);
            copy_to_buf(find_status_buf_, "Replaced " + std::to_string(replaced_cells) + " cell match(es)");
            return replaced_cells;
        }
        return 0;
    }

    // --- Cross-Platform & TriadOS IPC Clipboard (Cmd+C / Cmd+V) ---
    bool copy_active_selection_to_clipboard() const {
        if (active_app_ == ActiveApp::Word && models_.word_doc) {
            return bos::core::SystemClipboard::copy_text(models_.word_doc->buffer().str());
        }
        if (active_app_ == ActiveApp::Sheets && models_.sheet_store) {
            const std::string key = make_sheet_cell_key(workbook_.active_index(), selected_col_, selected_row_);
            auto fit = workbook_formulas_.find(key);
            if (fit != workbook_formulas_.end()) {
                return bos::core::SystemClipboard::copy_text(fit->second);
            }
            auto val = models_.sheet_store->get_cell(selected_col_, selected_row_);
            if (std::holds_alternative<double>(val)) {
                return bos::core::SystemClipboard::copy_text(std::to_string(std::get<double>(val)));
            }
            if (std::holds_alternative<std::string>(val)) {
                return bos::core::SystemClipboard::copy_text(std::get<std::string>(val));
            }
            return bos::core::SystemClipboard::copy_text("");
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
            return commit_formula_bar(text);
        }
        if (active_app_ == ActiveApp::Slides && models_.slide_deck) {
            add_new_slide("Pasted Slide", text);
            return true;
        }
        return false;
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
        return bos::mail::MailPreviewRenderer::render_body(msgs[idx]->from);
    }

    // --- Multi-Sheet Workbook Tabs (Sheet1, Sheet2, + Add Sheet) ---
    size_t add_sheet_tab(std::string name = "") {
        const size_t idx = workbook_.add_sheet(std::move(name));
        models_.sheet_store = &workbook_.active_sheet().store;
        sync_formula_bar_from_selection();
        return idx;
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
        return bos::core::PDFExporter::export_slides_pdf(*models_.slide_deck, filepath);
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

    bool save_workspace_bos(std::string_view path_override = "") {
        auto target = bos::core::NativeFileDialog::save_bos_dialog("Workspace.bos", path_override);
        if (!target) return false;
        last_bos_path_ = target->string();
        if (active_app_ == ActiveApp::Word && models_.word_doc) {
            return write_doc_bos(*target, *models_.word_doc);
        }
        if (active_app_ == ActiveApp::Sheets) {
            bos::sheets::WorkbookDocument wb_doc("BriansSheets Workbook");
            wb_doc.workbook() = workbook_;
            wb_doc.formulas() = workbook_formulas_;
            return write_doc_bos(*target, wb_doc);
        }
        if (active_app_ == ActiveApp::Slides && models_.slide_deck) {
            return write_doc_bos(*target, *models_.slide_deck);
        }
        if (active_app_ == ActiveApp::Mail && models_.mail_store) {
            return write_doc_bos(*target, *models_.mail_store);
        }
        return false;
    }

    bool open_workspace_bos(std::string_view path_override = "") {
        auto target = bos::core::NativeFileDialog::open_bos_dialog(path_override);
        if (!target) return false;
        last_bos_path_ = target->string();
        if (active_app_ == ActiveApp::Word && models_.word_doc) {
            if (!read_doc_bos(*target, *models_.word_doc)) return false;
            sync_word_buffer_from_model();
            return true;
        }
        if (active_app_ == ActiveApp::Sheets) {
            bos::sheets::WorkbookDocument wb_doc;
            if (!read_doc_bos(*target, wb_doc)) return false;
            workbook_ = std::move(wb_doc.workbook());
            workbook_formulas_ = std::move(wb_doc.formulas());
            models_.sheet_store = &workbook_.active_sheet().store;
            recalculate_cross_sheet_cascade();
            return true;
        }
        if (active_app_ == ActiveApp::Slides && models_.slide_deck) {
            if (!read_doc_bos(*target, *models_.slide_deck)) return false;
            active_slide_idx_ = 0;
            sync_slide_buffers_from_model();
            return true;
        }
        if (active_app_ == ActiveApp::Mail && models_.mail_store) {
            return read_doc_bos(*target, *models_.mail_store);
        }
        return false;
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
        auto& slides = const_cast<std::vector<bos::slides::Slide>&>(models_.slide_deck->slides());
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
        auto& slides = const_cast<std::vector<bos::slides::Slide>&>(models_.slide_deck->slides());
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

    void commit_word_editor_text(std::string_view updated_text) {
        if (!models_.word_doc) return;
        const size_t current_len = models_.word_doc->buffer().length();
        if (current_len > 0) {
            models_.word_doc->history().push_and_execute(
                std::make_unique<bos::core::DeleteTextCommand>(*models_.word_doc, 0, current_len)
            );
        }
        if (!updated_text.empty()) {
            models_.word_doc->history().push_and_execute(
                std::make_unique<bos::core::InsertTextCommand>(*models_.word_doc, 0, std::string(updated_text))
            );
        }
        sync_word_buffer_from_model();
    }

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

    size_t add_new_slide(std::string title, std::string initial_mermaid = "") {
        if (!models_.slide_deck) return 0;
        auto& slide = models_.slide_deck->add_slide(std::move(title));
        if (!initial_mermaid.empty()) {
            slide.add_mermaid({60.0f, 180.0f}, {700.0f, 420.0f}, std::move(initial_mermaid));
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
        auto& slides = const_cast<std::vector<bos::slides::Slide>&>(models_.slide_deck->slides());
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
            slide.add_mermaid({60.0f, 180.0f}, {700.0f, 420.0f}, std::string(new_mermaid));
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

    [[nodiscard]] bos::sheets::LookupFormulaEngine::SheetResolver make_workbook_sheet_resolver() const {
        return [this](std::string_view sheet_name) -> const bos::sheets::ColumnStore* {
            const std::string target = to_lower_copy(sheet_name);
            for (const auto& tab : workbook_.sheets()) {
                if (to_lower_copy(tab.name) == target) {
                    return &tab.store;
                }
            }
            return nullptr;
        };
    }

    bool commit_formula_bar(std::string_view input) {
        if (!cell_validation_.validate_input(workbook_.active_index(), selected_col_, selected_row_, input)) {
            return false;
        }
        if (models_.sheet_store && !input.empty() && input.front() == '=') {
            const auto resolver = make_workbook_sheet_resolver();
            if (const auto lb_res = bos::sheets::LookupBranchEngine::try_evaluate(input, *models_.sheet_store, resolver);
                lb_res.has_value()) {
                if (std::holds_alternative<double>(*lb_res)) {
                    models_.sheet_store->set_number(selected_col_, selected_row_, std::get<double>(*lb_res));
                } else if (std::holds_alternative<std::string>(*lb_res)) {
                    models_.sheet_store->set_string(selected_col_, selected_row_, std::get<std::string>(*lb_res));
                } else {
                    models_.sheet_store->clear_cell(selected_col_, selected_row_);
                }
                recalculate_cross_sheet_cascade();
                sync_formula_bar_from_selection();
                return true;
            }
            if (const auto fin_res = bos::sheets::FinancialFormulaEngine::try_evaluate(input, *models_.sheet_store, resolver);
                fin_res.has_value()) {
                models_.sheet_store->set_number(selected_col_, selected_row_, *fin_res);
                recalculate_cross_sheet_cascade();
                sync_formula_bar_from_selection();
                return true;
            }
            if (const auto stat_res = bos::sheets::StatFormulaEngine::try_evaluate(input, *models_.sheet_store, resolver);
                stat_res.has_value()) {
                models_.sheet_store->set_number(selected_col_, selected_row_, *stat_res);
                recalculate_cross_sheet_cascade();
                sync_formula_bar_from_selection();
                return true;
            }
            if (const auto date_res = bos::sheets::DateFormulaEngine::try_evaluate(input, *models_.sheet_store, resolver);
                date_res.has_value()) {
                if (std::holds_alternative<std::string>(*date_res)) {
                    models_.sheet_store->set_string(selected_col_, selected_row_, std::get<std::string>(*date_res));
                } else if (std::holds_alternative<double>(*date_res)) {
                    models_.sheet_store->set_number(selected_col_, selected_row_, std::get<double>(*date_res));
                }
                recalculate_cross_sheet_cascade();
                sync_formula_bar_from_selection();
                return true;
            }
            if (const auto math_res = bos::sheets::MathFormulaEngine::try_evaluate(input, *models_.sheet_store, resolver);
                math_res.has_value()) {
                models_.sheet_store->set_number(selected_col_, selected_row_, *math_res);
                recalculate_cross_sheet_cascade();
                sync_formula_bar_from_selection();
                return true;
            }
            if (const auto logic_res = bos::sheets::LogicalFormulaEngine::try_evaluate(input, *models_.sheet_store, resolver);
                logic_res.has_value()) {
                if (std::holds_alternative<std::string>(*logic_res)) {
                    models_.sheet_store->set_string(selected_col_, selected_row_, std::get<std::string>(*logic_res));
                } else if (std::holds_alternative<double>(*logic_res)) {
                    models_.sheet_store->set_number(selected_col_, selected_row_, std::get<double>(*logic_res));
                }
                recalculate_cross_sheet_cascade();
                sync_formula_bar_from_selection();
                return true;
            }
            if (const auto txt_res = bos::sheets::TextFormulaEngine::try_evaluate(input, *models_.sheet_store, resolver);
                txt_res.has_value()) {
                const std::string low_in = to_lower_copy(input);
                if (low_in.starts_with("=len(") || low_in.starts_with("=find(") || low_in.starts_with("=search(") || low_in.starts_with("=exact(") || low_in.starts_with("=arabic(") || low_in.starts_with("=decimal(")) {
                    models_.sheet_store->set_number(selected_col_, selected_row_, static_cast<double>(std::atoi(txt_res->c_str())));
                } else {
                    models_.sheet_store->set_string(selected_col_, selected_row_, *txt_res);
                }
                recalculate_cross_sheet_cascade();
                sync_formula_bar_from_selection();
                return true;
            }
            if (const auto agg_res = bos::sheets::ConditionalAggEngine::try_evaluate(input, *models_.sheet_store, resolver);
                agg_res.has_value()) {
                models_.sheet_store->set_number(selected_col_, selected_row_, *agg_res);
                recalculate_cross_sheet_cascade();
                sync_formula_bar_from_selection();
                return true;
            }
            if (const auto cell_res = bos::sheets::LookupFormulaEngine::try_evaluate_cell(input, *models_.sheet_store, resolver);
                cell_res.has_value()) {
                if (std::holds_alternative<std::string>(*cell_res)) {
                    models_.sheet_store->set_string(selected_col_, selected_row_, std::get<std::string>(*cell_res));
                } else if (std::holds_alternative<double>(*cell_res)) {
                    models_.sheet_store->set_number(selected_col_, selected_row_, std::get<double>(*cell_res));
                }
                recalculate_cross_sheet_cascade();
                sync_formula_bar_from_selection();
                return true;
            }
        }
        if (!models_.sheet_store) return false;
        copy_to_buf(formula_bar_buf_, input);

        std::string text(input);
        if (text.empty()) {
            if (models_.dep_graph) {
                models_.dep_graph->remove_formula(selected_col_, selected_row_);
                models_.sheet_store->clear_cell(selected_col_, selected_row_);
                models_.dep_graph->propagate_from({selected_col_, selected_row_}, *models_.sheet_store, models_.sql_driver);
            } else {
                models_.sheet_store->clear_cell(selected_col_, selected_row_);
            }
            raw_formulas_.erase(pack_coord(selected_col_, selected_row_));
            return true;
        }

        if (text.front() == '=') {
    raw_formulas_[pack_coord(selected_col_, selected_row_)] = text;
        const std::string wb_key = make_sheet_cell_key(workbook_.active_index(), selected_col_, selected_row_);
        if (!text.empty() && text.front() == '=') {
            workbook_formulas_[wb_key] = std::string(text);
        } else {
            workbook_formulas_.erase(wb_key);
        }
            if (models_.dep_graph) {
                return models_.dep_graph->set_formula(
                    *models_.sheet_store, selected_col_, selected_row_, text, models_.sql_driver
                );
            }
            return bos::sheets::FormulaEvaluator::evaluate_into_cell(
                *models_.sheet_store, selected_col_, selected_row_, text, models_.sql_driver
            );
        }

        raw_formulas_.erase(pack_coord(selected_col_, selected_row_));
        char* end_ptr = nullptr;
        const double num = std::strtod(text.c_str(), &end_ptr);
        if (end_ptr != text.c_str() && *end_ptr == '\0') {
            if (models_.dep_graph) {
                models_.dep_graph->update_number_and_recalculate(
                    *models_.sheet_store, selected_col_, selected_row_, num, models_.sql_driver
                );
            } else {
                models_.sheet_store->set_number(selected_col_, selected_row_, num);
            }
        } else {
            if (models_.dep_graph) models_.dep_graph->remove_formula(selected_col_, selected_row_);
            models_.sheet_store->set_string(selected_col_, selected_row_, std::move(text));
            if (models_.dep_graph) {
                models_.dep_graph->propagate_from({selected_col_, selected_row_}, *models_.sheet_store, models_.sql_driver);
            }
        }
        recalculate_cross_sheet_cascade();
        return true;
    }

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

    void render_imgui_panels() {
#if defined(BOS_HAS_IMGUI)
        ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::Begin("BriansOfficeSuite Workspace", nullptr,
                     ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_MenuBar);

        if (ImGui::BeginMenuBar()) {
            if (ImGui::Selectable("BriansWord", active_app_ == ActiveApp::Word, 0, ImVec2(130, 0))) {
                switch_workspace(ActiveApp::Word);
            }
            if (ImGui::Selectable("BriansSheets", active_app_ == ActiveApp::Sheets, 0, ImVec2(140, 0))) {
                switch_workspace(ActiveApp::Sheets);
            }
            if (ImGui::Selectable("BriansSlides", active_app_ == ActiveApp::Slides, 0, ImVec2(140, 0))) {
                switch_workspace(ActiveApp::Slides);
            }
            if (ImGui::Selectable("BriansMail", active_app_ == ActiveApp::Mail, 0, ImVec2(130, 0))) {
                switch_workspace(ActiveApp::Mail);
            }
            ImGui::Separator();
            if (ImGui::Button("Save .bos", ImVec2(95, 0))) {
                save_workspace_bos();
            }
            if (ImGui::Button("Open .bos", ImVec2(95, 0))) {
                open_workspace_bos();
            }
            if (ImGui::Button("Copy", ImVec2(64, 0))) {
                copy_active_selection_to_clipboard();
            }
            if (ImGui::Button("Paste", ImVec2(64, 0))) {
                paste_clipboard_into_active();
            }
            if (ImGui::Button("Find/Replace", ImVec2(105, 0))) {
                find_replace_open_ = !find_replace_open_;
            }
            ImGui::EndMenuBar();
        }

        if (find_replace_open_) {
            ImGui::SetNextItemWidth(180.0f);
            ImGui::InputTextWithHint("##FindInput", "Find...", find_term_buf_.data(), find_term_buf_.size());
            ImGui::SameLine();
            ImGui::SetNextItemWidth(180.0f);
            ImGui::InputTextWithHint("##ReplaceInput", "Replace with...", replace_term_buf_.data(), replace_term_buf_.size());
            ImGui::SameLine();
            if (ImGui::Button("Find Next", ImVec2(90, 0))) {
                (void)find_next_match();
            }
            ImGui::SameLine();
            if (ImGui::Button("Replace All", ImVec2(95, 0))) {
                (void)replace_all_matches();
            }
            ImGui::SameLine();
            if (ImGui::Button("X", ImVec2(26, 0))) {
                close_find_replace();
            }
            if (find_status_buf_[0] != '\0') {
                ImGui::SameLine();
                ImGui::TextDisabled("%s", find_status_buf_.data());
            }
            ImGui::Separator();
        }

        if (active_app_ == ActiveApp::Word && models_.word_doc) {
            bool wrap_on = word_layout_.word_wrap_enabled;
            if (ImGui::Checkbox("Word Wrap", &wrap_on)) set_word_wrap_enabled(wrap_on);
            ImGui::SameLine();
            if (ImGui::SmallButton("Margin: Narrow")) set_word_page_margin(bos::word::PageMarginPreset::Narrow);
            ImGui::SameLine();
            if (ImGui::SmallButton("Margin: Normal")) set_word_page_margin(bos::word::PageMarginPreset::Normal);
            ImGui::SameLine();
            if (ImGui::SmallButton("Margin: Wide")) set_word_page_margin(bos::word::PageMarginPreset::Wide);
            ImGui::SameLine();
            bool pp_on = word_print_preview_;
            if (ImGui::Checkbox("Print Preview", &pp_on)) set_word_print_preview(pp_on);
            ImGui::SameLine();
            if (ImGui::SmallButton("Page Break (---)")) (void)insert_word_page_break();
            {
                const auto st_hud = word_document_stats();
                ImGui::Text("Words: %zu | Paras: %zu | Sentences: %zu | Read: ~%zu min (%zus)",
                            st_hud.word_count, st_hud.paragraph_count, st_hud.sentence_count,
                            st_hud.reading_time_minutes, st_hud.reading_time_seconds);
            }
            if (word_print_preview_) {
                const size_t total_pg = word_page_count();
                if (ImGui::SmallButton("Prev Page") && word_current_page_ > 0) set_current_word_page(word_current_page_ - 1);
                ImGui::SameLine();
                ImGui::Text("Page %zu of %zu", word_current_page_ + 1, total_pg);
                ImGui::SameLine();
                if (ImGui::SmallButton("Next Page")) set_current_word_page(word_current_page_ + 1);
            }
            if (ImGui::SmallButton("Insert TOC")) {
                (void)insert_word_table_of_contents();
            }
            ImGui::SameLine();
            {
                const auto st = compute_word_stats();
                ImGui::TextDisabled("Words: %zu  |  Chars: %zu (%zu no-space)  |  Lines: %zu  |  Read Time: ~%zus",
                                    st.words, st.chars_with_spaces, st.chars_no_spaces, st.lines, st.reading_seconds);
            }
            if (ImGui::Button("Insert Table (3x3)", ImVec2(145, 0))) {
                (void)insert_word_table(2, 3);
            }
            ImGui::SameLine();
            if (ImGui::Button("Export PDF", ImVec2(105, 0))) {
                (void)export_word_to_pdf("BriansWord_Export.pdf");
            }
            const auto md_tables = parsed_word_tables();
            for (size_t t = 0; t < md_tables.size(); ++t) {
                const auto& tbl = md_tables[t];
                const int cols = static_cast<int>(std::max<size_t>(1, tbl.headers.size()));
                std::string tbl_id = "##WordPipeTbl" + std::to_string(t);
                if (ImGui::BeginTable(tbl_id.c_str(), cols, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
                    for (const auto& h : tbl.headers) ImGui::TableSetupColumn(h.c_str());
                    ImGui::TableHeadersRow();
                    for (const auto& r : tbl.rows) {
                        ImGui::TableNextRow();
                        for (int c = 0; c < cols; ++c) {
                            ImGui::TableSetColumnIndex(c);
                            const char* txt = (static_cast<size_t>(c) < r.size()) ? r[c].c_str() : "";
                            ImGui::TextUnformatted(txt);
                        }
                    }
                    ImGui::EndTable();
                }
            }
            if (ImGui::Button("Undo", ImVec2(80, 0))) word_undo();
            ImGui::SameLine();
            if (ImGui::Button("Redo", ImVec2(80, 0))) word_redo();
            ImGui::SameLine();
            if (ImGui::Button("Export PDF-A", ImVec2(120, 0))) {
                bos::core::PDFExporter::export_pdfa(*models_.word_doc, "BriansWord_Export.pdf");
            }
            ImGui::SameLine();
            const auto eqs = models_.word_doc->buffer().extract_latex_blocks();
            ImGui::Text("Chars: %zu | LaTeX Equations: %zu", models_.word_doc->buffer().length(), eqs.size());

            if (ImGui::InputTextMultiline("##PieceTableEditor", word_editor_buf_.data(), word_editor_buf_.size(),
                                          ImVec2(-1.0f, -1.0f))) {
                commit_word_editor_text(word_editor_buf_.data());
            }
        } else if (active_app_ == ActiveApp::Sheets && models_.sheet_store) {
            if (ImGui::SmallButton("Bind Bar Chart")) {
                bind_live_chart("Live Range Chart", bos::sheets::LiveChartKind::Bar, 0, 1, 1, 4);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Bind Line Chart")) {
                bind_live_chart("Live Range Chart", bos::sheets::LiveChartKind::Line, 0, 1, 1, 4);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Bind Pie Chart")) {
                bind_live_chart("Live Range Chart", bos::sheets::LiveChartKind::Pie, 0, 1, 1, 4);
            }
            if (live_chart_enabled_) {
                ImGui::SameLine();
                if (ImGui::SmallButton("Export Chart to Slide")) {
                    (void)export_live_chart_to_slide(true);
                }
            }
            for (size_t s = 0; s < workbook_.sheet_count(); ++s) {
                if (s > 0) ImGui::SameLine();
                const bool is_cur = (workbook_.active_index() == s);
                if (ImGui::Selectable(workbook_.sheets()[s].name.c_str(), is_cur, 0, ImVec2(90, 0))) {
                    select_sheet_tab(s);
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("+ Add Sheet", ImVec2(105, 0))) {
                add_sheet_tab();
            }
            ImGui::SameLine();
            if (ImGui::Button("Export CSV", ImVec2(95, 0))) {
                (void)export_active_sheet_csv();
            }
            ImGui::SameLine();
            if (ImGui::Button("Import CSV", ImVec2(95, 0))) {
                (void)import_active_sheet_csv();
            }
            ImGui::SameLine();
            if (ImGui::Button("Sort A->Z", ImVec2(85, 0))) {
                (void)sort_active_column(true, true);
            }
            ImGui::SameLine();
            if (ImGui::Button("Sort Z->A", ImVec2(85, 0))) {
                (void)sort_active_column(false, true);
            }
            ImGui::SetNextItemWidth(220.0f);
            if (ImGui::InputTextWithHint("##SheetAutoFilter", "Auto-Filter active column...",
                                         sheet_filter_buf_.data(), sheet_filter_buf_.size())) {
                set_sheet_auto_filter(selected_col_, sheet_filter_buf_.data());
            }
            ImGui::SameLine();
            if (ImGui::Button("Clear Filter", ImVec2(95, 0))) {
                clear_sheet_auto_filter();
            }
            ImGui::SameLine();
            if (ImGui::Button("Auto-Sum", ImVec2(85, 0))) {
                (void)trigger_auto_sum();
            }
            ImGui::SameLine();
            if (ImGui::Button("Highlight >50", ImVec2(110, 0))) {
                add_conditional_format_rule({
                    bos::sheets::CondRuleKind::GreaterThan,
                    std::min(selection_anchor_col_, selected_col_),
                    std::min(selection_anchor_row_, selected_row_),
                    std::max(selection_anchor_col_, selected_col_),
                    std::max(selection_anchor_row_, selected_row_),
                    50.0, 0xFF14532DU, 0xFF7F1D1DU
                });
            }
            ImGui::SameLine();
            if (ImGui::Button("Color Scale", ImVec2(95, 0))) {
                add_conditional_format_rule({
                    bos::sheets::CondRuleKind::ColorScale,
                    std::min(selection_anchor_col_, selected_col_),
                    std::min(selection_anchor_row_, selected_row_),
                    std::max(selection_anchor_col_, selected_col_),
                    std::max(selection_anchor_row_, selected_row_),
                    0.0, 0xFF10B981U, 0xFFEF4444U
                });
            }
            ImGui::SameLine();
            if (ImGui::Button("Freeze Top Row", ImVec2(115, 0))) {
                set_frozen_panes(1, 0);
            }
            ImGui::SameLine();
            if (ImGui::Button("Freeze Panes", ImVec2(105, 0))) {
                freeze_panes_at_selection();
            }
            ImGui::SameLine();
            if (ImGui::Button("Unfreeze", ImVec2(75, 0))) {
                unfreeze_panes();
            }
            ImGui::SameLine();
            if (ImGui::Button("$ Currency", ImVec2(90, 0))) {
                set_selection_number_format({bos::sheets::NumberStyleKind::Currency, 2, '$'});
            }
            ImGui::SameLine();
            if (ImGui::Button("% Percent", ImVec2(85, 0))) {
                set_selection_number_format({bos::sheets::NumberStyleKind::Percentage, 2, '$'});
            }
            ImGui::SameLine();
            if (ImGui::Button("1e+0 Sci", ImVec2(80, 0))) {
                set_selection_number_format({bos::sheets::NumberStyleKind::Scientific, 2, '$'});
            }
            ImGui::SameLine();
            if (ImGui::Button(".0+", ImVec2(42, 0))) {
                adjust_selection_decimal_places(1);
            }
            ImGui::SameLine();
            if (ImGui::Button(".0-", ImVec2(42, 0))) {
                adjust_selection_decimal_places(-1);
            }
            ImGui::SameLine();
            ImGui::TextDisabled("Sel: %s", selected_range_label().c_str());
            ImGui::Separator();

            if (ImGui::CollapsingHeader("BriansDB (.bdb) Browser & Visual Query Builder")) {
                if (ImGui::Button("Scan .bdb Files", ImVec2(140, 0))) {
                    refresh_bdb_browser(bdb_scan_dir_);
                }
                ImGui::SameLine();
                ImGui::Text("Found %zu .bdb file(s)", bdb_files_.size());

                if (!bdb_files_.empty()) {
                    ImGui::Columns(2, "BDBSplit", true);
                    for (size_t f = 0; f < bdb_files_.size(); ++f) {
                        if (ImGui::Selectable(bdb_files_[f].filename.c_str(), selected_bdb_idx_ == f)) {
                            select_bdb_file(f);
                        }
                    }
                    ImGui::NextColumn();
                    const auto& active_db = bdb_files_[selected_bdb_idx_];
                    ImGui::Text("Database: %s (%llu bytes)", active_db.filename.c_str(),
                                static_cast<unsigned long long>(active_db.byte_size));
                    for (size_t t = 0; t < active_db.tables.size(); ++t) {
                        if (ImGui::Selectable(active_db.tables[t].table_name.c_str(), selected_bdb_table_idx_ == t)) {
                            selected_bdb_table_idx_ = t;
                            query_spec_.table_name = active_db.tables[t].table_name;
                            query_spec_.selected_columns = active_db.tables[t].columns;
                        }
                    }
                    if (ImGui::Button("Insert & Run =SQL() at Selected Cell", ImVec2(260, 0))) {
                        execute_query_builder_into_selection();
                    }
                    ImGui::Columns(1);
                }
                ImGui::Separator();
            }

            const std::string cell_ref = selected_cell_label();
            ImGui::Text("[%s] fx:", cell_ref.c_str());
            ImGui::SameLine();
            ImGui::SetNextItemWidth(-120.0f);
            const bool enter_pressed = ImGui::InputText(
                "##FormulaBar", formula_bar_buf_.data(), formula_bar_buf_.size(),
                ImGuiInputTextFlags_EnterReturnsTrue
            );
            ImGui::SameLine();
            if (ImGui::Button("Apply", ImVec2(100, 0)) || enter_pressed) {
                commit_formula_bar(formula_bar_buf_.data());
            }

            if (ImGui::BeginTable("SheetGrid", 9, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_Resizable)) {
                ImGui::TableSetupScrollFreeze(static_cast<int>(frozen_cols_ + 1), static_cast<int>(frozen_rows_));
                ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, 36.0f);
                const char* col_headers[] = {"A", "B", "C", "D", "E", "F", "G", "H"};
                for (int c = 0; c < 8; ++c) ImGui::TableSetupColumn(col_headers[c]);
                ImGui::TableHeadersRow();

                const auto vis_rows = visible_sheet_rows(16);
                for (size_t r_sz : vis_rows) {
                    const int r = static_cast<int>(r_sz);
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0);
                    ImGui::Text("%d", r + 1);

                    for (int c = 0; c < 8; ++c) {
                        ImGui::TableSetColumnIndex(c + 1);
                    if (auto bg = evaluate_cell_highlight_argb(static_cast<uint32_t>(c), static_cast<size_t>(r))) {
                        const uint32_t a = (*bg >> 24) & 0xFFU;
                        const uint32_t red = (*bg >> 16) & 0xFFU;
                        const uint32_t grn = (*bg >> 8) & 0xFFU;
                        const uint32_t blu = *bg & 0xFFU;
                        ImGui::TableSetBgColor(ImGuiTableBgTarget_CellBg, IM_COL32(red, grn, blu, a));
                    }
                        const uint32_t ucol = static_cast<uint32_t>(c);
                        const size_t urow = static_cast<size_t>(r);
                        const bool is_selected = (selected_col_ == ucol && selected_row_ == urow);

                        std::array<char, 128> cell_text{};
                        auto val = models_.sheet_store->get_cell(ucol, urow);
                        if (std::holds_alternative<double>(val)) {
                            std::snprintf(cell_text.data(), cell_text.size(), "%.6g", std::get<double>(val));
                        } else if (std::holds_alternative<std::string>(val)) {
                            std::snprintf(cell_text.data(), cell_text.size(), "%s", std::get<std::string>(val).c_str());
                        }

                        std::array<char, 32> cell_id{};
                        std::snprintf(cell_id.data(), cell_id.size(), "%s##cell_%d_%d", cell_text.data(), r, c);
                        if (ImGui::Selectable(cell_id.data(), is_selected)) {
                            select_sheet_cell(ucol, urow);
                        }
                    }
                }
                ImGui::EndTable();
            }

            if (ImGui::CollapsingHeader("Live Chart & Sparkline Builder", ImGuiTreeNodeFlags_DefaultOpen)) {
                const char* chart_types[] = {"Bar", "Line", "Sparkline"};
                int kind_idx = static_cast<int>(active_chart_spec_.kind);
                if (ImGui::Combo("Chart Type", &kind_idx, chart_types, 3)) {
                    active_chart_spec_.kind = static_cast<bos::sheets::ChartKind>(kind_idx);
                    has_active_chart_ = true;
                }
                int lbl_c = static_cast<int>(active_chart_spec_.label_col);
                int val_c = static_cast<int>(active_chart_spec_.value_col);
                int r0 = static_cast<int>(active_chart_spec_.start_row);
                int r1 = static_cast<int>(active_chart_spec_.end_row);
                bool chart_dirty = false;
                chart_dirty |= ImGui::InputInt("Label Col", &lbl_c);
                chart_dirty |= ImGui::InputInt("Value Col", &val_c);
                chart_dirty |= ImGui::InputInt("Start Row", &r0);
                chart_dirty |= ImGui::InputInt("End Row", &r1);
                if (chart_dirty) {
                    active_chart_spec_.label_col = static_cast<uint32_t>(std::max(0, lbl_c));
                    active_chart_spec_.value_col = static_cast<uint32_t>(std::max(0, val_c));
                    active_chart_spec_.start_row = static_cast<size_t>(std::max(0, r0));
                    active_chart_spec_.end_row = static_cast<size_t>(std::max(r0, r1));
                    has_active_chart_ = true;
                }
                if (ImGui::Button("Render / Refresh Chart", ImVec2(190, 0))) {
                    has_active_chart_ = true;
                }
                if (has_active_chart_) {
                    const auto pts = compute_active_chart_points();
                    std::vector<float> vals;
                    vals.reserve(pts.size());
                    for (const auto& pt : pts) vals.push_back(static_cast<float>(pt.value));
                    if (!vals.empty()) {
                        if (active_chart_spec_.kind == bos::sheets::ChartKind::Bar) {
                            ImGui::PlotHistogram("##SheetBarPlot", vals.data(), static_cast<int>(vals.size()),
                                                 0, active_chart_spec_.title.c_str(), FLT_MAX, FLT_MAX, ImVec2(-1.0f, 140.0f));
                        } else {
                            ImGui::PlotLines("##SheetLinePlot", vals.data(), static_cast<int>(vals.size()),
                                             0, active_chart_spec_.title.c_str(), FLT_MAX, FLT_MAX, ImVec2(-1.0f, 140.0f));
                        }
                    }
                }
            }
        } else if (active_app_ == ActiveApp::Slides && models_.slide_deck) {
            if (ImGui::SmallButton("Duplicate Slide")) (void)duplicate_active_slide();
            ImGui::SameLine();
            if (ImGui::SmallButton("Layout: Title")) (void)apply_slide_layout_template(SlideLayoutKind::Title);
            ImGui::SameLine();
            if (ImGui::SmallButton("Layout: TwoColumn")) (void)apply_slide_layout_template(SlideLayoutKind::TwoColumn);
            ImGui::SameLine();
            if (ImGui::SmallButton("Layout: FullChart")) (void)apply_slide_layout_template(SlideLayoutKind::FullChart);
            const auto cur_bg = slide_background_style();
            float bg_rgb[3] = {
                static_cast<float>((cur_bg.top_argb >> 16) & 0xFFU) / 255.0f,
                static_cast<float>((cur_bg.top_argb >> 8) & 0xFFU) / 255.0f,
                static_cast<float>(cur_bg.top_argb & 0xFFU) / 255.0f
            };
            if (ImGui::ColorEdit3("Slide BG", bg_rgb, ImGuiColorEditFlags_NoInputs)) {
                const uint32_t r = static_cast<uint32_t>(std::clamp(bg_rgb[0], 0.0f, 1.0f) * 255.0f);
                const uint32_t g = static_cast<uint32_t>(std::clamp(bg_rgb[1], 0.0f, 1.0f) * 255.0f);
                const uint32_t b = static_cast<uint32_t>(std::clamp(bg_rgb[2], 0.0f, 1.0f) * 255.0f);
                set_slide_background_color(0xFF000000U | (r << 16) | (g << 8) | b);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Gradient: Indigo")) set_slide_gradient_preset(SlideGradientPreset::CosmicIndigo);
            ImGui::SameLine();
            if (ImGui::SmallButton("Gradient: Sunset")) set_slide_gradient_preset(SlideGradientPreset::SunsetHorizon);
            ImGui::SameLine();
            if (ImGui::SmallButton("Gradient: Aurora")) set_slide_gradient_preset(SlideGradientPreset::EmeraldAurora);
            ImGui::SameLine();
            if (ImGui::SmallButton("Reset BG")) clear_slide_background_override();
            if (ImGui::SmallButton("Title Scale +")) set_slide_master_font_scales(static_cast<uint8_t>(slide_master_typo_.title_font_scale + 1), slide_master_typo_.body_font_scale);
            ImGui::SameLine();
            if (ImGui::SmallButton("Title Scale -")) set_slide_master_font_scales(static_cast<uint8_t>(slide_master_typo_.title_font_scale > 1 ? slide_master_typo_.title_font_scale - 1 : 1), slide_master_typo_.body_font_scale);
            ImGui::SameLine();
            if (ImGui::SmallButton("Accent: Emerald")) set_slide_master_accent_color(0xFF10B981U);
            ImGui::SameLine();
            if (ImGui::SmallButton("Accent: Amber")) set_slide_master_accent_color(0xFFF59E0BU);
            ImGui::SameLine();
            if (ImGui::SmallButton("Reset Master Style")) reset_slide_master_typography();
            ImGui::SameLine();
            bool sn_vis = show_slide_numbers_;
            if (ImGui::Checkbox("Show Slide Numbers", &sn_vis)) set_slide_numbers_visible(sn_vis);
            ImGui::SameLine();
            bool ov_on = slide_overview_mode_;
            if (ImGui::Checkbox("Slide Grid Overview", &ov_on)) set_slide_overview_mode(ov_on);
            ImGui::SameLine();
            bool notes_ov = slide_speaker_notes_visible_;
            if (ImGui::Checkbox("Speaker Notes Overlay", &notes_ov)) set_slide_speaker_notes_visible(notes_ov);
            ImGui::SameLine();
            bool gg_on = slide_grid_guides_visible_;
            if (ImGui::Checkbox("Alignment Guides", &gg_on)) set_slide_grid_guides_visible(gg_on);
            if (slide_grid_guides_visible_) {
                ImGui::SameLine();
                int g_px = static_cast<int>(slide_grid_spacing_px_);
                ImGui::SetNextItemWidth(100.0f);
                if (ImGui::SliderInt("Grid (px)", &g_px, 16, 160)) {
                    set_slide_grid_spacing_px(static_cast<int32_t>(g_px));
                }
            }
            ImGui::SameLine();
            bool pb_on = slide_progress_bar_visible_;
            if (ImGui::Checkbox("Progress Bar", &pb_on)) set_slide_progress_bar_visible(pb_on);
            ImGui::SameLine();
            bool sf_on = slide_frame_visible_;
            if (ImGui::Checkbox("Slide Frame", &sf_on)) set_slide_frame_visible(sf_on);
            ImGui::SameLine();
            bool dt_on = slide_date_visible_;
            if (ImGui::Checkbox("Footer Date", &dt_on)) set_slide_date_visible(dt_on);
            ImGui::SameLine();
            if (ImGui::SmallButton("Subtitle: Cyan")) set_slide_subtitle_color(0xFF38BDF8U);
            ImGui::SameLine();
            if (ImGui::SmallButton("Subtitle: Amber")) set_slide_subtitle_color(0xFFF59E0BU);
            ImGui::SameLine();
            if (ImGui::SmallButton("Reset Subtitle Color")) clear_slide_subtitle_color();
            ImGui::SameLine();
            if (ImGui::SmallButton("Bullet: Disc")) set_slide_bullet_style(SlideBulletStyle::Disc);
            ImGui::SameLine();
            if (ImGui::SmallButton("Bullet: Square")) set_slide_bullet_style(SlideBulletStyle::Square);
            ImGui::SameLine();
            if (ImGui::SmallButton("Bullet: Arrow")) set_slide_bullet_style(SlideBulletStyle::Arrow);
            if (slide_date_visible_) {
                ImGui::SameLine();
                ImGui::SetNextItemWidth(120.0f);
                if (ImGui::InputText("##SlideDate", slide_date_buf_.data(), slide_date_buf_.size())) {
                    slide_date_text_ = std::string(slide_date_buf_.data());
                }
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Align: Left")) set_slide_title_alignment(SlideTitleAlignment::Left);
            ImGui::SameLine();
            if (ImGui::SmallButton("Align: Center")) set_slide_title_alignment(SlideTitleAlignment::Center);
            ImGui::SameLine();
            if (ImGui::SmallButton("Align: Right")) set_slide_title_alignment(SlideTitleAlignment::Right);
            if (ImGui::InputText("Watermark", slide_watermark_buf_.data(), slide_watermark_buf_.size())) {
                slide_watermark_ = std::string(slide_watermark_buf_.data());
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Watermark: CONFIDENTIAL")) set_slide_watermark("CONFIDENTIAL");
            ImGui::SameLine();
            if (ImGui::SmallButton("Clear Watermark")) clear_slide_watermark();
            ImGui::SameLine();
            if (ImGui::SmallButton("Aspect: 16:9")) set_slide_aspect_ratio(SlideAspectRatio::Widescreen16x9);
            ImGui::SameLine();
            if (ImGui::SmallButton("Aspect: 4:3")) set_slide_aspect_ratio(SlideAspectRatio::Classic4x3);
            int dur_ms = static_cast<int>(slide_transition_duration_ms_);
            ImGui::SetNextItemWidth(180.0f);
            if (ImGui::SliderInt("Transition (ms)", &dur_ms, 50, 5000)) {
                set_slide_transition_duration_ms(static_cast<uint32_t>(dur_ms));
            }
            ImGui::SameLine();
            int t_scale = slide_title_scale();
            ImGui::SetNextItemWidth(110.0f);
            if (ImGui::SliderInt("Title Scale", &t_scale, 1, 4)) {
                set_slide_title_scale(t_scale);
            }
            if (slide_overview_mode_ && models_.slide_deck) {
                const auto& sls = models_.slide_deck->slides();
                for (size_t ti = 0; ti < sls.size(); ++ti) {
                    if (ti > 0 && (ti % 4) != 0) ImGui::SameLine();
                    const std::string thumb_lbl = "#" + std::to_string(ti + 1) + " " + sls[ti].title + "##thumb_" + std::to_string(ti);
                    if (ImGui::Button(thumb_lbl.c_str(), ImVec2(170.0f, 44.0f))) {
                        active_slide_idx_ = ti;
                        slide_overview_mode_ = false;
                    }
                }
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Move Up")) (void)move_active_slide_up();
            ImGui::SameLine();
            if (ImGui::SmallButton("Move Down")) (void)move_active_slide_down();
            if (ImGui::SmallButton("Fade")) {
                set_slide_transition(active_slide_idx_, bos::slides::TransitionEffect::Fade, 400);
                slide_animator_.trigger(get_slide_transition(active_slide_idx_));
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("SlideLeft")) {
                set_slide_transition(active_slide_idx_, bos::slides::TransitionEffect::SlideLeft, 400);
                slide_animator_.trigger(get_slide_transition(active_slide_idx_));
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Zoom")) {
                set_slide_transition(active_slide_idx_, bos::slides::TransitionEffect::Zoom, 400);
                slide_animator_.trigger(get_slide_transition(active_slide_idx_));
            }
            ImGui::SameLine();
            if (ImGui::SmallButton(rehearsal_mode_active_ ? "Stop Rehearsal" : "Rehearse Auto-Advance")) {
                if (rehearsal_mode_active_) stop_rehearsal_mode();
                else start_rehearsal_mode(3000);
            }
            if (ImGui::Button(presenter_view_open_ ? "Exit Presenter View" : "Presenter View", ImVec2(150, 0))) {
                set_presenter_view(!presenter_view_open_);
            }
            if (presenter_view_open_) {
                ImGui::SameLine();
                ImGui::Text("Timer: %s", formatted_presenter_clock().c_str());
                ImGui::SameLine();
                if (ImGui::SmallButton("Start")) start_presenter_timer();
                ImGui::SameLine();
                if (ImGui::SmallButton("Pause")) pause_presenter_timer();
                ImGui::SameLine();
                if (ImGui::SmallButton("Reset")) reset_presenter_timer();

                if (ImGui::InputTextMultiline("##SlideSpeakerNotes", slide_notes_buf_.data(), slide_notes_buf_.size(),
                                              ImVec2(-1.0f, 84.0f))) {
                    slide_speaker_notes_[active_slide_idx_] = std::string(slide_notes_buf_.data());
                }
            }
            if (ImGui::Button("+ Add Slide", ImVec2(110, 0))) {
                add_new_slide("New Slide", "graph TD; A[Start] --> B[End];");
            }
            ImGui::SameLine();
            if (ImGui::Button("Export PDF", ImVec2(105, 0))) {
                export_slides_to_pdf("BriansSlides_Export.pdf");
            }
            ImGui::SameLine();
            if (ImGui::Button("< Prev", ImVec2(75, 0)) && active_slide_idx_ > 0) {
                select_slide(active_slide_idx_ - 1);
            }
            ImGui::SameLine();
            if (ImGui::Button("Next >", ImVec2(75, 0)) &&
                active_slide_idx_ + 1 < models_.slide_deck->slides().size()) {
                select_slide(active_slide_idx_ + 1);
            }
            ImGui::SameLine();
            ImGui::Text("Slide %zu / %zu",
                        models_.slide_deck->slides().empty() ? 0 : (active_slide_idx_ + 1),
                        models_.slide_deck->slides().size());

            if (!models_.slide_deck->slides().empty()) {
                bool changed = false;
                changed |= ImGui::InputText("Slide Title", slide_title_buf_.data(), slide_title_buf_.size());
                changed |= ImGui::InputText("Mermaid Graph", mermaid_editor_buf_.data(), mermaid_editor_buf_.size());
                if (changed) {
                    update_active_slide(slide_title_buf_.data(), mermaid_editor_buf_.data());
                }

                const auto& cur_slide = models_.slide_deck->slides()[active_slide_idx_];
                if (!cur_slide.elements.empty() && ImGui::CollapsingHeader("Element Inspector (Drag & Resize)", ImGuiTreeNodeFlags_DefaultOpen)) {
                    size_t el_idx = selected_slide_element_.value_or(0);
                    if (el_idx >= cur_slide.elements.size()) el_idx = 0;
                    int sel_i = static_cast<int>(el_idx);
                    if (ImGui::SliderInt("Element Index", &sel_i, 0, static_cast<int>(cur_slide.elements.size() - 1))) {
                        el_idx = static_cast<size_t>(sel_i);
                        selected_slide_element_ = el_idx;
                    }
                    const auto& el = cur_slide.elements[el_idx];
                    float pos_x = el.position.x;
                    float pos_y = el.position.y;
                    float sz_w = el.size.x;
                    float sz_h = el.size.y;
                    bool geom_changed = false;
                    geom_changed |= ImGui::DragFloat("Position X", &pos_x, 1.0f, 0.0f, 1280.0f);
                    geom_changed |= ImGui::DragFloat("Position Y", &pos_y, 1.0f, 48.0f, 800.0f);
                    geom_changed |= ImGui::DragFloat("Width", &sz_w, 1.0f, 20.0f, 1280.0f);
                    geom_changed |= ImGui::DragFloat("Height", &sz_h, 1.0f, 20.0f, 800.0f);
                    if (geom_changed) {
                        selected_slide_element_ = el_idx;
                        update_selected_element_geometry(pos_x, pos_y, sz_w, sz_h);
                    }
                }
            }
        } else if (active_app_ == ActiveApp::Mail && models_.mail_store) {
            if (ImGui::SmallButton((mail_folder_badge_label(MailFolder::Inbox) + "##fld_in").c_str())) set_mail_folder(MailFolder::Inbox);
            ImGui::SameLine();
            if (ImGui::SmallButton((mail_folder_badge_label(MailFolder::Starred) + "##fld_st").c_str())) set_mail_folder(MailFolder::Starred);
            ImGui::SameLine();
            if (ImGui::SmallButton((mail_folder_badge_label(MailFolder::Sent) + "##fld_se").c_str())) set_mail_folder(MailFolder::Sent);
            ImGui::SameLine();
            if (ImGui::SmallButton((mail_folder_badge_label(MailFolder::Drafts) + "##fld_dr").c_str())) set_mail_folder(MailFolder::Drafts);
            ImGui::SameLine();
            if (ImGui::SmallButton((mail_folder_badge_label(MailFolder::Archive) + "##fld_ar").c_str())) set_mail_folder(MailFolder::Archive);
            ImGui::SameLine();
            if (ImGui::SmallButton("Archive / Unarchive")) toggle_mail_archived(selected_mail_idx_);
            ImGui::SameLine();
            if (ImGui::SmallButton("Snooze (Tomorrow 9 AM)")) snooze_mail_message(selected_mail_idx_, "Tomorrow 09:00");
            ImGui::SameLine();
            if (ImGui::SmallButton("Clear Snooze")) unsnooze_mail_message(selected_mail_idx_);
            ImGui::SameLine();
            if (ImGui::SmallButton("Tag: [ACTION]")) (void)prefix_selected_mail_subject("ACTION");
            ImGui::SameLine();
            if (ImGui::SmallButton("Tag: [APPROVED]")) (void)prefix_selected_mail_subject("APPROVED");
            if (const auto snz = mail_snooze_reminder(selected_mail_idx_); snz.has_value()) {
                ImGui::Text("Follow-Up Reminder: %s", snz->c_str());
            }
            {
                const auto mstats = selected_mail_stats();
                ImGui::Text("Message Stats: %zu words | %zu chars | Read: ~%zu min (%zus)",
                            mstats.word_count, mstats.char_count,
                            mstats.reading_time_minutes, mstats.reading_time_seconds);
                ImGui::SetNextItemWidth(180.0f);
                if (ImGui::InputText("Find in Message", mail_body_find_buf_.data(), mail_body_find_buf_.size())) {
                    mail_body_find_query_ = std::string(mail_body_find_buf_.data());
                }
                if (!mail_body_find_query_.empty()) {
                    ImGui::SameLine();
                    ImGui::Text("Matches: %zu", count_selected_mail_matches());
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Clear Find")) clear_mail_body_find_query();
                }
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Save Draft")) (void)save_mail_draft();
            ImGui::SameLine();
            if (ImGui::SmallButton("Insert Signature")) apply_mail_signature_to_compose();
            ImGui::SameLine();
            if (ImGui::SmallButton("Toggle Star")) toggle_mail_starred(selected_mail_idx_);
            ImGui::SameLine();
            if (ImGui::SmallButton("Toggle Read/Unread")) toggle_mail_unread(selected_mail_idx_);
            ImGui::SameLine();
            if (ImGui::SmallButton("Mark All Read")) mark_all_mail_read();
            ImGui::SameLine();
            if (ImGui::SmallButton("Reply")) (void)reply_to_selected_mail();
            ImGui::SameLine();
            if (ImGui::SmallButton("Quick: GO")) (void)apply_mail_quick_reply(MailQuickReplyPreset::AcknowledgedGo);
            ImGui::SameLine();
            if (ImGui::SmallButton("Quick: Hold")) (void)apply_mail_quick_reply(MailQuickReplyPreset::HoldReview);
            ImGui::SameLine();
            if (ImGui::SmallButton("Quick: Approved")) (void)apply_mail_quick_reply(MailQuickReplyPreset::ApprovedSignOff);
            ImGui::SameLine();
            if (ImGui::SmallButton("Forward")) (void)forward_selected_mail();
            ImGui::SameLine();
            if (ImGui::SmallButton("Priority: High")) set_mail_priority(selected_mail_idx_, MailPriority::High);
            ImGui::SameLine();
            if (ImGui::SmallButton("Priority: Low")) set_mail_priority(selected_mail_idx_, MailPriority::Low);
            ImGui::SameLine();
            bool tg_on = mail_thread_grouping_;
            if (ImGui::Checkbox("Thread Grouping", &tg_on)) set_mail_thread_grouping(tg_on);
            ImGui::SameLine();
            if (ImGui::SmallButton("Domain: @triados.org")) set_mail_sender_domain_filter("@triados.org");
            ImGui::SameLine();
            if (ImGui::SmallButton("Clear Domain")) clear_mail_sender_domain_filter();
            ImGui::SameLine();
            if (ImGui::SmallButton("Auto-Tag Priorities")) (void)apply_mail_auto_priority_rules();
            ImGui::SameLine();
            if (ImGui::SmallButton("Filter: High Only")) {
                set_mail_priority_filter(active_mail_priority_filter_ == MailPriorityFilter::HighOnly
                    ? MailPriorityFilter::All : MailPriorityFilter::HighOnly);
            }
            ImGui::Text("Unread Badges -> Inbox: %zu | Starred: %zu | Sent: %zu",
                        unread_mail_count(MailFolder::Inbox),
                        unread_mail_count(MailFolder::Starred),
                        unread_mail_count(MailFolder::Sent));
            const auto filtered = filtered_mail_messages();
            if (!filtered.empty()) {
                const size_t idx = std::min(selected_mail_idx_, filtered.size() - 1);
                const uint64_t msg_id = filtered[idx]->id;
                const auto& atts = mail_attachments_for(msg_id);
                if (!atts.empty()) {
                    ImGui::TextColored(ImVec4(0.38f, 0.78f, 0.98f, 1.0f),
                                       "Attachments (%zu): %s (%zu bytes)",
                                       atts.size(), atts[0].filename.c_str(), atts[0].bytes.size());
                    ImGui::SameLine();
                    if (ImGui::SmallButton("Extract First Attachment")) {
                        (void)extract_mail_attachment(msg_id, 0, atts[0].filename);
                    }
                }
            }
            ImGui::SetNextItemWidth(340.0f);
            if (ImGui::InputTextWithHint("##MailSearch", "Search subject, sender, or body...",
                                         mail_search_buf_.data(), mail_search_buf_.size())) {
                selected_mail_idx_ = 0;
            }
            ImGui::SameLine();
            if (ImGui::Button("Clear", ImVec2(64, 0))) {
                set_mail_search_query("");
            }
            ImGui::SameLine();
            if (ImGui::Button("Fetch IMAP", ImVec2(105, 0))) {
                fetch_imap_inbox();
            }
            ImGui::SameLine();
            if (ImGui::Button("Send SMTP", ImVec2(105, 0))) {
                send_smtp_draft();
            }
            ImGui::Separator();

            const auto msgs = filtered_mail_messages();
            ImGui::Columns(2, "MailSplitPane", true);
            for (size_t i = 0; i < msgs.size(); ++i) {
                std::string label = msgs[i]->from + " | " + msgs[i]->subject + "##msg" + std::to_string(i);
                if (ImGui::Selectable(label.c_str(), selected_mail_idx_ == i)) {
                    selected_mail_idx_ = i;
                }
            }
            ImGui::NextColumn();
            if (!msgs.empty()) {
                const size_t idx = std::min(selected_mail_idx_, msgs.size() - 1);
                ImGui::Text("From: %s", msgs[idx]->from.c_str());
                ImGui::Text("Subject: %s", msgs[idx]->subject.c_str());
                ImGui::Separator();
                const auto preview_lines = bos::mail::MailPreviewRenderer::render_body(msgs[idx]->from);
                for (const auto& line : preview_lines) {
                    if (line.kind == bos::mail::PreviewLineKind::Heading) {
                        ImGui::TextColored(ImVec4(0.45f, 0.85f, 1.0f, 1.0f), "%s", line.text.c_str());
                    } else if (line.kind == bos::mail::PreviewLineKind::Bullet) {
                        ImGui::BulletText("%s", line.text.c_str() + 4);
                    } else if (line.kind == bos::mail::PreviewLineKind::Quote) {
                        ImGui::TextDisabled("%s", line.text.c_str());
                    } else {
                        ImGui::TextWrapped("%s", line.text.c_str());
                    }
                }
            }
            ImGui::Columns(1);
        }

        ImGui::End();
#endif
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
                (void)drag_selected_element_to(static_cast<float>(ev.pointer_x), static_cast<float>(ev.pointer_y));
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
                    (void)select_slide_element_at(static_cast<float>(ev.pointer_x), static_cast<float>(ev.pointer_y));
                }
            } else if (active_app_ == ActiveApp::Mail && models_.mail_store) {
                const size_t msg_cnt = models_.mail_store->search("").size();
                if (auto row = TriadHitTester::hit_mail_row(ev.pointer_x, ev.pointer_y, msg_cnt)) {
                    selected_mail_idx_ = *row;
                }
            }
            return;
        }

        // Keyboard editing inside TriadOS framebuffer mode
        if (active_app_ == ActiveApp::Sheets) {
            std::string cur(formula_bar_buf_.data());
            if (ev.kind == TriadEventKind::CharInput && ev.ascii_char != 0) {
                cur.push_back(ev.ascii_char);
                copy_to_buf(formula_bar_buf_, cur);
            } else if (ev.kind == TriadEventKind::Backspace && !cur.empty()) {
                cur.pop_back();
                copy_to_buf(formula_bar_buf_, cur);
            } else if (ev.kind == TriadEventKind::Enter) {
                commit_formula_bar(cur);
            }
        } else if (active_app_ == ActiveApp::Word && models_.word_doc) {
            std::string cur = models_.word_doc->buffer().str();
            word_caret_pos_ = std::min(word_caret_pos_, cur.size());

            if (ev.kind == TriadEventKind::CursorLeft) {
                if (word_caret_pos_ > 0) --word_caret_pos_;
            } else if (ev.kind == TriadEventKind::CursorRight) {
                if (word_caret_pos_ < cur.size()) ++word_caret_pos_;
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
                models_.word_doc->history().push_and_execute(
                    std::make_unique<bos::core::DeleteTextCommand>(*models_.word_doc, word_caret_pos_ - 1, 1)
                );
                --word_caret_pos_;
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
                        std::array<char, 64> num_buf{};
                        std::snprintf(num_buf.data(), num_buf.size(), "%.4g", std::get<double>(val));
                        fb.draw_text(cx + 8, cy + 5, num_buf.data(), 0xFFFFFFFFU, 1);
                    } else if (std::holds_alternative<std::string>(val)) {
                        fb.draw_text(cx + 8, cy + 5, std::get<std::string>(val), 0xFFD1FAE5U, 1);
                    }
                }
            }
            if (has_active_chart_) {
                fb.render_sheet_chart(active_chart_spec_, compute_active_chart_points());
            }
        } else if (active_app_ == ActiveApp::Slides && models_.slide_deck && !models_.slide_deck->slides().empty()) {
            if (slide_date_visible_ && !slide_date_text_.empty()) {
                const auto d_sr = slide_stage_bounds();
                fb.draw_text(d_sr.x + 14, d_sr.y + d_sr.h - 20, slide_date_text_.substr(0, 20), 0xFF94A3B8U, 1);
            }
            if (slide_progress_bar_visible_ && models_.slide_deck && !models_.slide_deck->slides().empty()) {
                const auto p_sr = slide_stage_bounds();
                const int32_t bar_w = std::max<int32_t>(4, static_cast<int32_t>(static_cast<float>(p_sr.w - 4) * slide_progress_fraction()));
                fb.fill_rect(p_sr.x + 2, p_sr.y + p_sr.h - 6, p_sr.w - 4, 4, 0xFF1E293BU);
                fb.fill_rect(p_sr.x + 2, p_sr.y + p_sr.h - 6, bar_w, 4, slide_master_typo_.accent_argb);
            }
            if (slide_speaker_notes_visible_ && models_.slide_deck && !models_.slide_deck->slides().empty()) {
                const size_t si = std::min(active_slide_idx_, models_.slide_deck->slides().size() - 1);
                const auto nit = slide_speaker_notes_.find(si);
                const std::string notes = (nit != slide_speaker_notes_.end()) ? nit->second : std::string{};
                fb.fill_rect(68, 462, 664, 34, 0xFF020617U);
                fb.draw_text(78, 474, "NOTES: " + (notes.empty() ? std::string("(none)") : notes.substr(0, 64)), 0xFF38BDF8U, 1);
            }
            const auto sr = slide_stage_bounds();
            if (slide_frame_visible_) {
                fb.fill_rect(sr.x, sr.y, sr.w, 2, slide_master_typo_.accent_argb);
                fb.fill_rect(sr.x, sr.y + sr.h - 2, sr.w, 2, slide_master_typo_.accent_argb);
                fb.fill_rect(sr.x, sr.y, 2, sr.h, slide_master_typo_.accent_argb);
                fb.fill_rect(sr.x + sr.w - 2, sr.y, 2, sr.h, slide_master_typo_.accent_argb);
            }
            if (slide_grid_guides_visible_) {
                const int32_t cx = sr.x + sr.w / 2;
                const int32_t cy = sr.y + sr.h / 2;
                fb.fill_rect(sr.x + sr.w / 3, sr.y + 2, 1, sr.h - 4, 0xFF334155U);
                fb.fill_rect(sr.x + (2 * sr.w) / 3, sr.y + 2, 1, sr.h - 4, 0xFF334155U);
                fb.fill_rect(sr.x + 2, sr.y + sr.h / 3, sr.w - 4, 1, 0xFF334155U);
                fb.fill_rect(sr.x + 2, sr.y + (2 * sr.h) / 3, sr.w - 4, 1, 0xFF334155U);
                fb.fill_rect(cx, sr.y + 2, 1, sr.h - 4, 0xFF38BDF8U);
                fb.fill_rect(sr.x + 2, cy, sr.w - 4, 1, 0xFF38BDF8U);
            }
            if (!slide_watermark_.empty()) {
                fb.fill_rect(510, 120, 218, 22, 0xFF334155U);
                fb.fill_rect(511, 121, 216, 20, 0xFF1E293BU);
                fb.draw_text(518, 127, slide_watermark_.substr(0, 24), 0xFF64748BU, 1);
            }
            if (auto cit = exported_slide_charts_.find(active_slide_idx_); cit != exported_slide_charts_.end()) {
                const auto& sc = cit->second;
                const auto pal = slide_master_palette();
                const int32_t anim_dx = slide_animator_.compute_offset_x(1200);
                const int32_t vx = 140 + anim_dx;
                const int32_t vy = 165;
                const int32_t vw = 980;
                const int32_t vh = 360;
                fb.fill_rect(vx, vy, vw, vh, pal.header_bg_argb);
                fb.stroke_rect(vx, vy, vw, vh, pal.accent_argb);
                fb.draw_text(vx + 16, vy + 12, "VECTOR CHART: " + sc.title, pal.title_text_argb, 1);

                const size_t n = std::max<size_t>(1, sc.points.size());
                const int32_t slot_w = std::max<int32_t>(36, (vw - 60) / static_cast<int32_t>(n));
                for (size_t i = 0; i < sc.points.size(); ++i) {
                    const double norm = (sc.max_value > 0.0)
                        ? std::clamp(sc.points[i].value / sc.max_value, 0.0, 1.0)
                        : 0.0;
                    const int32_t bar_h = std::max<int32_t>(6, static_cast<int32_t>(norm * 240.0));
                    const int32_t bx = vx + 30 + static_cast<int32_t>(i) * slot_w;
                    const int32_t by = vy + vh - 36 - bar_h;
                    fb.fill_rect(bx, by, slot_w - 14, bar_h, pal.accent_argb);
                    fb.draw_text(bx, vy + vh - 24, sc.points[i].label, pal.body_text_argb, 1);
                }
            }
            {
                const auto theme_pal = slide_master_palette();
                const int32_t anim_dx = slide_animator_.compute_offset_x(1200);
                fb.fill_rect(28 + anim_dx, 72, 1224, 520, theme_pal.canvas_bg_argb);
                fb.fill_rect(28 + anim_dx, 72, 1224, 54, theme_pal.header_bg_argb);
                fb.stroke_rect(28 + anim_dx, 72, 1224, 520, theme_pal.border_argb);
                if (theme_pal.draw_blueprint_grid) {
                    for (int32_t gx = 60; gx < 1240; gx += 40) {
                        fb.fill_rect(gx + anim_dx, 126, 1, 464, 0xFF1E3A8AU);
                    }
                    for (int32_t gy = 150; gy < 580; gy += 40) {
                        fb.fill_rect(30 + anim_dx, gy, 1220, 1, 0xFF1E3A8AU);
                    }
                }
            }
            if (presenter_view_open_) {
                const int32_t py = static_cast<int32_t>(fb.height()) - 170;
                fb.fill_rect(28, py, static_cast<int32_t>(fb.width()) - 56, 140, 0xFF311042U);
                fb.stroke_rect(28, py, static_cast<int32_t>(fb.width()) - 56, 140, 0xFFC084FCU);
                fb.draw_text(40, py + 10, "PRESENTER VIEW | Timer: " + formatted_presenter_clock(), 0xFFF3E8FFU, 1);
                const std::string notes = active_slide_notes();
                fb.draw_text(40, py + 34, notes.empty() ? "(No speaker notes)" : notes, 0xFFE9D5FFU, 1);
            }
            const size_t idx = std::min(active_slide_idx_, models_.slide_deck->slides().size() - 1);
            const auto& slide = models_.slide_deck->slides()[idx];
            fb.draw_text(28, 64, slide.title, 0xFFFFFFFFU, 2);
            fb.fill_rect(980, 60, 80, 28, 0xFF334155U);
            fb.draw_text(1002, 66, "Prev", 0xFFFFFFFFU, 1);
            fb.fill_rect(1070, 60, 80, 28, 0xFF334155U);
            fb.draw_text(1092, 66, "Next", 0xFFFFFFFFU, 1);
            fb.render_slide_vectors(slide);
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
            if (const auto snz = mail_snooze_reminder(selected_mail_idx_); snz.has_value()) {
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
                const auto lines = bos::mail::MailPreviewRenderer::render_body(msgs[idx]->from);
                for (size_t l = 0; l < std::min<size_t>(lines.size(), 24); ++l) {
                    const uint32_t col = (lines[l].kind == bos::mail::PreviewLineKind::Heading)
                        ? 0xFF38BDF8U : 0xFFFEF3C7U;
                    fb.draw_text(616, 98 + static_cast<int32_t>(l) * 22, lines[l].text, col, 1);
                }
            }
        }
                        #if defined(BOS_HAS_IMGUI)
        if (pending_crash_recovery_) {
            ImGui::TextColored(ImVec4(0.98f, 0.75f, 0.14f, 1.0f),
                               "Crash Recovery: Unsaved .bos workspace snapshot detected!");
            ImGui::SameLine();
            if (ImGui::SmallButton("Restore Snapshot")) {
                (void)recover_from_crash_snapshot();
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Dismiss")) {
                finish_clean_session();
            }
            ImGui::Separator();
        }
#endif

#if defined(BOS_HAS_IMGUI)
        if (split_pane_enabled_) {
            ImGui::Text("Split Focus: %s", right_pane_focused_ ? "Right Pane" : "Left Pane");
            ImGui::SameLine();
            if (ImGui::SmallButton("Switch Pane Focus (Tab)")) {
                toggle_split_pane_focus();
            }
            ImGui::Separator();
        }
#endif
#if defined(BOS_HAS_IMGUI)
        if (command_palette_open_) {
            ImGui::SetNextItemWidth(340.0f);
            if (ImGui::InputTextWithHint("##CommandPaletteInput", "Type a command (Cmd+K)...",
                                         command_palette_buf_.data(), command_palette_buf_.size())) {
                refresh_command_palette();
            }
            ImGui::SameLine();
            if (ImGui::Button("Close##CmdPal", ImVec2(60, 0))) close_command_palette();
            for (size_t i = 0; i < filtered_palette_cmds_.size(); ++i) {
                const auto& cmd = filtered_palette_cmds_[i];
                std::string lbl = "[" + cmd.category + "] " + cmd.title + "##cp" + std::to_string(i);
                if (ImGui::Selectable(lbl.c_str())) {
                    (void)execute_palette_command(cmd.id);
                    break;
                }
            }
            ImGui::Separator();
        }
#endif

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

    int run_interactive_gpu_loop(bool launch_window) {
        if (!launch_window) return 0;

#if defined(__TRIADOS__)
        return run_triados_compositor_loop();
#elif defined(BOS_HAS_SDL2)
        if (SDL_Init(SDL_INIT_VIDEO) != 0) {
            std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
            return 1;
        }

        SDL_SetHint(SDL_HINT_RENDER_DRIVER, "metal");
        SDL_Window* window = SDL_CreateWindow(
            "BriansOfficeSuite v1.2.0 [Word | Sheets | Slides | Mail]",
            SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
            1280, 800,
            SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI
        );

        if (!window) {
            SDL_Quit();
            return 1;
        }

        SDL_Renderer* renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
        bool running = true;
        SDL_Event event;

        while (running) {
            while (SDL_PollEvent(&event)) {
                if (event.type == SDL_QUIT) running = false;
                if (event.type == SDL_KEYDOWN) {
                    switch (event.key.keysym.sym) {
                        case SDLK_1: switch_workspace(ActiveApp::Word); break;
                        case SDLK_2: switch_workspace(ActiveApp::Sheets); break;
                        case SDLK_3: switch_workspace(ActiveApp::Slides); break;
                        case SDLK_4: switch_workspace(ActiveApp::Mail); break;
                        case SDLK_RIGHT:
                            if (active_app_ == ActiveApp::Sheets) { move_sheet_selection(1, 0); break; }
                            if (models_.slide_deck && active_slide_idx_ + 1 < models_.slide_deck->slides().size()) {
                                select_slide(active_slide_idx_ + 1);
                            }
                            break;
                        case SDLK_LEFT:
                            if (active_app_ == ActiveApp::Sheets) { move_sheet_selection(-1, 0); break; }
                            if (active_slide_idx_ > 0) select_slide(active_slide_idx_ - 1);
                            break;
                        case SDLK_f:
                            if ((event.key.keysym.mod & (KMOD_GUI | KMOD_CTRL)) != 0) open_find_replace(false);
                            break;
                        case SDLK_h:
                            if ((event.key.keysym.mod & (KMOD_GUI | KMOD_CTRL)) != 0) open_find_replace(true);
                            break;
                        case SDLK_c:
                            if ((event.key.keysym.mod & (KMOD_GUI | KMOD_CTRL)) != 0) copy_active_selection_to_clipboard();
                            break;
                        case SDLK_v:
                            if ((event.key.keysym.mod & (KMOD_GUI | KMOD_CTRL)) != 0) paste_clipboard_into_active();
                            break;
                        case SDLK_s:
                            if ((event.key.keysym.mod & (KMOD_GUI | KMOD_CTRL)) != 0) save_workspace_bos();
                            break;
                        case SDLK_o:
                            if ((event.key.keysym.mod & (KMOD_GUI | KMOD_CTRL)) != 0) open_workspace_bos();
                            break;
                        case SDLK_UP:
                            if (active_app_ == ActiveApp::Sheets) move_sheet_selection(0, -1);
                            break;
                        case SDLK_DOWN:
                            if (active_app_ == ActiveApp::Sheets) move_sheet_selection(0, 1);
                            break;
                        case SDLK_RETURN:
                        case SDLK_KP_ENTER:
                            if (active_app_ == ActiveApp::Sheets) (void)commit_formula_bar_and_advance();
                            break;
                        case SDLK_EQUALS:
                            if (active_app_ == ActiveApp::Sheets && (event.key.keysym.mod & KMOD_ALT) != 0) {
                                (void)trigger_auto_sum();
                            }
                            break;
                        case SDLK_PAGEDOWN:
                            if (active_app_ == ActiveApp::Sheets) scroll_sheet_viewport(0, 10);
                            break;
                        case SDLK_PAGEUP:
                            if (active_app_ == ActiveApp::Sheets) scroll_sheet_viewport(0, -10);
                            break;
                        case SDLK_k:
                            if ((event.key.keysym.mod & (KMOD_GUI | KMOD_CTRL)) != 0) {
                                if (command_palette_open_) close_command_palette();
                                else open_command_palette();
                            }
                            break;
                        case SDLK_TAB:
                            if (split_pane_enabled_ && !command_palette_open_ && !global_search_open_) {
                                toggle_split_pane_focus();
                            }
                            break;
                        case SDLK_ESCAPE: running = false; break;
                        default: break;
                    }
                }
            }

            render_imgui_panels();

            if (renderer) {
                switch (active_app_) {
                    case ActiveApp::Word:   SDL_SetRenderDrawColor(renderer, 18, 24, 38, 255); break;
                    case ActiveApp::Sheets: SDL_SetRenderDrawColor(renderer, 16, 36, 28, 255); break;
                    case ActiveApp::Slides: SDL_SetRenderDrawColor(renderer, 36, 20, 38, 255); break;
                    case ActiveApp::Mail:   SDL_SetRenderDrawColor(renderer, 34, 28, 18, 255); break;
                }
                SDL_RenderClear(renderer);

                if (active_app_ == ActiveApp::Slides) {
                    render_slide_gpu_primitives(renderer);
                }

                SDL_RenderPresent(renderer);
            }
        }

        if (renderer) SDL_DestroyRenderer(renderer);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 0;
#else
        std::cout << "[GPU Shell] SDL2 headers not linked; running in headless verification mode.\n";
        return 0;
#endif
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
        return {};
    }

    [[nodiscard]] static std::string make_sheet_cell_key(size_t sheet_idx, uint32_t col, size_t row) {
        return std::to_string(sheet_idx) + ":" + std::to_string(col) + ":" + std::to_string(row);
    }

    void recalculate_cross_sheet_cascade() {
        sync_live_charts();
        for (size_t pass = 0; pass < 4; ++pass) {
            bool any_changed = false;
            for (const auto& [cell_key, formula_expr] : workbook_formulas_) {
                const size_t c1 = cell_key.find(':');
                const size_t c2 = cell_key.find(':', c1 + 1);
                if (c1 == std::string::npos || c2 == std::string::npos) continue;

                const size_t s_idx = static_cast<size_t>(std::stoull(cell_key.substr(0, c1)));
                const uint32_t col = static_cast<uint32_t>(std::stoul(cell_key.substr(c1 + 1, c2 - c1 - 1)));
                const size_t row = static_cast<size_t>(std::stoull(cell_key.substr(c2 + 1)));
                if (s_idx >= workbook_.sheet_count()) continue;

                const size_t prev_active = workbook_.active_index();
                workbook_.select_sheet(s_idx);
                auto old_cell = workbook_.active_sheet().store.get_cell(col, row);
                const double old_val = std::holds_alternative<double>(old_cell) ? std::get<double>(old_cell) : 0.0;
                if (formula_expr.find('!') != std::string::npos) {
                    (void)bos::sheets::CrossSheetEvaluator::evaluate_in_workbook(workbook_, s_idx, col, row, formula_expr);
                } else {
                    (void)bos::sheets::FormulaEvaluator::evaluate_into_cell(workbook_.active_sheet().store, col, row, formula_expr);
                }
                auto new_cell = workbook_.active_sheet().store.get_cell(col, row);
                const double new_val = std::holds_alternative<double>(new_cell) ? std::get<double>(new_cell) : 0.0;
                if (!std::holds_alternative<double>(old_cell) || std::abs(new_val - old_val) > 1e-9) {
                    any_changed = true;
                }
                workbook_.select_sheet(prev_active);
            }
            if (!any_changed) break;
        }
        if (models_.sheet_store && workbook_.active_index() < workbook_.sheet_count()) {
            models_.sheet_store = &workbook_.active_sheet().store;
        }
        sync_formula_bar_from_selection();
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
        const size_t n = std::min(src.size(), N - 1);
        std::copy_n(src.data(), n, dst.data());
    }

    [[nodiscard]] static uint64_t pack_coord(uint32_t col, size_t row) noexcept {
        return (static_cast<uint64_t>(col) << 32) ^ static_cast<uint64_t>(row);
    }

    void sync_word_buffer_from_model() {
        word_editor_buf_.fill('\0');
        if (!models_.word_doc) return;
        copy_to_buf(word_editor_buf_, models_.word_doc->buffer().str());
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
        const uint64_t key = pack_coord(selected_col_, selected_row_);
        auto fit = raw_formulas_.find(key);
        if (fit != raw_formulas_.end()) {
            copy_to_buf(formula_bar_buf_, fit->second);
            return;
        }
        if (!models_.sheet_store) return;
        auto val = models_.sheet_store->get_cell(selected_col_, selected_row_);
        if (std::holds_alternative<double>(val)) {
            std::snprintf(formula_bar_buf_.data(), formula_bar_buf_.size(), "%.10g", std::get<double>(val));
        } else if (std::holds_alternative<std::string>(val)) {
            copy_to_buf(formula_bar_buf_, std::get<std::string>(val));
        }
    }

#if defined(BOS_HAS_SDL2)
    void render_slide_gpu_primitives(SDL_Renderer* renderer) const {
        if (!models_.slide_deck || models_.slide_deck->slides().empty()) return;
        const size_t idx = std::min(active_slide_idx_, models_.slide_deck->slides().size() - 1);
        const auto& slide = models_.slide_deck->slides()[idx];

        for (const auto& el : slide.elements) {
            if (el.kind == bos::slides::ElementKind::VectorRect || el.kind == bos::slides::ElementKind::TextBox) {
                SDL_FRect box{el.position.x, el.position.y, el.size.x, el.size.y};
                SDL_SetRenderDrawColor(renderer, 48, 62, 92, 255);
                SDL_RenderFillRectF(renderer, &box);
                SDL_SetRenderDrawColor(renderer, 110, 180, 255, 255);
                SDL_RenderDrawRectF(renderer, &box);
            }
        }

        const auto diagrams = build_active_slide_diagrams();
        for (const auto& scene : diagrams) {
            SDL_SetRenderDrawColor(renderer, 0, 229, 255, 255);
            for (const auto& edge : scene.edges) {
                SDL_RenderDrawLineF(renderer, edge.start_pt.x, edge.start_pt.y, edge.end_pt.x, edge.end_pt.y);

                const float dx = edge.end_pt.x - edge.start_pt.x;
                const float dy = edge.end_pt.y - edge.start_pt.y;
                const float len = std::hypot(dx, dy);
                if (len > 1.0f) {
                    const float ux = dx / len;
                    const float uy = dy / len;
                    const float arrow_sz = 9.0f;
                    const float left_x  = edge.end_pt.x - arrow_sz * (ux - 0.45f * uy);
                    const float left_y  = edge.end_pt.y - arrow_sz * (uy + 0.45f * ux);
                    const float right_x = edge.end_pt.x - arrow_sz * (ux + 0.45f * uy);
                    const float right_y = edge.end_pt.y - arrow_sz * (uy - 0.45f * ux);
                    SDL_RenderDrawLineF(renderer, edge.end_pt.x, edge.end_pt.y, left_x, left_y);
                    SDL_RenderDrawLineF(renderer, edge.end_pt.x, edge.end_pt.y, right_x, right_y);
                }
            }

            for (const auto& node : scene.nodes) {
                SDL_FRect rect{node.position.x, node.position.y, node.size.x, node.size.y};
                SDL_SetRenderDrawColor(renderer, 26, 44, 68, 255);
                SDL_RenderFillRectF(renderer, &rect);
                SDL_SetRenderDrawColor(renderer, 0, 229, 255, 255);
                SDL_RenderDrawRectF(renderer, &rect);
            }
        }
    }
#endif

    ActiveApp active_app_{ActiveApp::Word};
    TriadOSWindowBackend triados_backend_;
    std::vector<DockPanel> panels_;
    WorkspaceModels models_{};
    std::array<char, 512> formula_bar_buf_{};
    std::array<char, 16384> word_editor_buf_{};
    std::array<char, 256> slide_title_buf_{};
    std::array<char, 1024> mermaid_editor_buf_{};
    std::array<char, 128> mail_from_buf_{};
    std::array<char, 128> mail_to_buf_{};
    std::array<char, 256> mail_subj_buf_{};
    std::array<char, 8192> mail_body_buf_{};
    std::array<char, 128> imap_host_buf_{};
    std::array<char, 128> smtp_host_buf_{};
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
    std::array<char, 128> mail_status_buf_{};
    uint16_t imap_port_{993};
    uint16_t smtp_port_{465};
    bool compose_mode_{false};
    std::unordered_map<uint64_t, std::string> raw_formulas_;
    uint32_t selected_col_{0};
    size_t selected_row_{0};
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

private:
    bool presenter_view_open_{false};
    bool presenter_timer_running_{false};
    uint64_t presenter_elapsed_ms_{0};
    std::chrono::steady_clock::time_point presenter_timer_start_{};
    std::unordered_map<size_t, std::string> slide_speaker_notes_;
    std::array<char, 1024> slide_notes_buf_{};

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
    std::array<char, 256> mail_cc_buf_{};
    std::array<char, 256> mail_bcc_buf_{};
    std::unordered_map<size_t, MailCcBccRecord> mail_cc_bcc_map_;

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
    std::string slide_date_text_{"2026-12-27"};
    std::array<char, 64> slide_date_buf_{'2','0','2','6','-','1','2','-','2','7','\0'};
};

} // namespace bos::ui
