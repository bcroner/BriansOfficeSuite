#include "CryptoBox.hpp"
#include "IGDCCodecBridge.hpp"
#include "MailEngine.hpp"
#include "SlideDeck.hpp"
#include "WordEngine.hpp"
#include "WorkbookDocument.hpp"
#include "check.hpp"
#include <fstream>
#include <iterator>
#include <random>
using bos::core::IGDCCodecBridge;

namespace {
std::vector<char> read_file(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
void write_file(const std::filesystem::path& p, const std::vector<char>& d) { std::ofstream(p, std::ios::binary).write(d.data(), static_cast<std::streamsize>(d.size())); }
} // namespace

TEST(word_round_trip) {
    bos::word::WordDocument a(std::string("Hello \xC3\xA9 \xFF\xFF\xFF\xFF\xFF world\0!", 21) + std::string(5000, '-'));
    a.metadata().title = "My title";
    const auto f = temp_file("w.bos");
    CHECK(IGDCCodecBridge::save_document(a, f));
    bos::word::WordDocument b;
    CHECK(IGDCCodecBridge::load_document(b, f));
    CHECK(b.buffer().str() == a.buffer().str());
    CHECK_EQ(b.metadata().title, "My title");
    bos::sheets::WorkbookDocument wrong;
    CHECK(!IGDCCodecBridge::load_document(wrong, f));
    CHECK(!std::filesystem::exists(f.string() + ".part"));
}

TEST(every_codec_round_trips) {
    std::mt19937 gen(7);
    for (size_t n : {1U, 3U, 300U, 70000U}) {
        for (int kind = 0; kind < 3; ++kind) {
            std::vector<uint8_t> raw(n);
            for (auto& b : raw) b = static_cast<uint8_t>(kind == 0 ? 255 : kind == 1 ? gen() : gen() % 3 + 254);
            bos::core::PayloadCodec used{};
            const auto packed = IGDCCodecBridge::compress(raw, bos::core::DocumentType::Sheets, used);
            CHECK(IGDCCodecBridge::decompress(packed, raw.size(), used) == raw);
        }
    }
}

TEST(damaged_files_are_refused) {
    bos::word::WordDocument a(std::string("Some text that matters. ") + std::string(400, 'x'));
    const auto f = temp_file("d.bos");
    CHECK(IGDCCodecBridge::save_document(a, f));
    const auto good = read_file(f);
    const auto payload_end = 32 + IGDCCodecBridge::read_header(f)->compressed_byte_size;
    int accepted = 0;
    for (size_t i = 0; i < payload_end; ++i) {
        if (i == 5) continue; // The flags are informational
        auto bad = good;
        bad[i] = static_cast<char>(bad[i] ^ 0x41);
        write_file(f, bad);
        bos::word::WordDocument b("before");
        if (IGDCCodecBridge::load_document(b, f)) ++accepted;
        else CHECK_EQ(b.buffer().str(), "before");
    }
    CHECK_EQ(accepted, 0);
    for (size_t n = 0; n < payload_end; n += 7) {
        write_file(f, {good.begin(), good.begin() + static_cast<ptrdiff_t>(n)});
        bos::word::WordDocument b;
        CHECK(!IGDCCodecBridge::load_document(b, f));
    }
}

TEST(workbook_round_trip_has_no_size_limit) {
    bos::sheets::WorkbookDocument a;
    a.workbook().sheet_at(0).store.set_number(0, 0, 0.1);
    a.workbook().sheet_at(0).store.set_string(200, 50000, "far away");
    (void)a.workbook().add_sheet("Two");
    a.workbook().sheet_at(1).store.set_number(3, 1500, -7);
    a.formulas()["1:0:0"] = "=D1501*2";
    a.number_formats()["0:0:0"] = {bos::sheets::NumberStyleKind::Currency, 3, '$'};
    a.properties()["frozen"] = "1:2";
    const auto f = temp_file("s.bos");
    CHECK(IGDCCodecBridge::save_document(a, f));
    bos::sheets::WorkbookDocument b;
    CHECK(IGDCCodecBridge::load_document(b, f));
    CHECK(b.workbook().sheets()[0].store.get_cell(200, 50000) == bos::sheets::CellValue(std::string("far away")));
    CHECK(b.workbook().sheets()[1].store.get_cell(3, 1500) == bos::sheets::CellValue(-7.0));
    CHECK_EQ(b.workbook().sheets()[1].name, "Two");
    CHECK_EQ(b.formulas()["1:0:0"], "=D1501*2");
    CHECK_EQ(static_cast<int>(b.number_formats()["0:0:0"].decimal_places), 3);
    CHECK_EQ(b.properties()["frozen"], "1:2");
}

TEST(slides_keep_geometry) {
    bos::slides::SlideDeckDocument a;
    auto& s = a.add_slide("One");
    s.add_textbox({12.5f, 30}, {400, 90}, "text");
    s.elements[0].control_points = {{1, 2}, {3, 4}};
    s.props["notes"] = "say this";
    a.properties()["theme"] = "2";
    bos::slides::SlideDeckDocument b;
    CHECK(b.deserialize_raw(a.serialize_raw()));
    const auto& e = b.slides()[0].elements[0];
    CHECK_EQ(e.position.x, 12.5f);
    CHECK_EQ(e.size.x, 400.0f);
    CHECK_EQ(e.control_points[1].y, 4.0f);
    CHECK_EQ(b.slides()[0].props.at("notes"), "say this");
    CHECK_EQ(b.properties()["theme"], "2");
}

TEST(old_files_still_open) {
    // Bytes as version 3.18 wrote them
    bos::core::ByteWriter slides;
    slides.bytes("BOS_SLD1"); slides.u32(1); slides.str("Old"); slides.u8(1); slides.u32(300); slides.u32(1); slides.u8(1); slides.u32(0xFFFFFFFF); slides.str("text");
    bos::slides::SlideDeckDocument deck;
    CHECK(deck.deserialize_raw(slides.take()));
    CHECK_EQ(deck.slides()[0].elements[0].content, "text");

    bos::core::ByteWriter mail;
    mail.bytes("BOS_MAL1"); mail.u8(0); mail.u32(1);
    for (const char* f : {"<1@x>", "", "<1@x>", "a@x", "b@x", "Hi", "Body"}) mail.str(f);
    bos::mail::MailStoreDocument store;
    CHECK(store.deserialize_raw(mail.take()));
    CHECK_EQ(store.messages()[0].subject, "Hi");

    bos::core::ByteWriter book;
    book.bytes("BOS_WB01"); book.u32(1); book.u32(0); book.str("Sheet1"); book.u32(1); book.u32(0); book.u32(0); book.u8(1); book.f64(4.5); book.u32(0);
    bos::sheets::WorkbookDocument wb;
    CHECK(wb.deserialize_raw(book.take()));
    CHECK(wb.workbook().active_sheet().store.get_cell(0, 0) == bos::sheets::CellValue(4.5));
}

TEST(mail_store_round_trip_and_encryption) {
    bos::mail::MailStoreDocument a;
    bos::mail::MailMessage m;
    m.message_id = "<1@x>"; m.from = "Ann <ann@x.org>"; m.to = "b@y.org"; m.cc = "c@y.org"; m.bcc = "hidden@y.org"; m.subject = "Plans"; m.body_plain = "Top secret plans";
    m.timestamp_unix_ms = 1767225600000ULL; m.is_read = true; m.attachments.push_back({"a.bin", "application/octet-stream", {0, 1, 255}}); m.props["star"] = "1";
    a.add_message(m);
    bos::mail::MailStoreDocument plain;
    CHECK(plain.deserialize_raw(a.serialize_raw()));
    const auto& r = plain.messages()[0];
    CHECK(r.is_read && r.attachments[0].data == m.attachments[0].data && r.props.at("star") == "1");
    CHECK_EQ(r.cc + r.bcc, "c@y.orghidden@y.org");
    CHECK_EQ(r.timestamp_unix_ms, m.timestamp_unix_ms);

    a.set_encryption_key("correct horse");
    const auto f = temp_file("m.bos");
    if (!bos::core::CryptoBox::available()) { CHECK(!IGDCCodecBridge::save_document(a, f)); return; } // Never in the clear
    CHECK(IGDCCodecBridge::save_document(a, f));
    const auto bytes = read_file(f);
    const std::string all(bytes.begin(), bytes.end());
    CHECK(all.find("secret") == std::string::npos && all.find("ann@") == std::string::npos);
    CHECK((IGDCCodecBridge::read_header(f)->flags & 2) != 0);
    bos::mail::MailStoreDocument b;
    CHECK(!IGDCCodecBridge::load_document(b, f));
    b.set_encryption_key("wrong");
    CHECK(!IGDCCodecBridge::load_document(b, f));
    b.set_encryption_key("correct horse");
    CHECK(IGDCCodecBridge::load_document(b, f));
    CHECK_EQ(b.messages()[0].body_plain, "Top secret plans");
    CHECK(a.serialize_raw() != a.serialize_raw()); // Fresh salt and nonce every time
}
