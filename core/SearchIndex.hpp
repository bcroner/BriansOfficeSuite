#pragma once
#include "DocumentBase.hpp"
#include "WordEngine.hpp"
#include "ColumnStore.hpp"
#include "SlideDeck.hpp"
#include "MailEngine.hpp"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace bos::core {

struct SearchHit {
    std::string doc_id;
    DocumentType doc_type{DocumentType::Word};
    std::string location;
    std::string snippet;
    uint32_t score{0};
};

class SearchIndex final : public DocumentBase {
public:
    SearchIndex() : DocumentBase(DocumentType::Mail) {}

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

    [[nodiscard]] std::vector<SearchHit> query(std::string_view query_text) const {
        const auto tokens = tokenize(query_text);
        if (tokens.empty()) return {};

        std::unordered_map<size_t, uint32_t> match_counts;
        for (const auto& tok : tokens) {
            auto it = postings_.find(tok);
            if (it == postings_.end()) return {};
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

    // Canonical binary serialization for IGDCCodecBridge (.bos index persistence)
    [[nodiscard]] std::vector<uint8_t> serialize_raw() const override {
        std::vector<uint8_t> out(8, 0);
        std::memcpy(out.data(), "BOS_IDX1", 8);
        write_u32(out, static_cast<uint32_t>(records_.size()));

        for (const auto& rec : records_) {
            write_str(out, rec.doc_id);
            out.push_back(static_cast<uint8_t>(rec.doc_type));
            write_str(out, rec.location);
            write_str(out, rec.text);
        }

        write_u32(out, static_cast<uint32_t>(postings_.size()));
        for (const auto& [token, doc_set] : postings_) {
            write_str(out, token);
            write_u32(out, static_cast<uint32_t>(doc_set.size()));
            for (size_t idx : doc_set) {
                write_u32(out, static_cast<uint32_t>(idx));
            }
        }
        return out;
    }

    // Restores records and inverted postings directly from IGDC-decompressed .bos bytes
    bool deserialize_raw(std::span<const uint8_t> payload) override {
        if (payload.size() < 12 || std::memcmp(payload.data(), "BOS_IDX1", 8) != 0) return false;
        size_t offset = 8;

        uint32_t rec_count = 0;
        if (!read_u32(payload, offset, rec_count)) return false;

        std::vector<IndexedRecord> restored_records;
        restored_records.reserve(rec_count);
        for (uint32_t i = 0; i < rec_count; ++i) {
            IndexedRecord rec;
            if (!read_str(payload, offset, rec.doc_id)) return false;
            if (offset + 1 > payload.size()) return false;
            rec.doc_type = static_cast<DocumentType>(payload[offset++]);
            if (!read_str(payload, offset, rec.location)) return false;
            if (!read_str(payload, offset, rec.text)) return false;
            restored_records.push_back(std::move(rec));
        }

        uint32_t term_count = 0;
        if (!read_u32(payload, offset, term_count)) return false;

        std::unordered_map<std::string, std::unordered_set<size_t>> restored_postings;
        restored_postings.reserve(term_count);
        for (uint32_t t = 0; t < term_count; ++t) {
            std::string term;
            uint32_t posting_len = 0;
            if (!read_str(payload, offset, term) || !read_u32(payload, offset, posting_len)) return false;
            auto& bucket = restored_postings[std::move(term)];
            for (uint32_t p = 0; p < posting_len; ++p) {
                uint32_t idx = 0;
                if (!read_u32(payload, offset, idx)) return false;
                bucket.insert(static_cast<size_t>(idx));
            }
        }

        records_ = std::move(restored_records);
        postings_ = std::move(restored_postings);
        return true;
    }

private:
    struct IndexedRecord {
        std::string doc_id;
        DocumentType doc_type;
        std::string location;
        std::string text;
    };

    static void write_u32(std::vector<uint8_t>& buf, uint32_t v) {
        const size_t pos = buf.size();
        buf.resize(pos + 4);
        std::memcpy(buf.data() + pos, &v, 4);
    }

    static void write_str(std::vector<uint8_t>& buf, const std::string& s) {
        write_u32(buf, static_cast<uint32_t>(s.size()));
        buf.insert(buf.end(), s.begin(), s.end());
    }

    static bool read_u32(std::span<const uint8_t> data, size_t& offset, uint32_t& out) {
        if (offset + 4 > data.size()) return false;
        std::memcpy(&out, data.data() + offset, 4);
        offset += 4;
        return true;
    }

    static bool read_str(std::span<const uint8_t> data, size_t& offset, std::string& out) {
        uint32_t len = 0;
        if (!read_u32(data, offset, len) || offset + len > data.size()) return false;
        out.assign(reinterpret_cast<const char*>(data.data() + offset), len);
        offset += len;
        return true;
    }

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
