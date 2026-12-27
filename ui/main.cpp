#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <string_view>
#include <variant>
#include "EditCommands.hpp"
#include "FormulaEvaluator.hpp"
#include "MermaidLayout.hpp"
#include "WorkspaceShell.hpp"

int main(int argc, char** argv) {
    bool launch_gui = false;
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--gui") launch_gui = true;
    }

    // 1. Undo/Redo ICommand verification on BriansWord and BriansSheets
    bos::word::WordDocument doc("Hello World");
    doc.history().push_and_execute(std::make_unique<bos::core::InsertTextCommand>(doc, 5, " C++20"));
    assert(doc.buffer().str() == "Hello C++20 World");
    assert(doc.history().undo());
    assert(doc.buffer().str() == "Hello World");
    assert(doc.history().redo());
    assert(doc.buffer().str() == "Hello C++20 World");

    bos::sheets::ColumnStore sheet;
    for (size_t r = 0; r < 5; ++r) {
        const double x = static_cast<double>(r + 1);
        sheet.set_number(0, r, x);
        sheet.set_number(1, r, 3.0 * x + 2.0); // y = 3x + 2
    }

    sheet.set_number(2, 0, 100.0);
    doc.history().push_and_execute(std::make_unique<bos::core::SetCellCommand>(sheet, 2, 0, 999.0));
    assert(std::get<double>(sheet.get_cell(2, 0)) == 999.0);
    assert(doc.history().undo());
    assert(std::get<double>(sheet.get_cell(2, 0)) == 100.0);

    // 2. SIMD-backed FormulaEvaluator (=SUM, =AVERAGE, =STDEV, =CORREL, =LINEST)
    assert(bos::sheets::FormulaEvaluator::evaluate_into_cell(sheet, 0, 5, "=SUM(A1:A5)"));
    assert(std::abs(std::get<double>(sheet.get_cell(0, 5)) - 15.0) < 1e-9);

    assert(bos::sheets::FormulaEvaluator::evaluate_into_cell(sheet, 0, 6, "=AVERAGE(A1:A5)"));
    assert(std::abs(std::get<double>(sheet.get_cell(0, 6)) - 3.0) < 1e-9);

    assert(bos::sheets::FormulaEvaluator::evaluate_into_cell(sheet, 0, 7, "=CORREL(A1:A5, B1:B5)"));
    assert(std::abs(std::get<double>(sheet.get_cell(0, 7)) - 1.0) < 1e-9);

    assert(bos::sheets::FormulaEvaluator::evaluate_into_cell(sheet, 0, 8, "=LINEST(B1:B5, A1:A5)"));
    assert(std::abs(std::get<double>(sheet.get_cell(0, 8)) - 3.0) < 1e-9); // slope
    assert(std::abs(std::get<double>(sheet.get_cell(1, 8)) - 2.0) < 1e-9); // intercept
    assert(std::abs(std::get<double>(sheet.get_cell(2, 8)) - 1.0) < 1e-9); // R^2

    // 3. BriansSlides Mermaid-to-Vector Layout Engine
    const auto scene = bos::slides::MermaidLayoutEngine::layout_flowchart(
        "graph TD; UI[GPU Shell] --> Core[C++20 Core]; Core --> DB[BriansDB];"
    );
    assert(scene.nodes.size() == 3 && scene.edges.size() == 2);
    assert(scene.nodes[0].layer == 0 && scene.nodes[1].layer == 1 && scene.nodes[2].layer == 2);
    assert(scene.nodes[2].position.y > scene.nodes[1].position.y);

    bos::ui::WorkspaceShell shell;
    std::cout << "BriansOfficeSuite v0.6.0: FormulaEvaluator, Undo/Redo Commands, and Mermaid Layout Engine verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
