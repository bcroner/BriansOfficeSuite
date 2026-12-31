#pragma once
#include "ColumnStore.hpp"
#include "BriansDBDriver.hpp"
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace bos::sheets {

enum class FormulaErr : uint8_t { DivZero, Value, Ref, Name, Num, NotAvailable, Cycle, Spill, Parse };

[[nodiscard]] const char* error_text(FormulaErr e) noexcept;

// One value inside a formula: blank, number, text, TRUE/FALSE or an error.
struct FormulaValue {
    enum class Kind : uint8_t { Blank, Number, Text, Bool, Error };
    Kind kind{Kind::Blank};
    double num{0.0};
    std::string text;
    FormulaErr err{FormulaErr::Value};

    FormulaValue() = default;
    FormulaValue(double v) : kind(Kind::Number), num(v) {}
    FormulaValue(std::string v) : kind(Kind::Text), text(std::move(v)) {}
    FormulaValue(const char* v) : kind(Kind::Text), text(v) {}
    FormulaValue(FormulaErr e) : kind(Kind::Error), err(e) {}
    static FormulaValue boolean(bool b) {
        FormulaValue v;
        v.kind = Kind::Bool;
        v.num = b ? 1.0 : 0.0;
        return v;
    }

    [[nodiscard]] bool is_error() const noexcept { return kind == Kind::Error; }
    [[nodiscard]] bool is_blank() const noexcept { return kind == Kind::Blank; }
    [[nodiscard]] bool is_number() const noexcept { return kind == Kind::Number; }

    // Cells hold numbers and text only; TRUE, FALSE and #ERROR! codes are kept as
    // text and recognised again when a formula reads them.
    [[nodiscard]] static FormulaValue from_cell(const CellValue& v);
    [[nodiscard]] CellValue to_cell() const;
    [[nodiscard]] std::string to_text() const;
};

// A rectangular block of values (1x1 for a scalar), row-major.
struct FormulaArray {
    size_t rows{1};
    size_t cols{1};
    std::vector<FormulaValue> cells{1};
    bool from_range{false}; // Came from cell references: aggregates then skip text and TRUE/FALSE

    FormulaArray() = default;
    FormulaArray(FormulaValue v) : cells{std::move(v)} {}
    FormulaArray(double v) : FormulaArray(FormulaValue(v)) {}
    FormulaArray(std::string v) : FormulaArray(FormulaValue(std::move(v))) {}
    FormulaArray(FormulaErr e) : FormulaArray(FormulaValue(e)) {}
    FormulaArray(size_t r, size_t c) : rows(r), cols(c), cells(r * c) {}

    [[nodiscard]] bool is_scalar() const noexcept { return cells.size() == 1; }
    [[nodiscard]] const FormulaValue& at(size_t r, size_t c) const { return cells[r * cols + c]; }
    [[nodiscard]] FormulaValue& at(size_t r, size_t c) { return cells[r * cols + c]; }
};

struct FormulaNode;
using FormulaNodePtr = std::shared_ptr<const FormulaNode>;

struct FormulaRange {
    std::string sheet; // Empty: the sheet the formula lives on
    uint32_t c0{0}, c1{0};
    size_t r0{0}, r1{0};
    bool single{true};
};

struct FormulaNode {
    enum class Type : uint8_t { Literal, Range, Unary, Percent, Binary, Call };
    Type type{Type::Literal};
    FormulaValue literal;
    FormulaRange range;
    std::string name; // Operator or upper-case function name
    std::vector<FormulaNodePtr> args;
    int height{1}; // Limited, because evaluating walks the tree recursively
};

struct FormulaContext {
    const WorkbookStore* workbook{nullptr};
    size_t sheet{0};
    uint32_t col{0};
    size_t row{0};
    const BriansDBDriver* sql{nullptr};
};

class FormulaEngine {
public:
    // Parses "=..." into a tree; returns nullptr if the text is not a valid formula
    [[nodiscard]] static FormulaNodePtr parse(std::string_view formula);
    [[nodiscard]] static FormulaArray evaluate(const FormulaNode& node, const FormulaContext& ctx);
    // Every range the formula reads
    static void collect_ranges(const FormulaNode& node, std::vector<FormulaRange>& out);
    // Moves relative references by (d_col, d_row), as when a formula is copied; $ parts stay
    [[nodiscard]] static std::string shift_references(std::string_view formula, int64_t d_col, int64_t d_row);

    // Rewrites references to tab `from` so that they name `to`
    [[nodiscard]] static std::string rename_sheet(std::string_view formula, std::string_view from, std::string_view to);

    [[nodiscard]] static std::string column_name(uint32_t col);
    [[nodiscard]] static std::string cell_name(uint32_t col, size_t row);
    // Excel day number (1900 system) <-> ISO text
    [[nodiscard]] static std::optional<double> parse_date(std::string_view text);
    [[nodiscard]] static std::string format_date(double serial);
};

struct FormulaKey {
    size_t sheet{0};
    uint32_t col{0};
    size_t row{0};
    auto operator<=>(const FormulaKey&) const = default;

    [[nodiscard]] std::string str() const; // "sheet:col:row", the key used in saved workbooks
    [[nodiscard]] static std::optional<FormulaKey> parse(std::string_view s);
};

// Recomputes every formula of a workbook in dependency order and writes the results
// into the cells. Formulas that depend on themselves show #CYCLE!.
class WorkbookCalculator {
public:
    using FormulaMap = std::unordered_map<std::string, std::string>;

    void recalculate(WorkbookStore& workbook, const FormulaMap& formulas, const BriansDBDriver* sql = nullptr);
    void reset() { spills_.clear(); }
    // Drops the cells a removed formula had spilled into
    void forget(WorkbookStore& workbook, const FormulaKey& key);
    // True when the cell only shows the overflow of a neighbouring formula
    [[nodiscard]] bool is_spilled(const FormulaKey& cell) const;

private:
    struct Spill {
        size_t rows{0};
        size_t cols{0};
    };

    bool write_result(WorkbookStore& workbook, const FormulaKey& key, const FormulaArray& result,
                      const std::map<FormulaKey, FormulaNodePtr>& nodes);
    void clear_spill(WorkbookStore& workbook, const FormulaKey& key);

    std::unordered_map<std::string, FormulaNodePtr> parsed_; // By formula text
    std::map<FormulaKey, Spill> spills_;
};

} // namespace bos::sheets
