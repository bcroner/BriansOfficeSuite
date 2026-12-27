#include <cassert>
#include <filesystem>
#include <iostream>
#include <variant>
#include "DocumentBase.hpp"
#include "IGDCCodecBridge.hpp"
#include "PDFExporter.hpp"
#include "WordEngine.hpp"
#include "BriansDBDriver.hpp"
#include "SlideDeck.hpp"

int main() {
    const auto tmp_dir = std::filesystem::temp_directory_path();

    // 1. BriansWord PieceTable + LaTeX extraction + IGDC .bos & PDF-A export
    bos::word::WordDocument doc("Energy equation: $$E = mc^2$$ in BriansWord.");
    doc.buffer().insert(0, "[Draft] ");
    auto equations = doc.buffer().extract_latex_blocks();
    assert(equations.size() == 1 && equations[0].latex == "E = mc^2" && equations[0].display_mode);

    const auto word_bos = tmp_dir / "test_doc.bos";
    const auto word_pdf = tmp_dir / "test_doc.pdf";
    assert(bos::core::IGDCCodecBridge::save_document(doc, word_bos));
    assert(bos::core::PDFExporter::export_pdfa(doc, word_pdf));

    bos::word::WordDocument loaded_doc;
    assert(bos::core::IGDCCodecBridge::load_document(loaded_doc, word_bos));
    assert(loaded_doc.buffer().str() == doc.buffer().str());
    std::filesystem::remove(word_bos);
    std::filesystem::remove(word_pdf);

    // 2. BriansSheets BriansDB SQL execution driver + WHERE filter + Dynamic Array Spill
    bos::sheets::BriansDBDriver driver;
    driver.register_table("materials", bos::sheets::SQLResultTable{
        {"alloy", "density"},
        {
            {std::string("Al-7075"), 2.81},
            {std::string("Ti-6Al-4V"), 4.43},
            {std::string("Inconel-718"), 8.19}
        }
    });

    bos::sheets::ColumnStore sheet;
    bos::sheets::SpillRegion spill{};
    assert(driver.evaluate_formula_cell(
        sheet, 0, 0,
        "=SQL(\"SELECT alloy, density FROM materials WHERE density > 4.0\", \"materials.bdb\")",
        spill
    ));
    assert(spill.cols == 2 && spill.rows == 3); // Header + 2 matching alloys
    assert(std::get<std::string>(sheet.get_cell(0, 1)) == "Ti-6Al-4V");
    assert(std::get<double>(sheet.get_cell(1, 2)) == 8.19);

    // 3. BriansSlides Vector & Mermaid Slide Deck round-trip
    bos::slides::SlideDeckDocument deck;
    auto& s1 = deck.add_slide("BriansOfficeSuite Architecture");
    s1.add_textbox({40.0f, 40.0f}, {600.0f, 60.0f}, "Zero-Telemetry C++20 Productivity");
    s1.add_mermaid({40.0f, 120.0f}, {600.0f, 360.0f}, "graph TD; Suite-->BriansDB; BriansDB-->IGDC;");

    const auto slides_bos = tmp_dir / "test_deck.bos";
    assert(bos::core::IGDCCodecBridge::save_document(deck, slides_bos));
    bos::slides::SlideDeckDocument loaded_deck;
    assert(bos::core::IGDCCodecBridge::load_document(loaded_deck, slides_bos));
    assert(loaded_deck.slides().size() == 1);
    assert(loaded_deck.slides()[0].elements.size() == 2);
    std::filesystem::remove(slides_bos);

    std::cout << "BriansOfficeSuite v0.2.0: Word/PDF, Sheets/SQL, and Slides/Mermaid checks passed.\n";
    return 0;
}
