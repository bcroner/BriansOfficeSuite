#pragma once
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>

namespace bos::formats {

// Forward-only scanner for the XML inside .docx and .xlsx files. Names are reported
// without their namespace prefix.
class XmlScanner {
public:
    enum class Event : uint8_t { Open, Close, Text, End };

    explicit XmlScanner(std::string_view xml) : xml_(xml) {}

    Event next() {
        if (pending_close_) { pending_close_ = false; return event_ = Event::Close; }
        while (pos_ < xml_.size()) {
            if (xml_[pos_] != '<') {
                const size_t end = std::min(xml_.find('<', pos_), xml_.size());
                text_ = decode(xml_.substr(pos_, end - pos_));
                pos_ = end;
                return event_ = Event::Text;
            }
            const std::string_view rest = xml_.substr(pos_);
            if (rest.starts_with("<!--")) { skip_past("-->"); continue; }
            if (rest.starts_with("<![CDATA[")) {
                const size_t end = std::min(xml_.find("]]>", pos_), xml_.size());
                text_ = std::string(xml_.substr(pos_ + 9, end - std::min(end, pos_ + 9)));
                pos_ = std::min(end + 3, xml_.size());
                return event_ = Event::Text;
            }
            if (rest.starts_with("<?")) { skip_past("?>"); continue; }
            if (rest.starts_with("<!")) { skip_past(">"); continue; }
            size_t end = pos_ + 1;
            char quote = 0;
            for (; end < xml_.size(); ++end) {
                const char c = xml_[end];
                if (quote != 0) { if (c == quote) quote = 0; }
                else if (c == '"' || c == '\'') quote = c;
                else if (c == '>') break;
            }
            if (end >= xml_.size()) break;
            std::string_view tag = xml_.substr(pos_ + 1, end - pos_ - 1);
            pos_ = end + 1;
            const bool closing = tag.starts_with('/');
            if (closing) tag.remove_prefix(1);
            const bool empty = tag.ends_with('/');
            if (empty) tag.remove_suffix(1);
            const size_t name_end = std::min(tag.find_first_of(" \t\r\n"), tag.size());
            name_ = local(tag.substr(0, name_end));
            attrs_ = tag.substr(name_end);
            pending_close_ = empty && !closing;
            return event_ = closing ? Event::Close : Event::Open;
        }
        return event_ = Event::End;
    }

    [[nodiscard]] bool opened(std::string_view name) const { return event_ == Event::Open && name_ == name; }
    [[nodiscard]] bool closed(std::string_view name) const { return event_ == Event::Close && name_ == name; }
    [[nodiscard]] std::string_view name() const noexcept { return name_; }
    [[nodiscard]] const std::string& text() const noexcept { return text_; }

    // Attribute by local name: attr("val") finds w:val="..."
    [[nodiscard]] std::string attr(std::string_view name) const {
        std::string_view s = attrs_;
        while (true) {
            const size_t eq = s.find('=');
            if (eq == std::string_view::npos) return {};
            std::string_view key = s.substr(0, eq);
            while (!key.empty() && static_cast<unsigned char>(key.front()) <= ' ') key.remove_prefix(1);
            while (!key.empty() && static_cast<unsigned char>(key.back()) <= ' ') key.remove_suffix(1);
            const size_t open = s.find_first_of("\"'", eq);
            if (open == std::string_view::npos) return {};
            const size_t close = s.find(s[open], open + 1);
            if (close == std::string_view::npos) return {};
            if (local(key) == name) return decode(s.substr(open + 1, close - open - 1));
            s.remove_prefix(close + 1);
        }
    }

    [[nodiscard]] static std::string decode(std::string_view s) {
        std::string out;
        out.reserve(s.size());
        for (size_t i = 0; i < s.size(); ++i) {
            if (s[i] != '&') { out.push_back(s[i]); continue; }
            const size_t semi = s.find(';', i);
            if (semi == std::string_view::npos || semi - i > 10) { out.push_back('&'); continue; }
            const std::string_view e = s.substr(i + 1, semi - i - 1);
            if (e == "amp") out.push_back('&');
            else if (e == "lt") out.push_back('<');
            else if (e == "gt") out.push_back('>');
            else if (e == "quot") out.push_back('"');
            else if (e == "apos") out.push_back('\'');
            else if (e.starts_with('#')) {
                const bool hex = e.size() > 1 && (e[1] == 'x' || e[1] == 'X');
                append_utf8(out, static_cast<uint32_t>(std::strtoul(std::string(e.substr(hex ? 2 : 1)).c_str(), nullptr, hex ? 16 : 10)));
            } else { out.push_back('&'); continue; }
            i = semi;
        }
        return out;
    }

    [[nodiscard]] static std::string escape(std::string_view s) {
        std::string out;
        for (char c : s) {
            switch (c) {
                case '&': out += "&amp;"; break;
                case '<': out += "&lt;"; break;
                case '>': out += "&gt;"; break;
                case '"': out += "&quot;"; break;
                default:
                    // Other control characters are not allowed in XML 1.0 at all
                    if (static_cast<unsigned char>(c) >= 0x20 || c == '\n' || c == '\t' || c == '\r') out.push_back(c);
            }
        }
        return out;
    }

private:
    static std::string_view local(std::string_view name) {
        const size_t colon = name.rfind(':');
        return colon == std::string_view::npos ? name : name.substr(colon + 1);
    }
    void skip_past(std::string_view token) {
        const size_t end = xml_.find(token, pos_);
        pos_ = end == std::string_view::npos ? xml_.size() : end + token.size();
    }
    static void append_utf8(std::string& out, uint32_t cp) {
        if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp < 0xE000)) return;
        if (cp < 0x80) { out.push_back(static_cast<char>(cp)); return; }
        const int extra = cp < 0x800 ? 1 : cp < 0x10000 ? 2 : 3;
        static constexpr uint32_t kLead[] = {0, 0xC0, 0xE0, 0xF0};
        out.push_back(static_cast<char>(kLead[extra] | (cp >> (6 * extra))));
        for (int i = extra - 1; i >= 0; --i) out.push_back(static_cast<char>(0x80 | ((cp >> (6 * i)) & 0x3F)));
    }

    std::string_view xml_;
    size_t pos_{0};
    Event event_{Event::End};
    std::string_view name_;
    std::string_view attrs_;
    std::string text_;
    bool pending_close_{false};
};

} // namespace bos::formats
