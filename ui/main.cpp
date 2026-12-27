#include <cassert>
#include <filesystem>
#include <iostream>
#include <string_view>
#include "IGDCCodecBridge.hpp"
#include "SearchIndex.hpp"
#include "WorkspaceShell.hpp"

int main(int argc, char** argv) {
    bool launch_gui = false;
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--gui") launch_gui = true;
    }

    // 1. Populate all four suite modules
    bos::word::WordDocument word_doc("BriansTriadOS microkernel uses IGDC lossless storage.");

    bos::sheets::ColumnStore sheet;
    sheet.set_string(0, 0, "Alloy");
    sheet.set_string(1, 0, "Application");
    sheet.set_string(0, 1, "Inconel-718");
    sheet.set_string(1, 1, "IGDC Turbine Housing");

    bos::slides::SlideDeckDocument deck;
    auto& slide1 = deck.add_slide("BriansOfficeSuite Pipeline");
    slide1.add_mermaid({60.0f, 110.0f}, {640.0f, 360.0f},
                       "graph TD; Word[BriansWord] --> IGDC[IGDC Codec]; Sheets[BriansSheets] --> IGDC;");

    bos::mail::MailStoreDocument mail_store;
    bos::mail::MailMessage msg;
    msg.message_id = "<2026-igdc@brians.dev>";
    msg.from = "brian@brians.dev";
    msg.to = "core@brians.dev";
    msg.subject = "IGDC Compression Release";
    msg.body_plain = "All four BriansOfficeSuite modules now share persistent indexing.";
    mail_store.add_message(msg);

    // 2. Build inverted index & save via IGDCCodecBridge to .bos
    bos::core::SearchIndex saved_index;
    saved_index.index_word_document("spec.bos", word_doc);
    saved_index.index_sheet_range("materials.bos", sheet, 2, 2);
    saved_index.index_slide_deck("architecture.bos", deck);
    saved_index.index_mail_store("inbox.bos", mail_store);

    const auto idx_bos = std::filesystem::temp_directory_path() / "suite_master.bos";
    assert(bos::core::IGDCCodecBridge::save_document(saved_index, idx_bos));

    // 3. Reload into a brand-new SearchIndex without scanning any documents
    bos::core::SearchIndex restored_index;
    assert(bos::core::IGDCCodecBridge::load_document(restored_index, idx_bos));
    assert(restored_index.indexed_record_count() == saved_index.indexed_record_count());

    auto igdc_hits = restored_index.query("IGDC");
    assert(igdc_hits.size() == 4);

    auto turbine_hits = restored_index.query("Inconel-718 Turbine");
    assert(turbine_hits.size() == 1 && turbine_hits[0].location == "Cell(1,1)");
    std::filesystem::remove(idx_bos);

    bos::ui::WorkspaceShell shell;
    std::cout << "BriansOfficeSuite v0.8.1: Persistent .bos IGDC SearchIndex round-trip verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
