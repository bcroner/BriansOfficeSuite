#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include <span>

namespace bos::core {

enum class DocumentType : uint8_t {
    Word   = 0x01,
    Sheets = 0x02,
    Slides = 0x03,
    Mail   = 0x04
};

struct DocumentMetadata {
    std::string title{"Untitled"};
    std::string author;
    uint64_t created_unix_ms{0};
    uint64_t modified_unix_ms{0};
    uint32_t schema_version{1};
};

class ICommand {
public:
    virtual ~ICommand() = default;
    virtual void execute() = 0;
    virtual void undo() = 0;
    [[nodiscard]] virtual std::string description() const = 0;
};

class UndoRedoStack {
public:
    void push_and_execute(std::unique_ptr<ICommand> cmd) {
        cmd->execute();
        redo_stack_.clear();
        undo_stack_.push_back(std::move(cmd));
    }

    bool undo() {
        if (undo_stack_.empty()) return false;
        auto cmd = std::move(undo_stack_.back());
        undo_stack_.pop_back();
        cmd->undo();
        redo_stack_.push_back(std::move(cmd));
        return true;
    }

    bool redo() {
        if (redo_stack_.empty()) return false;
        auto cmd = std::move(redo_stack_.back());
        redo_stack_.pop_back();
        cmd->execute();
        undo_stack_.push_back(std::move(cmd));
        return true;
    }

    void clear() noexcept {
        undo_stack_.clear();
        redo_stack_.clear();
    }
    [[nodiscard]] bool can_undo() const noexcept { return !undo_stack_.empty(); }
    [[nodiscard]] bool can_redo() const noexcept { return !redo_stack_.empty(); }

private:
    std::vector<std::unique_ptr<ICommand>> undo_stack_;
    std::vector<std::unique_ptr<ICommand>> redo_stack_;
};

class DocumentBase {
public:
    explicit DocumentBase(DocumentType type) : type_(type) {}
    virtual ~DocumentBase() = default;
    DocumentBase(DocumentBase&&) = default;
    DocumentBase& operator=(DocumentBase&&) = default;

    [[nodiscard]] DocumentType type() const noexcept { return type_; }
    [[nodiscard]] DocumentMetadata& metadata() noexcept { return meta_; }
    [[nodiscard]] const DocumentMetadata& metadata() const noexcept { return meta_; }
    // True when serialize_raw() returns encrypted bytes
    [[nodiscard]] virtual bool is_encrypted() const noexcept { return false; }
    [[nodiscard]] UndoRedoStack& history() noexcept { return history_; }

    // Returns an empty vector on failure (nothing is then written to disk)
    [[nodiscard]] virtual std::vector<uint8_t> serialize_raw() const = 0;
    virtual bool deserialize_raw(std::span<const uint8_t> payload) = 0;

protected:
    DocumentType type_;
    DocumentMetadata meta_;
    UndoRedoStack history_;
};

} // namespace bos::core
