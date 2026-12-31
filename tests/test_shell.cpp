#include "WorkspaceShell.hpp"
#include "check.hpp"
using namespace bos::ui;
using bos::sheets::CellValue;

namespace {
struct App {
    bos::word::WordDocument word;
    bos::sheets::BriansDBDriver sql;
    bos::slides::SlideDeckDocument deck;
    bos::mail::MailStoreDocument mail;
    std::unique_ptr<WorkspaceShell> owned{std::make_unique<WorkspaceShell>(temp_file("dict.txt"))}; // Too large for the stack
    WorkspaceShell& shell{*owned};
    App() {
        shell.bind_models({&word, nullptr, &sql, &deck, &mail});
        shell.set_export_directory(temp_file(""));
    }
    void put(uint32_t c, size_t r, const std::string& text) { shell.select_sheet_cell(c, r); (void)shell.commit_formula_bar(text); }
    CellValue at(uint32_t c, size_t r) { return shell.workbook().active_sheet().store.get_cell(c, r); }
    size_t add_mail(const std::string& from, const std::string& subject, const std::string& body, uint64_t when = 0) {
        bos::mail::MailMessage m;
        m.message_id = "<" + std::to_string(mail.message_count()) + "@t>";
        m.from = from; m.to = "me@home.org"; m.subject = subject; m.body_plain = body; m.timestamp_unix_ms = when;
        mail.add_message(m);
        return mail.message_count() - 1;
    }
};
CellValue text(const char* s) { return std::string(s); }
} // namespace

TEST(formulas_stay_live_and_are_saved) {
    App a;
    a.shell.switch_workspace(ActiveApp::Sheets);
    a.put(0, 0, "5");
    a.put(0, 1, "=IF(A1>10,\"big\",\"small\")");
    a.put(0, 2, "=A1*2+1");
    CHECK(a.at(0, 1) == text("small"));
    a.put(0, 0, "20");
    CHECK(a.at(0, 1) == text("big") && a.at(0, 2) == CellValue(41.0));
    const auto f = temp_file("live.bos").string();
    CHECK(a.shell.save_workspace_bos(f));
    App b;
    CHECK(b.shell.open_workspace_bos(f)); // From Word: switches by itself
    CHECK(b.shell.active_workspace() == ActiveApp::Sheets);
    b.put(0, 0, "1");
    CHECK(b.at(0, 1) == text("small") && b.at(0, 2) == CellValue(3.0));
    CHECK_EQ(b.shell.cell_edit_text(0, 0, 2), "=A1*2+1");
}

TEST(cell_input) {
    App a;
    a.put(0, 0, "12%"); a.put(1, 0, "$1,234.50"); a.put(2, 0, "'007"); a.put(3, 0, "true"); a.put(4, 0, "1,2,3"); a.put(5, 0, "0123");
    CHECK(a.at(0, 0) == CellValue(0.12) && a.at(1, 0) == CellValue(1234.5));
    CHECK_EQ(a.shell.format_sheet_cell_display(0, 1, 0), "$1,234.50");
    CHECK_EQ(a.shell.format_sheet_cell_display(0, 0, 0), "12%");
    CHECK(a.at(2, 0) == text("007") && a.at(3, 0) == text("TRUE") && a.at(4, 0) == text("1,2,3") && a.at(5, 0) == text("0123"));
    a.put(6, 0, "-1,234,567.5"); a.put(7, 0, "1,23"); a.put(8, 0, "1,234.5,6");
    CHECK(a.at(6, 0) == CellValue(-1234567.5) && a.at(7, 0) == text("1,23") && a.at(8, 0) == text("1,234.5,6"));
    a.shell.select_sheet_cell(0, 5);
    CHECK(!a.shell.commit_formula_bar("=1+"));
}

TEST(sheet_undo_redo) {
    App a;
    a.shell.switch_workspace(ActiveApp::Sheets);
    a.put(0, 0, "1"); a.put(1, 0, "=A1+1"); a.put(0, 0, "5");
    CHECK(a.at(1, 0) == CellValue(6.0));
    CHECK(a.shell.undo());
    CHECK(a.at(1, 0) == CellValue(2.0));
    CHECK(a.shell.undo());
    CHECK(a.at(1, 0) == CellValue{});
    CHECK(a.shell.redo() && a.shell.redo());
    CHECK(a.at(1, 0) == CellValue(6.0));
    CHECK(!a.shell.redo());
}

TEST(sorting_moves_formulas_and_far_cells) {
    App a;
    a.put(0, 0, "n"); a.put(1, 0, "double");
    const char* v[] = {"30", "10", "20"};
    for (size_t i = 0; i < 3; ++i) { a.put(0, i + 1, v[i]); a.put(1, i + 1, "=A" + std::to_string(i + 2) + "*2"); }
    a.put(90, 2, "wide");
    a.shell.select_sheet_cell(0, 1);
    CHECK(a.shell.sort_active_column(true));
    CHECK(a.at(0, 1) == CellValue(10.0) && a.at(1, 1) == CellValue(20.0) && a.at(1, 3) == CellValue(60.0));
    CHECK(a.at(90, 1) == text("wide"));
    CHECK_EQ(a.shell.cell_edit_text(0, 1, 1), "=A2*2");
    CHECK(a.shell.sheet_undo());
    CHECK(a.at(0, 1) == CellValue(30.0) && a.at(90, 2) == text("wide"));
}

TEST(copy_paste_and_fill) {
    std::string board;
    bos::core::SystemClipboard::copy_hook = [&](const std::string& t) { board = t; return true; };
    bos::core::SystemClipboard::paste_hook = [&] { return board; };
    App a;
    a.shell.switch_workspace(ActiveApp::Sheets);
    a.put(0, 0, "1"); a.put(0, 1, "2"); a.put(1, 0, "=A1*10"); a.put(1, 1, "=A2*10");
    a.shell.select_sheet_range(0, 0, 1, 1);
    CHECK(a.shell.copy_active_selection_to_clipboard());
    CHECK_EQ(board, "1\t10\n2\t20");
    a.shell.select_sheet_cell(3, 4);
    CHECK(a.shell.paste_clipboard_into_active());
    CHECK_EQ(a.shell.cell_edit_text(0, 4, 5), "=D6*10");
    board = "x\t=1+1\r\n3\t\"a\tb\"\r\n"; // From another program
    a.shell.select_sheet_cell(6, 0);
    CHECK(a.shell.paste_clipboard_into_active());
    CHECK(a.at(6, 0) == text("x") && a.at(7, 0) == CellValue(2.0) && a.at(7, 1) == text("a\tb"));
    a.shell.select_sheet_range(1, 0, 1, 3);
    CHECK(a.shell.fill_selection(true));
    CHECK_EQ(a.shell.cell_edit_text(0, 1, 3), "=A4*10");
    bos::core::SystemClipboard::copy_hook = nullptr;
    bos::core::SystemClipboard::paste_hook = nullptr;
}

TEST(tabs_keep_their_own_formulas) {
    App a;
    a.put(0, 0, "=1+1");
    (void)a.shell.add_sheet_tab("Second");
    a.shell.select_sheet_cell(0, 0);
    CHECK_EQ(a.shell.cell_edit_text(1, 0, 0), "");
    a.put(0, 0, "=Sheet1!A1*5");
    CHECK(a.at(0, 0) == CellValue(10.0));
    CHECK(a.shell.rename_sheet_tab(0, "First one"));
    CHECK_EQ(a.shell.cell_edit_text(1, 0, 0), "='First one'!A1*5");
    CHECK(a.at(0, 0) == CellValue(10.0));
    CHECK(!a.shell.rename_sheet_tab(0, "SECOND"));
}

TEST(find_replace_pivot_autosum) {
    App a;
    a.shell.switch_workspace(ActiveApp::Sheets);
    a.put(0, 0, "kind"); a.put(1, 0, "n");
    const std::pair<const char*, const char*> rows[] = {{"b", "1"}, {"a", "2"}, {"b", "3"}};
    for (size_t i = 0; i < 3; ++i) { a.put(0, i + 1, rows[i].first); a.put(1, i + 1, rows[i].second); }
    bos::sheets::PivotSpec p;
    p.src_max_col = 1; p.src_max_row = 3;
    CHECK_EQ(a.shell.generate_pivot_table(p), size_t{2});
    CHECK(a.at(3, 2) == text("b") && a.at(4, 2) == CellValue(4.0));
    a.shell.select_sheet_cell(1, 4);
    CHECK(a.shell.trigger_auto_sum());
    CHECK(a.at(1, 4) == CellValue(6.0));
    a.put(40, 300, "needle");
    a.shell.set_find_replace_terms("needle", "thread");
    a.shell.select_sheet_cell(0, 0);
    CHECK(a.shell.find_next_match());
    CHECK_EQ(a.shell.selected_cell_label(), "AO301");
    CHECK_EQ(a.shell.replace_all_matches(), size_t{1});
    CHECK(a.at(40, 300) == text("thread"));
}

TEST(word_edits_are_single_undo_steps) {
    App a;
    a.shell.commit_word_editor_text("one two one");
    a.shell.commit_word_editor_text("one two one!");
    CHECK_EQ(a.shell.replace_all_word_occurrences("one", "1"), size_t{2});
    CHECK_EQ(a.word.buffer().str(), "1 two 1!");
    CHECK(a.shell.word_undo());
    CHECK_EQ(a.word.buffer().str(), "one two one!");
    CHECK(a.shell.word_undo());
    CHECK_EQ(a.word.buffer().str(), "one two one");
    CHECK(a.shell.word_redo());
    const std::string big(100000, 'x'); // Longer than the old 16 KB editor buffer
    a.shell.commit_word_editor_text(big);
    CHECK_EQ(a.word.buffer().str().size(), big.size());
}

TEST(spelling) {
    App a;
    a.word.buffer() = bos::word::PieceTable("The quick zebra doesn't recieve caf\xC3\xA9 yesterday");
    const auto bad = a.shell.check_word_spelling();
    CHECK_EQ(bad.size(), size_t{1});
    CHECK_EQ(bad[0].word, "recieve");
    const auto sug = bos::core::SpellChecker().suggest("recieve", 5);
    CHECK(std::find(sug.begin(), sug.end(), "receive") != sug.end());
    a.shell.add_word_to_custom_dictionary("recieve");
    CHECK(a.shell.check_word_spelling().empty());
}

TEST(slides_keep_everything) {
    App a;
    a.shell.switch_workspace(ActiveApp::Slides);
    (void)a.shell.add_new_slide("One");
    (void)a.shell.add_new_slide("Two", "graph TD\nA-->B");
    a.shell.set_active_slide_notes("remember");
    a.shell.set_slide_gradient_preset(WorkspaceShell::SlideGradientPreset::SunsetHorizon);
    a.shell.set_slide_transition(1, bos::slides::TransitionEffect::Zoom, 700);
    a.shell.set_slide_master_theme(bos::slides::SlideThemeKind::Blueprint);
    a.shell.set_slide_footer_text("Foot");
    a.shell.set_slide_aspect_ratio(WorkspaceShell::SlideAspectRatio::Classic4x3);
    CHECK(a.shell.move_active_slide_up());
    CHECK_EQ(a.shell.active_slide_notes(), "remember");
    const auto f = temp_file("deck.bos").string();
    CHECK(a.shell.save_workspace_bos(f));
    App b;
    CHECK(b.shell.open_workspace_bos(f));
    CHECK_EQ(b.deck.slides()[0].title, "Two");
    CHECK_EQ(b.shell.active_slide_notes(), "remember");
    CHECK(b.shell.slide_background_style().gradient == WorkspaceShell::SlideGradientPreset::SunsetHorizon);
    CHECK_EQ(b.shell.get_slide_transition(0).duration_ms, 700U);
    CHECK(b.shell.slide_master_theme() == bos::slides::SlideThemeKind::Blueprint);
    CHECK_EQ(b.shell.slide_footer_text(), "Foot");
    CHECK_EQ(b.shell.slide_styles()[0].width, 960.0f);
    CHECK(b.shell.delete_active_slide());
    CHECK_EQ(b.shell.active_slide_notes(), "");
    CHECK(b.shell.undo());
    CHECK_EQ(b.deck.slides().size(), size_t{2});
    CHECK_EQ(b.shell.active_slide_notes(), "remember");
}

TEST(two_column_layout_has_two_columns) {
    App a;
    (void)a.shell.add_new_slide("x");
    CHECK(a.shell.apply_slide_layout_template(WorkspaceShell::SlideLayoutKind::TwoColumn));
    const auto& e = a.deck.slides()[0].elements;
    CHECK(e[0].position.x + e[0].size.x <= e[1].position.x && e[1].position.x + e[1].size.x <= 1280);
}

TEST(chart_reaches_the_slide_and_the_pdf) {
    App a;
    a.put(0, 0, "Q1, north"); a.put(1, 0, "10"); a.put(0, 1, "Q2"); a.put(1, 1, "30");
    a.shell.bind_live_chart("Sales", bos::sheets::LiveChartKind::Bar, 0, 1, 0, 1);
    CHECK(a.shell.export_live_chart_to_slide());
    const auto c = bos::slides::SlideScene::parse_chart(a.deck.slides()[0].elements[0].content);
    CHECK(c && c->points.size() == 2 && c->points[1].second == 30);
    const auto f = temp_file("chart.pdf");
    CHECK(a.shell.export_slides_to_pdf(f));
    std::ifstream in(f, std::ios::binary);
    const std::string pdf((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    CHECK(pdf.find("(Sales)") != std::string::npos && pdf.find("(Q2)") != std::string::npos);
    CHECK(a.shell.render_slides_html5().find(">Sales</text>") != std::string::npos);
}

TEST(mail_flags_belong_to_the_message_not_the_list_position) {
    App a;
    a.shell.set_mail_account({"me@home.org", "", 993, "", 465, "", "", false, ""});
    const size_t first = a.add_mail("ann@x.org", "Budget", "numbers", 1000);
    const size_t second = a.add_mail("bob@y.org", "Lunch", "pizza", 2000);
    CHECK_EQ(a.shell.filtered_mail_messages()[0]->subject, "Lunch"); // Newest first
    a.shell.set_mail_starred(second, true);
    a.shell.set_mail_search_query("budget");
    CHECK_EQ(a.shell.filtered_mail_messages().size(), size_t{1});
    CHECK_EQ(a.shell.selected_mail_store_index().value(), first);
    a.shell.set_mail_folder(WorkspaceShell::MailFolder::Starred);
    CHECK_EQ(a.shell.filtered_mail_messages().size(), size_t{0}); // Budget is not starred
    a.shell.set_mail_search_query("");
    CHECK_EQ(a.shell.filtered_mail_messages()[0]->subject, "Lunch");
    a.shell.toggle_mail_archived(first);
    a.shell.set_mail_folder(WorkspaceShell::MailFolder::Archive);
    CHECK_EQ(a.shell.filtered_mail_messages()[0]->subject, "Budget");
    a.shell.set_mail_folder(WorkspaceShell::MailFolder::Inbox);
    CHECK_EQ(a.shell.filtered_mail_messages().size(), size_t{1});
    CHECK_EQ(a.shell.unread_mail_count(WorkspaceShell::MailFolder::Inbox), size_t{1});
    a.shell.set_mail_sender_domain_filter("x.org");
    CHECK_EQ(a.shell.filtered_mail_messages().size(), size_t{0});
    // The preview shows the message, not the sender
    a.shell.clear_mail_sender_domain_filter();
    CHECK_EQ(a.shell.render_selected_mail_preview()[0].text, "pizza");
}

TEST(mail_compose_reply_and_store) {
    App a;
    a.shell.set_mail_account({"me@home.org", "", 993, "", 465, "", "", false, ""});
    (void)a.add_mail("Ann <ann@x.org>", "Plan", "first\nsecond", 1000);
    a.shell.set_mail_signature("Brian");
    CHECK(a.shell.reply_to_selected_mail());
    a.shell.set_mail_cc_bcc("c@x.org", "hidden@x.org");
    CHECK(a.shell.send_composed_mail());
    const auto& sent = a.mail.messages().back();
    CHECK_EQ(sent.subject, "Re: Plan");
    CHECK_EQ(sent.in_reply_to, "<0@t>");
    CHECK_EQ(sent.thread_id, "<0@t>");
    CHECK(sent.body_plain.find("> first\n> second") != std::string::npos && sent.body_plain.find("Brian") != std::string::npos);
    CHECK(sent.body_plain.find("hidden") == std::string::npos);
    CHECK_EQ(sent.bcc, "hidden@x.org");
    a.shell.set_mail_folder(WorkspaceShell::MailFolder::Sent);
    CHECK_EQ(a.shell.filtered_mail_messages().size(), size_t{1});
    a.shell.set_mail_compose_fields("x@x.org", "Later", "draft body");
    (void)a.shell.save_mail_draft();
    a.shell.set_mail_priority(0, WorkspaceShell::MailPriority::High);
    a.shell.snooze_mail_message(0);
    a.shell.switch_workspace(ActiveApp::Mail);
    const auto f = temp_file("mail.bos").string();
    CHECK(a.shell.save_workspace_bos(f));
    App b;
    CHECK(b.shell.open_workspace_bos(f));
    CHECK(b.shell.mail_priority(0) == WorkspaceShell::MailPriority::High);
    CHECK(b.shell.mail_snooze_reminder(0).has_value());
    CHECK_EQ(b.shell.mail_drafts().size(), size_t{1});
    CHECK_EQ(b.shell.mail_signature(), "Brian");
}

TEST(html_only_mail_can_be_searched_and_answered) {
    App a;
    bos::mail::MailMessage m;
    m.message_id = "<h@t>"; m.from = "z@x.org"; m.subject = "s"; m.body_html = "<p>Bring <b>bread</b> &amp; cheese</p>";
    a.mail.add_message(m);
    a.shell.set_mail_search_query("bread & cheese");
    CHECK_EQ(a.shell.filtered_mail_messages().size(), size_t{1});
    CHECK_EQ(a.shell.selected_mail_stats().word_count, size_t{4});
    CHECK(a.shell.reply_to_selected_mail());
    CHECK(a.shell.composed_message()->body_plain.find("> Bring bread & cheese") != std::string::npos);
}

TEST(a_chart_does_not_cover_other_content) {
    App a;
    a.put(0, 0, "x"); a.put(1, 0, "1");
    (void)a.shell.add_new_slide("Text");
    (void)a.shell.add_text_element("keep me visible");
    a.shell.bind_live_chart("C", bos::sheets::LiveChartKind::Bar, 0, 1, 0, 0);
    CHECK(a.shell.export_live_chart_to_slide());
    CHECK_EQ(a.deck.slides().size(), size_t{2});
    CHECK_EQ(a.deck.slides()[0].elements.size(), size_t{1});
    CHECK_EQ(a.deck.slides()[1].elements.size(), size_t{1});
}

TEST(crash_recovery) {
    const auto dir = temp_file("recovery");
    {
        App a;
        a.shell.set_recovery_directory(dir);
        a.word.buffer() = bos::word::PieceTable("unsaved words");
        a.put(0, 0, "4");
        (void)a.shell.add_sheet_tab("Tab2");
        a.put(0, 0, "=Sheet1!A1*2");
        CHECK(a.shell.write_autosave_snapshot());
    } // Ends without finish_clean_session()
    App b;
    b.shell.set_recovery_directory(dir);
    CHECK(b.shell.has_pending_crash_recovery());
    CHECK(!b.shell.write_autosave_snapshot()); // Must not overwrite what can still be restored
    CHECK(b.shell.recover_from_crash_snapshot());
    CHECK_EQ(b.word.buffer().str(), "unsaved words");
    CHECK_EQ(b.shell.workbook().sheet_count(), size_t{2});
    CHECK_EQ(b.shell.cell_edit_text(1, 0, 0), "=Sheet1!A1*2");
    b.shell.finish_clean_session();
    App c;
    c.shell.set_recovery_directory(dir);
    CHECK(!c.shell.has_pending_crash_recovery());
}

TEST(encrypted_mail_recovery_asks_for_the_password) {
    if (!bos::core::CryptoBox::available()) return;
    const auto dir = temp_file("recovery2");
    {
        App a;
        a.shell.set_recovery_directory(dir);
        a.shell.set_mail_encryption_password("pw");
        (void)a.add_mail("z@x.org", "private", "b");
        CHECK(a.shell.write_autosave_snapshot());
    }
    App b;
    b.shell.set_recovery_directory(dir);
    CHECK(b.shell.recovery_password_missing("") && b.shell.recovery_password_missing("no") && !b.shell.recovery_password_missing("pw"));
    b.shell.set_mail_encryption_password("pw");
    CHECK(b.shell.recover_from_crash_snapshot());
    CHECK_EQ(b.mail.message_count(), size_t{1});
}

TEST(global_search_jumps_to_the_right_place) {
    App a;
    a.shell.set_mail_account({"me@home.org", "", 993, "", 465, "", "", false, ""});
    a.word.buffer() = bos::word::PieceTable("about zebras");
    a.put(3, 500, "zebra");
    (void)a.shell.add_new_slide("Zebra slide");
    (void)a.add_mail("z@x.org", "other", "none", 5);
    const size_t m = a.add_mail("z@x.org", "zebra mail", "stripes", 1);
    a.shell.toggle_mail_archived(m);
    const auto hits = a.shell.search_all_apps("zebra");
    CHECK_EQ(hits.size(), size_t{4});
    for (const auto& h : hits) {
        a.shell.jump_to_global_hit(h);
        if (h.app == ActiveApp::Sheets) CHECK_EQ(a.shell.selected_cell_label(), "D501");
        if (h.app == ActiveApp::Mail) CHECK_EQ(a.shell.selected_mail()->subject, "zebra mail");
    }
}

TEST(every_palette_command_exists) {
    App a;
    a.word.buffer() = bos::word::PieceTable("# T\n\ntext");
    (void)a.add_mail("z@x.org", "s", "b");
    (void)a.shell.add_new_slide("s");
    (void)a.shell.add_new_slide("t");
    (void)a.shell.add_new_slide("u");
    a.put(0, 0, "x"); a.put(1, 0, "1"); a.put(0, 1, "y"); a.put(1, 1, "2");
    a.shell.bind_live_chart("c", bos::sheets::LiveChartKind::Pie, 0, 1, 0, 1);
    for (const auto& c : a.shell.all_palette_commands()) {
        if (c.id == "file.open" || c.id == "file.save") continue; // Would show a dialog
        if (c.id.starts_with("edit.")) continue;
        a.shell.select_slide(1);
        a.shell.select_sheet_cell(1, 2);
        a.shell.select_sheet_cell(1, 2);
        const bool ok = a.shell.execute_palette_command(c.id);
        if (!ok) std::cerr << "command " << c.id << "\n";
        CHECK(ok);
        if (c.id.find("export") != std::string::npos && c.id != "sheets.export_chart_slide") CHECK(std::filesystem::file_size(a.shell.last_export_path()) > 0);
        if (c.id == "sheets.autosum") (void)a.shell.sheet_undo();
    }
}

TEST(framebuffer_views_draw) {
    App a;
    (void)a.shell.add_new_slide("Slide", "graph TD\nA-->B");
    (void)a.add_mail("z@x.org", "s", "b");
    for (int i = 0; i < 4; ++i) {
        a.shell.switch_workspace(static_cast<ActiveApp>(i));
        auto& fb = a.shell.render_triados_frame();
        size_t colours = 0;
        for (size_t p = 1; p < static_cast<size_t>(fb.width()) * fb.height(); ++p) colours += fb.data()[p] != fb.data()[p - 1] ? 1U : 0U;
        CHECK(colours > 1000);
    }
}

TEST(file_names_are_safe_for_the_shell) {
    CHECK_EQ(bos::core::NativeFileDialog::safe_name("a'; rm -rf ~; '$(x)`.csv"), "a__ rm -rf __ ___x__.csv");
}
