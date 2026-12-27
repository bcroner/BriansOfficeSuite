#include <cassert>
#include <iostream>
#include <string_view>
#include "SearchIndex.hpp"
#include "WorkspaceShell.hpp"

int main(int argc, char** argv) {
    bool launch_gui = false;
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--gui") launch_gui = true;
    }

    // 1. Populate all four suite modules with domain data
    bos::word::WordDocument word_doc("BriansTriadOS microkernel uses IGDC lossless storage.");

    bos::sheets::ColumnStore sheet;
    sheet.set_string(0, 0, "Alloy");
    sheet.set_string(1, 0, "Application");
    sheet.set_string(0, 1, "Inconel-718");
    sheet.set_string(1, 1, "IGDC Turbine Housing");

    bos::slides::SlideDeckDocument deck;
    auto& slide1 = deck.add_slide("BriansOfficeSuite Pipeline");
    slide1.add_textbox({40.0f, 30.0f}, {520.0f, 48.0f}, "Bare-Metal C++20 Architecture");
    slide1.add_mermaid({60.0f, 110.0f}, {640.0f, 360.0f},
                       "graph TD; Word[BriansWord] --> IGDC[IGDC Codec]; Sheets[BriansSheets] --> IGDC;");

    bos::mail::MailStoreDocument mail_store;
    bos::mail::MailMessage msg;
    msg.message_id = "<2026-igdc@brians.dev>";
    msg.from = "brian@brians.dev";
    msg.to = "core@brians.dev";
    msg.subject = "IGDC Compression Release";
    msg.body_plain = "All four BriansOfficeSuite modules now share unified indexing.";
    mail_store.add_message(msg);

    // 2. Verify Cross-Suite Full-Text Inverted Index (SearchIndex.hpp)
    bos::core::SearchIndex index;
    index.index_word_document("spec.bos", word_doc);
    index.index_sheet_range("materials.bos", sheet, 2, 2);
    index.index_slide_deck("architecture.bos", deck);
    index.index_mail_store("inbox.bos", mail_store);

    auto igdc_hits = index.query("IGDC");
    assert(igdc_hits.size() == 4);

    auto turbine_hits = index.query("Inconel-718 Turbine");
    assert(turbine_hits.size() == 1);
    assert(turbine_hits[0].doc_type == bos::core::DocumentType::Sheets);
    assert(turbine_hits[0].location == "Cell(1,1)");

    // 3. Verify WorkspaceShell GPU Vector Diagram Scene Generation
    bos::ui::WorkspaceShell shell;
    bos::sheets::BriansDBDriver sql_driver;
    shell.bind_models({&word_doc, &sheet, &sql_driver, &deck, &mail_store});
    shell.switch_workspace(bos::ui::ActiveApp::Slides);

    auto scenes = shell.build_active_slide_diagrams();
    assert(scenes.size() == 1);
    assert(scenes[0].nodes.size() == 3);
    assert(scenes[0].edges.size() == 2);

    std::cout << "BriansOfficeSuite v0.8.0: Cross-Suite SearchIndex & GPU Mermaid Vector Renderer verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
