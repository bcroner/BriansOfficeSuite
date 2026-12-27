#pragma once
#include "DocumentBase.hpp"
#include "WordEngine.hpp"
#include "ColumnStore.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <variant>

namespace bos::core {

class InsertTextCommand final : public ICommand {
public:
    InsertTextCommand(bos::word::WordDocument& doc, size_t pos, std::string text)
        : doc_(doc), pos_(pos), text_(std::move(text)) {}

    void execute() override {
        doc_.buffer().insert(pos_, text_);
    }

    void undo() override {
        doc_.buffer().erase(pos_, text_.size());
    }

    [[nodiscard]] std::string description() const override {
        return "Insert text at offset " + std::to_string(pos_);
    }

private:
    bos::word::WordDocument& doc_;
    size_t pos_;
    std::string text_;
};

class DeleteTextCommand final : public ICommand {
public:
    DeleteTextCommand(bos::word::WordDocument& doc, size_t pos, size_t count)
        : doc_(doc), pos_(pos), count_(count) {}

    void execute() override {
        const std::string full = doc_.buffer().str();
        if (pos_ < full.size()) {
            deleted_snapshot_ = full.substr(pos_, count_);
            doc_.buffer().erase(pos_, deleted_snapshot_.size());
        }
    }

    void undo() override {
        if (!deleted_snapshot_.empty()) {
            doc_.buffer().insert(pos_, deleted_snapshot_);
        }
    }

    [[nodiscard]] std::string description() const override {
        return "Delete text at offset " + std::to_string(pos_);
    }

private:
    bos::word::WordDocument& doc_;
    size_t pos_;
    size_t count_;
    std::string deleted_snapshot_;
};

class SetCellCommand final : public ICommand {
public:
    SetCellCommand(bos::sheets::ColumnStore& sheet,
                   uint32_t col,
                   size_t row,
                   bos::sheets::CellValue new_val)
        : sheet_(sheet), col_(col), row_(row), new_val_(std::move(new_val)) {
        old_val_ = sheet_.get_cell(col_, row_);
    }

    void execute() override {
        apply_value(new_val_);
    }

    void undo() override {
        apply_value(old_val_);
    }

    [[nodiscard]] std::string description() const override {
        return "Set cell (" + std::to_string(col_) + "," + std::to_string(row_) + ")";
    }

private:
    void apply_value(const bos::sheets::CellValue& val) {
        if (std::holds_alternative<double>(val)) {
            sheet_.set_number(col_, row_, std::get<double>(val));
        } else if (std::holds_alternative<std::string>(val)) {
            sheet_.set_string(col_, row_, std::get<std::string>(val));
        } else {
            sheet_.clear_cell(col_, row_);
        }
    }

    bos::sheets::ColumnStore& sheet_;
    uint32_t col_;
    size_t row_;
    bos::sheets::CellValue old_val_;
    bos::sheets::CellValue new_val_;
};

} // namespace bos::core
