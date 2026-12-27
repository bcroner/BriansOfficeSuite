#include <cassert>
#include <cmath>
#include <iostream>
#include <memory>
#include <string_view>
#include <variant>
#include "DependencyGraph.hpp"
#include "EditCommands.hpp"
#include "MermaidLayout.hpp"
#include "WorkspaceShell.hpp"

int main(int argc, char** argv) {
    bool launch_gui = false;
    for (int i = 1; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--gui") launch_gui = true;
    }

    bos::sheets::ColumnStore sheet;
    bos::sheets::DependencyGraph dag;

    // Populate A1:A5 = {1, 2, 3, 4, 5} and B1:B5 = {5, 8, 11, 14, 17} (y = 3x + 2)
    for (size_t r = 0; r < 5; ++r) {
        const double x = static_cast<double>(r + 1);
        sheet.set_number(0, r, x);
        sheet.set_number(1, r, 3.0 * x + 2.0);
    }

    // Register multi-stage dependent formulas:
    // A6 (row 5) = SUM(A1:A5) -> 15
    // A7 (row 6) = AVERAGE(A1:A6) -> (1+2+3+4+5+15)/6 = 5.0
    // A8:C8 (row 7) = LINEST(B1:B5, A1:A5) -> slope=3.0, intercept=2.0, R^2=1.0
    assert(dag.set_formula(sheet, 0, 5, "=SUM(A1:A5)"));
    assert(dag.set_formula(sheet, 0, 6, "=AVERAGE(A1:A6)"));
    assert(dag.set_formula(sheet, 0, 7, "=LINEST(B1:B5, A1:A5)"));

    assert(std::abs(std::get<double>(sheet.get_cell(0, 5)) - 15.0) < 1e-9);
    assert(std::abs(std::get<double>(sheet.get_cell(0, 6)) - 5.0) < 1e-9);
    assert(std::abs(std::get<double>(sheet.get_cell(0, 7)) - 3.0) < 1e-9);

    // Mutate A1 from 1.0 -> 7.0; verify topological cascade updates A6, A7, and LINEST automatically
    const size_t updated_nodes = dag.update_number_and_recalculate(sheet, 0, 0, 7.0);
    assert(updated_nodes == 3);
    assert(std::abs(std::get<double>(sheet.get_cell(0, 5)) - 21.0) < 1e-9); // 7+2+3+4+5 = 21
    assert(std::abs(std::get<double>(sheet.get_cell(0, 6)) - 7.0) < 1e-9);  // (21 + 21)/6 = 7.0

    // Verify cycle protection (#CYCLE!)
    assert(!dag.set_formula(sheet, 0, 0, "=SUM(A1:A6)"));
    assert(std::get<std::string>(sheet.get_cell(0, 0)) == "#CYCLE!");

    bos::ui::WorkspaceShell shell;
    std::cout << "BriansOfficeSuite v0.7.0: DAG DependencyGraph topological auto-recalculation verified.\n";
    return shell.run_interactive_gpu_loop(launch_gui);
}
