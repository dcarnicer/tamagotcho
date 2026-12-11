// Native tests for the deck catalog parser (src/catalog). The first two
// fixtures are verbatim `tamagotcho-pack catalog` output (catalog format v2) for
// two copies of the builder's fixtures/mini.tgc (deck name "JLPT N5"), without
// and with --base-url.
#include <unity.h>

#include <cstring>
#include <string>

#include "catalog/Catalog.h"

using namespace tgc;

namespace {

const char* kDefaultUrl =
    "https://github.com/dcarnicer/tamagotcho/releases/download/decks-v2/catalog-v2.txt";

const char* kBuilderBare =
    "#tangocho-catalog\t2\n"
    "# name\ttitle\tlang\tcards\tbytes\tsha256\turl\n"
    "n5-en\tJLPT N5\ten\t3\t6732\tdc4b83c07f8cdca6cccbe77306936d340a4404dd6dff57ad38febfadf83eee75"
    "\tn5-en.tgc\n"
    "n5-es-strokes\tJLPT N5\ten\t3\t6732"
    "\tdc4b83c07f8cdca6cccbe77306936d340a4404dd6dff57ad38febfadf83eee75\tn5-es-strokes.tgc\n";

const char* kBuilderAbsolute =
    "#tangocho-catalog\t2\n"
    "# name\ttitle\tlang\tcards\tbytes\tsha256\turl\n"
    "n5-en\tJLPT N5\ten\t3\t6732\tdc4b83c07f8cdca6cccbe77306936d340a4404dd6dff57ad38febfadf83eee75"
    "\thttps://github.com/dcarnicer/tamagotcho/releases/download/v0.3.0/n5-en.tgc\n"
    "n5-es-strokes\tJLPT N5\ten\t3\t6732"
    "\tdc4b83c07f8cdca6cccbe77306936d340a4404dd6dff57ad38febfadf83eee75"
    "\thttps://github.com/dcarnicer/tamagotcho/releases/download/v0.3.0/n5-es-strokes.tgc\n";

// What the decks release published before catalog v2 (`catalog.txt`, no title).
const char* kCatalogV1 =
    "#tangocho-catalog\t1\n"
    "# name\tlang\tcards\tbytes\tsha256\turl\n"
    "n5-en\ten\t3\t6732\tdc4b83c07f8cdca6cccbe77306936d340a4404dd6dff57ad38febfadf83eee75\tn5-en.tgc\n";

const char* kSha = "dc4b83c07f8cdca6cccbe77306936d340a4404dd6dff57ad38febfadf83eee75";

CatalogParse parse(const std::string& text, const char* url = kDefaultUrl) {
    return parseCatalog(text.data(), text.size(), url);
}

const char* kTag = "#tangocho-catalog\t2\n";

// A header plus one record built from the given fields.
std::string withRecord(const std::string& record) { return std::string(kTag) + record + "\n"; }

std::string record(const std::string& name, const std::string& lang = "en",
                   const std::string& cards = "79", const std::string& bytes = "703123",
                   const std::string& sha = kSha, const std::string& url = "x.tgc",
                   const std::string& title = "JLPT N5") {
    return name + "\t" + title + "\t" + lang + "\t" + cards + "\t" + bytes + "\t" + sha + "\t" +
           url;
}

// A record with the given title and valid other fields.
std::string titled(const std::string& title) {
    return record("a", "en", "79", "703123", kSha, "x.tgc", title);
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_builder_output_bare_urls() {
    const CatalogParse r = parse(kBuilderBare);
    TEST_ASSERT_EQUAL(static_cast<int>(CatalogError::Ok), static_cast<int>(r.error));
    TEST_ASSERT_EQUAL(2, r.version);
    TEST_ASSERT_EQUAL(0u, r.skipped);
    TEST_ASSERT_FALSE(r.truncated);
    TEST_ASSERT_EQUAL(2u, r.entries.size());
    const CatalogEntry& a = r.entries[0];
    TEST_ASSERT_EQUAL_STRING("n5-en", a.name.c_str());
    TEST_ASSERT_EQUAL_STRING("JLPT N5", a.title.c_str());
    TEST_ASSERT_EQUAL_STRING("JLPT N5", catalogDisplayName(a).c_str());
    TEST_ASSERT_EQUAL_STRING("en", a.lang.c_str());
    TEST_ASSERT_EQUAL_UINT32(3, a.cards);
    TEST_ASSERT_EQUAL_UINT32(6732, a.bytes);
    TEST_ASSERT_EQUAL_HEX8(0xdc, a.sha256[0]);
    TEST_ASSERT_EQUAL_HEX8(0x4b, a.sha256[1]);
    TEST_ASSERT_EQUAL_HEX8(0x75, a.sha256[31]);
    // A bare file name is resolved next to the catalog itself.
    TEST_ASSERT_EQUAL_STRING(
        "https://github.com/dcarnicer/tamagotcho/releases/download/decks-v2/n5-en.tgc", a.url.c_str());
    TEST_ASSERT_EQUAL_STRING("n5-es-strokes", r.entries[1].name.c_str());
    TEST_ASSERT_EQUAL_STRING(
        "https://github.com/dcarnicer/tamagotcho/releases/download/decks-v2/n5-es-strokes.tgc",
        r.entries[1].url.c_str());
}

void test_builder_output_absolute_urls() {
    const CatalogParse r = parse(kBuilderAbsolute);
    TEST_ASSERT_EQUAL(static_cast<int>(CatalogError::Ok), static_cast<int>(r.error));
    TEST_ASSERT_EQUAL(2u, r.entries.size());
    TEST_ASSERT_EQUAL_STRING("https://github.com/dcarnicer/tamagotcho/releases/download/v0.3.0/n5-en.tgc",
                             r.entries[0].url.c_str());
}

void test_comments_blank_lines_crlf_and_bom() {
    const std::string text = std::string("\xEF\xBB\xBF") + "#tangocho-catalog\t2\r\n" + "\r\n" +
                             "# a comment\r\n" + "   \r\n" + record("a") + "\r\n" + "#another\r\n" +
                             record("b") + "   ";  // no final newline, trailing spaces
    const CatalogParse r = parse(text);
    TEST_ASSERT_EQUAL(static_cast<int>(CatalogError::Ok), static_cast<int>(r.error));
    TEST_ASSERT_EQUAL(2u, r.entries.size());
    TEST_ASSERT_EQUAL_STRING("a", r.entries[0].name.c_str());
    TEST_ASSERT_EQUAL_STRING("b", r.entries[1].name.c_str());
    TEST_ASSERT_EQUAL_STRING(
        "https://github.com/dcarnicer/tamagotcho/releases/download/decks-v2/x.tgc",
        r.entries[1].url.c_str());
}

void test_leading_blank_lines_before_tag() {
    const CatalogParse r = parse("\n\n#tangocho-catalog\t2\n" + record("a") + "\n");
    TEST_ASSERT_EQUAL(static_cast<int>(CatalogError::Ok), static_cast<int>(r.error));
    TEST_ASSERT_EQUAL(1u, r.entries.size());
}

void test_rejects_non_catalogs() {
    TEST_ASSERT_EQUAL(static_cast<int>(CatalogError::NotACatalog),
                      static_cast<int>(parse("").error));
    TEST_ASSERT_EQUAL(static_cast<int>(CatalogError::NotACatalog),
                      static_cast<int>(parse("\n\n  \n").error));
    TEST_ASSERT_EQUAL(static_cast<int>(CatalogError::NotACatalog),
                      static_cast<int>(parse("<!DOCTYPE html><html>Not Found</html>").error));
    // The tag must be the first non-blank line, TAB-separated, with a number.
    TEST_ASSERT_EQUAL(static_cast<int>(CatalogError::NotACatalog),
                      static_cast<int>(parse("# hello\n#tangocho-catalog\t2\n").error));
    TEST_ASSERT_EQUAL(static_cast<int>(CatalogError::NotACatalog),
                      static_cast<int>(parse("#tangocho-catalog 2\n").error));
    TEST_ASSERT_EQUAL(static_cast<int>(CatalogError::NotACatalog),
                      static_cast<int>(parse("#tangocho-catalog\tv2\n").error));
    TEST_ASSERT_EQUAL(static_cast<int>(CatalogError::NotACatalog),
                      static_cast<int>(parse("#tangocho-catalog\t\n").error));
    TEST_ASSERT_EQUAL(static_cast<int>(CatalogError::NotACatalog),
                      static_cast<int>(parseCatalog(nullptr, 10, kDefaultUrl).error));
}

void test_rejects_unknown_versions() {
    TEST_ASSERT_EQUAL(2, kCatalogVersion);
    CatalogParse r = parse("#tangocho-catalog\t3\n" + record("a") + "\n");
    TEST_ASSERT_EQUAL(static_cast<int>(CatalogError::UnsupportedVersion), static_cast<int>(r.error));
    TEST_ASSERT_EQUAL(3, r.version);
    TEST_ASSERT_EQUAL(0u, r.entries.size());
    r = parse("#tangocho-catalog\t0\n");
    TEST_ASSERT_EQUAL(static_cast<int>(CatalogError::UnsupportedVersion), static_cast<int>(r.error));
}

// No backward compatibility: a v1 catalog (no title column) is refused as a
// whole, with its version so the caller can say "old format".
void test_rejects_catalog_v1() {
    CatalogParse r = parse(kCatalogV1);
    TEST_ASSERT_EQUAL(static_cast<int>(CatalogError::UnsupportedVersion), static_cast<int>(r.error));
    TEST_ASSERT_EQUAL(1, r.version);
    TEST_ASSERT_TRUE(r.version < kCatalogVersion);
    TEST_ASSERT_EQUAL(0u, r.entries.size());
    TEST_ASSERT_EQUAL(0u, r.skipped);
    // A v1 record under a v2 tag has one field too few: skipped.
    const std::string v1Record =
        "n5-en\ten\t3\t6732\tdc4b83c07f8cdca6cccbe77306936d340a4404dd6dff57ad38febfadf83eee75\tn5-en.tgc";
    r = parse(withRecord(v1Record));
    TEST_ASSERT_EQUAL(static_cast<int>(CatalogError::NoValidEntries), static_cast<int>(r.error));
    TEST_ASSERT_EQUAL(1u, r.skipped);
}

void test_empty_catalog_is_ok() {
    const CatalogParse r =
        parse("#tangocho-catalog\t2\n# name\ttitle\tlang\tcards\tbytes\tsha256\turl\n");
    TEST_ASSERT_EQUAL(static_cast<int>(CatalogError::Ok), static_cast<int>(r.error));
    TEST_ASSERT_EQUAL(0u, r.entries.size());
    TEST_ASSERT_EQUAL(0u, r.skipped);
}

void test_skips_invalid_records() {
    const std::string bad[] = {
        // field count
        "a\tJLPT N5\ten\t79\t703123\t" + std::string(kSha),
        record("a") + "\textra",
        record("a") + "\t",
        // title: over 64 bytes (65 ASCII; 22 three-byte kanji = 66), controls, bad UTF-8
        titled(std::string(65, 't')),
        titled([] {
            std::string k;
            for (int i = 0; i < 22; ++i) k += "\xE6\xBC\xA2";  // U+6F22
            return k;
        }()),
        titled("JLPT\x01N5"), titled("JLPT\x7FN5"), titled("JLPT\rN5"),
        titled("caf\xC3"),              // cut-off sequence
        titled("caf\xA9"),              // lone continuation byte
        titled("\xC0\xAF"),             // overlong '/'
        titled("\xE0\x80\xAF"),         // overlong '/'
        titled("\xED\xA0\x80"),         // surrogate U+D800
        titled("\xF4\x90\x80\x80"),     // past U+10FFFF
        titled("\xF5\x80\x80\x80"), titled("\xFF"),
        // unsafe names
        record(""), record("../evil"), record(".hidden"), record("a/b"), record("a\\b"),
        record("a b"), record("a..b"), record("a."), record(std::string(44, 'n')),
        record("caf\xC3\xA9"),
        // lang
        record("a", "e n"), record("a", "toolonglang"),
        // numbers
        record("a", "en", "0"), record("a", "en", "-1"), record("a", "en", "+5"),
        record("a", "en", ""), record("a", "en", "65536"), record("a", "en", "7x"),
        record("a", "en", "79", "63"), record("a", "en", "79", "5242881"),
        record("a", "en", "79", "99999999999"), record("a", "en", "79", " 100"),
        // digest
        record("a", "en", "79", "703123", std::string(kSha).substr(0, 63)),
        record("a", "en", "79", "703123", std::string(kSha) + "0"),
        record("a", "en", "79", "703123", "zz" + std::string(kSha).substr(2)),
        // url
        record("a", "en", "79", "703123", kSha, ""),
        record("a", "en", "79", "703123", kSha, "packs/a.tgc"),
        record("a", "en", "79", "703123", kSha, "../a.tgc"),
        record("a", "en", "79", "703123", kSha, ".."),
        record("a", "en", "79", "703123", kSha, "/a.tgc"),
        record("a", "en", "79", "703123", kSha, "ftp://example.com/a.tgc"),
        record("a", "en", "79", "703123", kSha, "https://"),
        record("a", "en", "79", "703123", kSha, "https://:443/a.tgc"),
        record("a", "en", "79", "703123", kSha, "https://exa mple.com/a.tgc"),
        record("a", "en", "79", "703123", kSha, "a.tgc?x=1"),
        record("a", "en", "79", "703123", kSha, "javascript:alert(1)"),
    };
    for (const std::string& line : bad) {
        const CatalogParse r = parse(withRecord(line));
        TEST_ASSERT_EQUAL_MESSAGE(static_cast<int>(CatalogError::NoValidEntries),
                                  static_cast<int>(r.error), line.c_str());
        TEST_ASSERT_EQUAL_MESSAGE(1u, r.skipped, line.c_str());
        TEST_ASSERT_EQUAL_MESSAGE(0u, r.entries.size(), line.c_str());
    }
}

void test_one_bad_record_does_not_hide_the_rest() {
    const std::string text = std::string(kTag) + record("../evil") + "\n" + record("good") +
                             "\n" + record("good") + "\n";  // duplicate name skipped too
    const CatalogParse r = parse(text);
    TEST_ASSERT_EQUAL(static_cast<int>(CatalogError::Ok), static_cast<int>(r.error));
    TEST_ASSERT_EQUAL(1u, r.entries.size());
    TEST_ASSERT_EQUAL_STRING("good", r.entries[0].name.c_str());
    TEST_ASSERT_EQUAL(2u, r.skipped);
}

// "n5-en" and "N5-EN" are one file on the card (FAT): the first row keeps the
// name, the later one (even with another digest) is a duplicate and skipped.
void test_duplicate_names_ignore_case() {
    const std::string other = "DC4B83C07F8CDCA6CCCBE77306936D340A4404DD6DFF57AD38FEBFADF83EEE75";
    const std::string text = std::string(kTag) + record("n5-en") + "\n" +
                             record("N5-EN", "en", "79", "703123", other) + "\n" +
                             record("n5-En", "en", "79", "703123", other) + "\n" +
                             record("n5-es") + "\n";
    const CatalogParse r = parse(text);
    TEST_ASSERT_EQUAL(static_cast<int>(CatalogError::Ok), static_cast<int>(r.error));
    TEST_ASSERT_EQUAL(2u, r.entries.size());
    TEST_ASSERT_EQUAL_STRING("n5-en", r.entries[0].name.c_str());
    TEST_ASSERT_EQUAL_STRING("n5-es", r.entries[1].name.c_str());
    TEST_ASSERT_EQUAL(2u, r.skipped);
}

void test_accepts_edge_values() {
    const std::string upper = "DC4B83C07F8CDCA6CCCBE77306936D340A4404DD6DFF57AD38FEBFADF83EEE75";
    const CatalogParse r = parse(withRecord(record(std::string(43, 'n'), "", "65535", "5242880", upper,
                                                   "http://192.168.1.10:8000/packs/n.tgc",
                                                   std::string(64, 't'))));
    TEST_ASSERT_EQUAL(static_cast<int>(CatalogError::Ok), static_cast<int>(r.error));
    TEST_ASSERT_EQUAL(1u, r.entries.size());
    TEST_ASSERT_EQUAL_STRING(std::string(64, 't').c_str(), r.entries[0].title.c_str());
    TEST_ASSERT_EQUAL_STRING("", r.entries[0].lang.c_str());
    TEST_ASSERT_EQUAL_UINT32(65535, r.entries[0].cards);
    TEST_ASSERT_EQUAL_UINT32(5242880, r.entries[0].bytes);
    TEST_ASSERT_EQUAL_HEX8(0xdc, r.entries[0].sha256[0]);
    TEST_ASSERT_EQUAL_STRING("http://192.168.1.10:8000/packs/n.tgc", r.entries[0].url.c_str());
}

// Titles: spaces, UTF-8 (2-, 3- and 4-byte sequences) and empty are kept as
// they are; an empty title shows the file name.
void test_titles() {
    const std::string utf8 = "J\xC5\x8Dy\xC5\x8D \xE6\xBC\xA2\xE5\xAD\x97 \xF0\x9F\x80\x84";
    const std::string text = std::string(kTag) +
                             record("a", "en", "79", "703123", kSha, "x.tgc", "Joyo kanji") + "\n" +
                             record("b", "en", "79", "703123", kSha, "x.tgc", utf8) + "\n" +
                             record("c", "en", "79", "703123", kSha, "x.tgc", "") + "\n" +
                             record("d", "en", "79", "703123", kSha, "x.tgc", " #1 ") + "\n";
    const CatalogParse r = parse(text);
    TEST_ASSERT_EQUAL(static_cast<int>(CatalogError::Ok), static_cast<int>(r.error));
    TEST_ASSERT_EQUAL(0u, r.skipped);
    TEST_ASSERT_EQUAL(4u, r.entries.size());
    TEST_ASSERT_EQUAL_STRING("Joyo kanji", r.entries[0].title.c_str());
    TEST_ASSERT_EQUAL_STRING(utf8.c_str(), r.entries[1].title.c_str());
    TEST_ASSERT_EQUAL_STRING("", r.entries[2].title.c_str());
    TEST_ASSERT_EQUAL_STRING("c", catalogDisplayName(r.entries[2]).c_str());
    TEST_ASSERT_EQUAL_STRING(" #1 ", r.entries[3].title.c_str());
    TEST_ASSERT_EQUAL_STRING(" #1 ", catalogDisplayName(r.entries[3]).c_str());

    TEST_ASSERT_TRUE(catalogTitleIsValid("", 0));
    TEST_ASSERT_TRUE(catalogTitleIsValid(nullptr, 0));
    TEST_ASSERT_FALSE(catalogTitleIsValid(nullptr, 3));
    TEST_ASSERT_TRUE(catalogTitleIsValid("JLPT N5", 7));
    TEST_ASSERT_FALSE(catalogTitleIsValid("JLPT\tN5", 8));
    // The cap counts bytes: 21 kanji are 63 bytes, 22 are 66.
    std::string k;
    for (int i = 0; i < 21; ++i) k += "\xE6\xBC\xA2";
    TEST_ASSERT_TRUE(catalogTitleIsValid(k.data(), k.size()));
    k += "\xE6\xBC\xA2";
    TEST_ASSERT_FALSE(catalogTitleIsValid(k.data(), k.size()));
    // A length that cuts a sequence is refused even if the bytes go on.
    TEST_ASSERT_FALSE(catalogTitleIsValid("\xE6\xBC\xA2", 2));
}

void test_caps_the_entry_count() {
    std::string text = kTag;
    for (int i = 0; i < 40; ++i) text += record("deck" + std::to_string(i)) + "\n";
    const CatalogParse r = parse(text);
    TEST_ASSERT_EQUAL(static_cast<int>(CatalogError::Ok), static_cast<int>(r.error));
    TEST_ASSERT_EQUAL(kCatalogMaxEntries, r.entries.size());
    TEST_ASSERT_TRUE(r.truncated);
    TEST_ASSERT_EQUAL_STRING("deck0", r.entries[0].name.c_str());
}

void test_resolve_urls() {
    std::string out = "untouched";
    TEST_ASSERT_TRUE(resolveCatalogUrl("https://example.com/a/b/catalog.txt?x=1#f", "n5.tgc", &out));
    TEST_ASSERT_EQUAL_STRING("https://example.com/a/b/n5.tgc", out.c_str());
    TEST_ASSERT_TRUE(resolveCatalogUrl("https://example.com", "n5.tgc", &out));
    TEST_ASSERT_EQUAL_STRING("https://example.com/n5.tgc", out.c_str());
    TEST_ASSERT_TRUE(resolveCatalogUrl("http://example.com:8080?q", "n5.tgc", &out));
    TEST_ASSERT_EQUAL_STRING("http://example.com:8080/n5.tgc", out.c_str());
    TEST_ASSERT_TRUE(resolveCatalogUrl("https://example.com/dir/", "n5.tgc", &out));
    TEST_ASSERT_EQUAL_STRING("https://example.com/dir/n5.tgc", out.c_str());
    // Absolute references are kept whatever the base is.
    TEST_ASSERT_TRUE(resolveCatalogUrl("", "https://cdn.example.com/x.tgc", &out));
    TEST_ASSERT_EQUAL_STRING("https://cdn.example.com/x.tgc", out.c_str());
    // A bare name needs a usable base; paths and other schemes are refused.
    out = "untouched";
    TEST_ASSERT_FALSE(resolveCatalogUrl("", "n5.tgc", &out));
    TEST_ASSERT_FALSE(resolveCatalogUrl("file:///tmp/catalog.txt", "n5.tgc", &out));
    TEST_ASSERT_FALSE(resolveCatalogUrl("https://example.com/c.txt", "sub/n5.tgc", &out));
    TEST_ASSERT_FALSE(resolveCatalogUrl("https://example.com/c.txt", "HTTPS://x/y", &out));
    TEST_ASSERT_EQUAL_STRING("untouched", out.c_str());
    // Over-long results are refused.
    const std::string longBase = "https://example.com/" + std::string(1000, 'p') + "/c.txt";
    TEST_ASSERT_FALSE(resolveCatalogUrl(longBase, std::string(40, 'n') + ".tgc", &out));
}

void test_helpers() {
    TEST_ASSERT_TRUE(catalogNameIsSafe("n5-en_strokes.v2", 16));
    TEST_ASSERT_FALSE(catalogNameIsSafe("n5", 0));
    TEST_ASSERT_FALSE(catalogNameIsSafe(nullptr, 3));
    TEST_ASSERT_FALSE(catalogNameIsSafe(".n5", 3));
    TEST_ASSERT_FALSE(catalogNameIsSafe("n5..x", 5));
    // "x." would be saved as "x..tgc", which the portal cannot delete.
    TEST_ASSERT_FALSE(catalogNameIsSafe("x.", 2));
    TEST_ASSERT_TRUE(catalogNameIsSafe("x.v2", 4));
    uint8_t d[32];
    TEST_ASSERT_TRUE(parseSha256Hex(kSha, 64, d));
    TEST_ASSERT_EQUAL_HEX8(0x38, d[24]);
    TEST_ASSERT_FALSE(parseSha256Hex(kSha, 63, d));
    TEST_ASSERT_TRUE(isHttpUrl("http://a"));
    TEST_ASSERT_TRUE(isHttpUrl("https://a:1/b?c#d"));
    TEST_ASSERT_FALSE(isHttpUrl("https://"));
    TEST_ASSERT_FALSE(isHttpUrl("https://a\tb"));
    TEST_ASSERT_FALSE(isHttpUrl("mailto:x@y"));
    TEST_ASSERT_EQUAL_STRING("not a catalog", catalogErrorString(CatalogError::NotACatalog));
}

void test_lang_matches() {
    TEST_ASSERT_TRUE(catalogLangMatches("es", "es"));
    TEST_ASSERT_TRUE(catalogLangMatches("ES", "es"));
    TEST_ASSERT_TRUE(catalogLangMatches("es-MX", "es"));
    TEST_ASSERT_TRUE(catalogLangMatches("es_419", "es"));
    TEST_ASSERT_TRUE(catalogLangMatches("en", "en-GB"));
    TEST_ASSERT_FALSE(catalogLangMatches("en", "es"));
    TEST_ASSERT_FALSE(catalogLangMatches("est", "es"));  // a prefix is not a match
    TEST_ASSERT_FALSE(catalogLangMatches("e", "es"));
    TEST_ASSERT_FALSE(catalogLangMatches("", "es"));
    TEST_ASSERT_FALSE(catalogLangMatches("-es", "es"));
    TEST_ASSERT_FALSE(catalogLangMatches("es", ""));
    TEST_ASSERT_FALSE(catalogLangMatches("es", nullptr));
}

// Names of the entries, in order, joined with ','.
static std::string names(const std::vector<CatalogEntry>& v) {
    std::string out;
    for (const CatalogEntry& e : v) out += (out.empty() ? "" : ",") + e.name;
    return out;
}

void test_order_for_lang() {
    const std::string text = std::string(kTag) + record("n5-en", "en") + "\n" +
                             record("n5-es", "es") + "\n" + record("n4-en", "en") + "\n" +
                             record("n5-fr", "fr") + "\n" + record("n4-es", "ES") + "\n" +
                             record("misc", "") + "\n" + record("n3-es", "es-MX") + "\n";
    const CatalogParse r = parse(text);
    TEST_ASSERT_EQUAL(7u, r.entries.size());

    // The UI language first, everything else after it; both in catalog order.
    std::vector<CatalogEntry> v = r.entries;
    orderCatalogForLang(v, "es");
    TEST_ASSERT_EQUAL_STRING("n5-es,n4-es,n3-es,n5-en,n4-en,n5-fr,misc", names(v).c_str());
    v = r.entries;
    orderCatalogForLang(v, "en");
    TEST_ASSERT_EQUAL_STRING("n5-en,n4-en,n5-es,n5-fr,n4-es,misc,n3-es", names(v).c_str());
    // A record keeps its fields when it moves.
    TEST_ASSERT_EQUAL_STRING("n4-en", v[1].name.c_str());
    TEST_ASSERT_EQUAL_STRING("en", v[1].lang.c_str());
    TEST_ASSERT_EQUAL_STRING("https://github.com/dcarnicer/tamagotcho/releases/download/decks-v2/x.tgc",
                             v[1].url.c_str());

    // No deck in the UI language, or no language at all: the catalog order.
    v = r.entries;
    orderCatalogForLang(v, "pt");
    TEST_ASSERT_EQUAL_STRING("n5-en,n5-es,n4-en,n5-fr,n4-es,misc,n3-es", names(v).c_str());
    orderCatalogForLang(v, nullptr);
    TEST_ASSERT_EQUAL_STRING("n5-en,n5-es,n4-en,n5-fr,n4-es,misc,n3-es", names(v).c_str());
    // Ordering twice changes nothing; an empty list is fine.
    orderCatalogForLang(v, "es");
    orderCatalogForLang(v, "es");
    TEST_ASSERT_EQUAL_STRING("n5-es,n4-es,n3-es,n5-en,n4-en,n5-fr,misc", names(v).c_str());
    std::vector<CatalogEntry> none;
    orderCatalogForLang(none, "es");
    TEST_ASSERT_EQUAL(0u, none.size());
}

void test_deck_state() {
    TEST_ASSERT_EQUAL(static_cast<int>(DeckState::New),
                      static_cast<int>(catalogDeckState(false, 0, 703123)));
    // A missing file's size is meaningless, even when it happens to match.
    TEST_ASSERT_EQUAL(static_cast<int>(DeckState::New),
                      static_cast<int>(catalogDeckState(false, 703123, 703123)));
    TEST_ASSERT_EQUAL(static_cast<int>(DeckState::OnDevice),
                      static_cast<int>(catalogDeckState(true, 703123, 703123)));
    TEST_ASSERT_EQUAL(static_cast<int>(DeckState::Update),
                      static_cast<int>(catalogDeckState(true, 703122, 703123)));
    TEST_ASSERT_EQUAL(static_cast<int>(DeckState::Update),
                      static_cast<int>(catalogDeckState(true, 0, 703123)));
}

void test_deck_state_digest() {
    uint8_t local[32] = {};
    uint8_t catalog[32] = {};
    for (size_t i = 0; i < sizeof local; ++i) {
        local[i] = static_cast<uint8_t>(i);
        catalog[i] = static_cast<uint8_t>(i);
    }

    // A missing file is New whatever the digests say.
    TEST_ASSERT_EQUAL(static_cast<int>(DeckState::New),
                      static_cast<int>(catalogDeckState(false, 703123, 703123, local, catalog)));
    // Same size and digest: the catalog build is installed.
    TEST_ASSERT_EQUAL(static_cast<int>(DeckState::OnDevice),
                      static_cast<int>(catalogDeckState(true, 703123, 703123, local, catalog)));
    // Same size, other digest: a same-size rebuild is an update.
    catalog[31] ^= 1;
    TEST_ASSERT_EQUAL(static_cast<int>(DeckState::Update),
                      static_cast<int>(catalogDeckState(true, 703123, 703123, local, catalog)));
    // Another size is an update even with matching digests.
    catalog[31] ^= 1;
    TEST_ASSERT_EQUAL(static_cast<int>(DeckState::Update),
                      static_cast<int>(catalogDeckState(true, 703122, 703123, local, catalog)));
    // Without a local digest (hash failure) or a catalog digest, fall back to
    // the size-only answer: never a false update.
    TEST_ASSERT_EQUAL(static_cast<int>(DeckState::OnDevice),
                      static_cast<int>(catalogDeckState(true, 703123, 703123, nullptr, catalog)));
    TEST_ASSERT_EQUAL(static_cast<int>(DeckState::OnDevice),
                      static_cast<int>(catalogDeckState(true, 703123, 703123, local, nullptr)));
    TEST_ASSERT_EQUAL(static_cast<int>(DeckState::OnDevice),
                      static_cast<int>(catalogDeckState(true, 703123, 703123, nullptr, nullptr)));
    // The size-only overload keeps the old behaviour.
    TEST_ASSERT_EQUAL(static_cast<int>(DeckState::OnDevice),
                      static_cast<int>(catalogDeckState(true, 703123, 703123)));
    TEST_ASSERT_EQUAL(static_cast<int>(DeckState::Update),
                      static_cast<int>(catalogDeckState(true, 703124, 703123)));
}

void test_update_check_due() {
    // No real clock: never.
    TEST_ASSERT_FALSE(deckUpdateCheckDue(0, 0, true, 100));
    // Already checked today.
    TEST_ASSERT_FALSE(deckUpdateCheckDue(20000, 20000, true, 100));
    // External power: once a day, whatever the battery.
    TEST_ASSERT_TRUE(deckUpdateCheckDue(19999, 20000, true, 0));
    TEST_ASSERT_TRUE(deckUpdateCheckDue(0, 20000, true, -1));
    // Battery: never checked -> from 50 %, then once a week.
    TEST_ASSERT_TRUE(deckUpdateCheckDue(0, 20000, false, 50));
    TEST_ASSERT_FALSE(deckUpdateCheckDue(0, 20000, false, 49));
    TEST_ASSERT_FALSE(deckUpdateCheckDue(19994, 20000, false, 100));  // 6 days
    TEST_ASSERT_TRUE(deckUpdateCheckDue(19993, 20000, false, 50));    // 7 days
    TEST_ASSERT_FALSE(deckUpdateCheckDue(19993, 20000, false, 49));
    // A clock that went backwards does not trigger it.
    TEST_ASSERT_FALSE(deckUpdateCheckDue(20005, 20000, false, 100));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_builder_output_bare_urls);
    RUN_TEST(test_builder_output_absolute_urls);
    RUN_TEST(test_comments_blank_lines_crlf_and_bom);
    RUN_TEST(test_leading_blank_lines_before_tag);
    RUN_TEST(test_rejects_non_catalogs);
    RUN_TEST(test_rejects_unknown_versions);
    RUN_TEST(test_rejects_catalog_v1);
    RUN_TEST(test_empty_catalog_is_ok);
    RUN_TEST(test_skips_invalid_records);
    RUN_TEST(test_one_bad_record_does_not_hide_the_rest);
    RUN_TEST(test_duplicate_names_ignore_case);
    RUN_TEST(test_accepts_edge_values);
    RUN_TEST(test_titles);
    RUN_TEST(test_caps_the_entry_count);
    RUN_TEST(test_resolve_urls);
    RUN_TEST(test_helpers);
    RUN_TEST(test_lang_matches);
    RUN_TEST(test_order_for_lang);
    RUN_TEST(test_deck_state);
    RUN_TEST(test_deck_state_digest);
    RUN_TEST(test_update_check_due);
    return UNITY_END();
}
