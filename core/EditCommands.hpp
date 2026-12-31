#pragma once
#include "DocumentBase.hpp"
#include "WordEngine.hpp"
#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>

namespace bos::core {

// Replaces `removed` at `pos` with `inserted`. Every text edit is one of these.
class ReplaceTextCommand : public ICommand {
public:
    ReplaceTextCommand(bos::word::WordDocument& doc, size_t pos, std::string removed, std::string inserted)
        : doc_(doc), pos_(pos), removed_(std::move(removed)), inserted_(std::move(inserted)) {}

    // The smallest replacement that turns `before` into `after`
    static std::unique_ptr<ReplaceTextCommand> between(bos::word::WordDocument& doc, std::string_view before, std::string_view after) {
        size_t head = 0;
        const size_t shorter = std::min(before.size(), after.size());
        while (head < shorter && before[head] == after[head]) ++head;
        size_t tail = 0;
        while (tail < shorter - head && before[before.size() - 1 - tail] == after[after.size() - 1 - tail]) ++tail;
        return std::make_unique<ReplaceTextCommand>(doc, head, std::string(before.substr(head, before.size() - head - tail)),
                                                    std::string(after.substr(head, after.size() - head - tail)));
    }

    void execute() override { swap(removed_, inserted_); }
    void undo() override { swap(inserted_, removed_); }
    [[nodiscard]] std::string description() const override { return "Edit text at offset " + std::to_string(pos_); }

private:
    void swap(const std::string& out, const std::string& in) {
        doc_.buffer().erase(pos_, out.size());
        doc_.buffer().insert(pos_, in);
    }

    bos::word::WordDocument& doc_;
    size_t pos_;
    std::string removed_;
    std::string inserted_;
};

class InsertTextCommand final : public ReplaceTextCommand {
public:
    InsertTextCommand(bos::word::WordDocument& doc, size_t pos, std::string text)
        : ReplaceTextCommand(doc, pos, {}, std::move(text)) {}
};

class DeleteTextCommand final : public ReplaceTextCommand {
public:
    DeleteTextCommand(bos::word::WordDocument& doc, size_t pos, size_t count)
        : ReplaceTextCommand(doc, pos, removed_text(doc, pos, count), {}) {}

private:
    static std::string removed_text(const bos::word::WordDocument& doc, size_t pos, size_t count) {
        const std::string all = doc.buffer().str();
        return pos < all.size() ? all.substr(pos, count) : std::string();
    }
};

} // namespace bos::core
