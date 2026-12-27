#pragma once
#include "DocumentBase.hpp"
#include "WordEngine.hpp"
#include "ColumnStore.hpp"
#include "SlideDeck.hpp"
#include "MailEngine.hpp"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace bos::core {

struct SearchHit {
    std::string doc_id;
    DocumentType doc_type{DocumentType::Word};
    std::string location; // e.g., "Body", "Cell(0,2)", "Slide 1", "Thread <101>"
    std::string snippet;
    uint32_t score{0};
};

class SearchIndex {
public:
    void clear() {
        postings_.clear();
        records_.clear();
    }

    void index_word_document(std::string doc_id, const bos::word::WordDocument& doc) {
        const std::string text = doc.buffer().str();
        add_record(std::move(doc_id), DocumentType::Word, "Body", text);
    }

    void index_sheet_range(std::string doc_id,
                           const bos::sheets::ColumnStore& sheet,
                           size_t max_rows,
                           uint32_t max_cols) {
        for (size_t r = 0; r < max_rows; ++r) {
            for (uint32_t c = 0; c < max_cols; ++c) {
                auto val = sheet.get_cell(c, r);
                if (std::holds_alternative<std::string>(val)) {
                    const std::string& cell_text = std::get<std::string>(val);
                    if (!cell_text.empty()) {
                        add_record(doc_id, DocumentType::Sheets,
                                   "Cell(" + std::to_string(c) + "," + std::to_string(r) + ")",
                                   cell_text);
                    }
                }
            }
        }
    }

    void index_slide_deck(std::string doc_id, const bos::slides::SlideDeckDocument& deck) {
        const auto& slides = deck.slides();
        for (size_t i = 0; i < slides.size(); ++i) {
            const std::string loc = "Slide " + std::to_string(i + 1);
            if (!slides[i].title.empty()) {
                add_record(doc_id, DocumentType::Slides, loc + " Title", slides[i].title);
            }
            for (const auto& el : slides[i].elements) {
                if (!el.content.empty()) {
                    add_record(doc_id, DocumentType::Slides, loc + " Element", el.content);
                }
            }
        }
    }

    void index_mail_store(std::string doc_id, const bos::mail::MailStoreDocument& mail_store) {
        auto all_msgs = mail_store.search("");
        for (const auto* msg : all_msgs) {
            const std::string loc = "Message " + msg->message_id;
            add_record(doc_id, DocumentType::Mail, loc,
                       msg->from + " " + msg->subject + " " + msg->body_plain);
        }
    }

    // Executes multi-keyword AND query across all indexed suite documents
    [[nodiscard]] std::vector<SearchHit> query(std::string_view query_text) const {
        const auto tokens = tokenize(query_text);
        if (tokens.empty()) return {};

        std::unordered_map<size_t, uint32_t> match_counts;
        for (const auto& tok : tokens) {
            auto it = postings_.find(tok);
            if (it == postings_.end()) return {}; // AND semantics: missing term yields empty
            for (size_t rec_idx : it->second) {
                match_counts[rec_idx] += 1;
            }
        }

        std::vector<SearchHit> results;
        for (const auto& [rec_idx, count] : match_counts) {
            if (count == tokens.size()) {
                const auto& rec = records_[rec_idx];
                results.push_back(SearchHit{
                    rec.doc_id,
                    rec.doc_type,
                    rec.location,
                    rec.text.substr(0, std::min<size_t>(rec.text.size(), 96)),
                    count
                });
            }
        }
        return results;
    }

    [[nodiscard]] size_t indexed_record_count() const noexcept { return records_.size(); }

private:
    struct IndexedRecord {
        std::string doc_id;
        DocumentType doc_type;
        std::string location;
        std::string text;
    };

    void add_record(std::string doc_id, DocumentType type, std::string location, std::string text) {
        const size_t rec_idx = records_.size();
        const auto tokens = tokenize(text);
        for (const auto& tok : tokens) {
            postings_[tok].insert(rec_idx);
        }
        records_.push_back(IndexedRecord{std::move(doc_id), type, std::move(location), std::move(text)});
    }

    [[nodiscard]] static std::vector<std::string> tokenize(std::string_view input) {
        std::vector<std::string> out;
        std::string current;
        for (char c : input) {
            const unsigned char uc = static_cast<unsigned char>(c);
            if (std::isalnum(uc) || c == '_' || c == '-') {
                current.push_back(static_cast<char>(std::tolower(uc)));
            } else if (!current.empty()) {
                out.push_back(std::move(current));
                current.clear();
            }
        }
        if (!current.empty()) out.push_back(std::move(current));
        return out;
    }

    std::vector<IndexedRecord> records_;
    std::unordered_map<std::string, std::unordered_set<size_t>> postings_;
};

} // namespace bos::core
