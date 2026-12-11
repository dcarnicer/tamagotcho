#pragma once
// Reader for Tamagotcho packs (*.tgc), format v1 to v3. See docs/pack-format.md.
// Pure C++, no Arduino. By default caches the card table, the glyph table and
// the string pool in memory (obtained through a pluggable allocator, PSRAM on
// the StickS3); a board without PSRAM reads them on demand instead, through
// small caches (PackMemory::Streamed, docs/architecture.md "Memory"). Bitmaps
// and distractor lists are always read on demand through a PackSource, and
// v2's compressed bitmaps are decoded on the way (pack/Rle.h); so are v3's
// example words, whose strings are in the string pool.
#include <cstddef>
#include <cstdint>
#include <vector>

#include "pack/PackSource.h"
#include "pack/Rle.h"  // glyph and mask encoding constants, decoders

namespace tgc {

enum class PackError : uint8_t {
    Ok = 0,
    Io,           // source read failed
    BadMagic,
    BadVersion,
    BadHeader,    // header_size, counts or offsets inconsistent / out of bounds
    BadTable,     // card/glyph table content invalid
    NoMemory,
};

const char* packErrorString(PackError e);

struct Allocator {
    void* (*alloc)(size_t);
    void (*release)(void*);
};
// malloc/free.
Allocator defaultAllocator();

// How open() keeps the card table, the glyph table and the string pool.
enum class PackMemory : uint8_t {
    // In memory, from the allocator: NoMemory when they do not fit. About 110
    // bytes a card for the published decks (237 KB for the Joyo deck).
    InMemory,
    // Read on demand through the source, with small caches: about 6 KB, plus
    // 4 bytes a card (the code points) and 8 bytes per 32 glyphs (an index
    // of the glyph table), whatever the strings. For boards without PSRAM.
    Streamed,
    // InMemory, else Streamed when the allocator cannot provide the tables.
    InMemoryOrStreamed,
};

constexpr uint16_t kPackVersionMin = 1;  // oldest readable pack version
constexpr uint16_t kPackVersionMax = 3;  // newest readable pack version
constexpr uint32_t kPackHeaderSize = 64;     // v1, v2
constexpr uint32_t kPackHeaderSizeV3 = 80;   // v3: plus words_off and three reserved u32
constexpr uint32_t kWordEntrySize = 16;      // v3 word entry (a pack may store longer ones)
constexpr uint8_t kWordKindOn = 0;           // a word for the card's asked on'yomi
constexpr uint8_t kWordKindKun = 1;          // ... for its asked kun'yomi
constexpr uint32_t kCardSize = 32;
constexpr uint32_t kGlyphEntrySize = 16;
constexpr uint16_t kMaxStrokeCount = 255;  // per card; the card's strokes field is one byte
constexpr uint8_t kGlyphSetLarge = 0;
constexpr uint8_t kGlyphSetSmall = 1;
constexpr uint8_t kGlyphSetText = 2;
constexpr uint8_t kGlyphSetOption = 3;  // large text (reading answers)
constexpr uint8_t kCardFlagMeaningFallback = 0x01;

struct PackHeader {
    uint16_t version;
    uint16_t headerSize;
    uint32_t cardCount;
    uint32_t glyphCount;
    uint32_t cardsOff, glyphsOff, distractOff, stringsOff, stringsSize, glyphDataOff;
    uint32_t deckNameOff;
    char lang[5];  // NUL terminated
    uint8_t largePx, smallPx, textPx, textLineHeight, textAscent;
    uint8_t optionPx, optionLineHeight, optionAscent;  // set 3; 0 = absent
    uint32_t buildTime;
    uint32_t strokeOff;  // absolute offset of the stroke section; 0 = absent
    uint32_t wordsOff;   // v3: absolute offset of the example-words section; 0 = absent
};

struct Card {
    uint32_t codepoint;
    const char* meanings;  // "; " separated; never null
    const char* onyomi;    // "、" separated katakana; may be ""
    const char* kunyomi;   // "、" separated hiragana, '.' okurigana marker; may be ""
    uint32_t distractorOff;
    uint32_t distractorReadOff;  // 0 = use distractorOff
    uint8_t jlpt, grade, strokes, flags;
    uint16_t freq, level;
};

struct Glyph {
    uint32_t codepoint;
    uint8_t set, encoding, width, height;
    int8_t xOff, yOff;
    uint8_t advance;
    uint32_t dataOff;
};

// One stroke's mask: position/size inside the em square plus where its data
// lives in the file and how it is stored (see docs/pack-format.md).
struct Stroke {
    int8_t xOff, yOff;
    uint8_t w, h;
    uint8_t encoding;  // kMaskEnc*; always raw in a v1 pack
    uint16_t size;     // stored bytes at dataOff
    uint32_t dataOff;
};

// An example word of a card (v3; docs/pack-format.md "Example-words
// section"): a common word that uses the card's asked on'yomi or kun'yomi,
// for the learning mode's intro. Its characters are drawn from glyph set 2
// (kGlyphSetText) like any other text: the pack carries a set-2 glyph for
// each, kanji included. The strings live as long as a Card's (see PackReader).
struct ExampleWord {
    const char* word;     // as written, kanji and okurigana: "毎日", "食べる"
    const char* reading;  // in kana: "まいにち"
    const char* gloss;    // in the pack's language; "" when the pack has none
    uint8_t kind;         // kWordKindOn / kWordKindKun
    // The bytes of `reading` the card's kanji reads ("にち": 6, 6); both 0
    // when unknown (or when they would not fit `reading`).
    uint8_t readingStart, readingLen;
};

class PackReader {
public:
    PackReader() = default;
    ~PackReader() { close(); }
    PackReader(const PackReader&) = delete;
    PackReader& operator=(const PackReader&) = delete;

    // `src` must outlive the reader. On failure the reader stays closed. Every
    // mode validates the whole pack the same way.
    PackError open(PackSource& src, Allocator alloc = defaultAllocator(),
                   PackMemory mem = PackMemory::InMemory);
    void close();
    bool isOpen() const { return src_ != nullptr; }
    // True when the tables are read on demand (PackMemory::Streamed, or the
    // fallback of InMemoryOrStreamed).
    bool streamed() const { return stream_ != nullptr; }
    // Bytes the reader holds from its allocator (the tables, or the caches).
    size_t memoryBytes() const;

    const PackHeader& header() const { return hdr_; }
    uint32_t cardCount() const { return hdr_.cardCount; }
    uint32_t glyphCount() const { return hdr_.glyphCount; }
    const char* deckName() const { return str(hdr_.deckNameOff); }
    const Allocator& allocator() const { return alloc_; }

    // Lifetimes. Strings (str(), deckName() and a Card's three) point into the
    // string pool; when streamed, into a cache of the last kStringSlots strings
    // read, so such a pointer stays valid until that many other strings were
    // read (a card with text reads three). A Glyph pointer stays valid until
    // kGlyphBlockSlots other blocks of the glyph table were read. Copy what
    // must live longer. In memory, both live until close().
    static constexpr int kStringSlots = 16;
    static constexpr int kGlyphBlockSlots = 6;

    // False if idx is out of range (or, streamed, on a read error). With
    // `text` false the three strings are left "" (streamed, that saves three
    // reads): for passes over every card that need the numbers only.
    bool card(uint32_t idx, Card* out, bool text = true) const;
    // A card's code point, from memory in both modes; 0 if out of range.
    uint32_t codepointAt(uint32_t idx) const;

    // String pool access by absolute file offset; "" if out of range.
    const char* str(uint32_t off) const;

    // Copies up to `cap` distractor card indices, returns the number copied
    // (0 on error / empty). `reading` selects the reading list (falls back to
    // the meaning list when the pack has none). `total` (optional) receives the
    // list's full count.
    uint16_t distractors(const Card& c, uint16_t* out, uint16_t cap, uint16_t* total = nullptr,
                         bool reading = false) const;

    // Binary search by (set, codepoint). Null if absent.
    const Glyph* findGlyph(uint8_t set, uint32_t codepoint) const;
    const Glyph* glyphAt(uint32_t idx) const;
    // Index of a Glyph returned by findGlyph/glyphAt (while it is valid, see
    // above); glyphCount() for a pointer that is not one.
    uint32_t glyphIndex(const Glyph* g) const;

    // Bytes of the decoded (raw 4bpp) bitmap of this glyph: ceil(w/2)*h.
    static size_t bitmapSize(const Glyph& g) { return static_cast<size_t>((g.width + 1) / 2) * g.height; }
    // Reads the bitmap into buf (cap >= bitmapSize) as raw 4bpp, decoding RLE
    // glyphs (encoding 1) on the way. False on a read error or a bad stream.
    bool readGlyphBitmap(const Glyph& g, uint8_t* buf, size_t cap) const;

    // --- stroke order (optional section; all false/0 when absent) ------------
    // True when the pack carries a stroke section (stroke_off != 0).
    bool hasStrokeOrder() const { return hdr_.strokeOff != 0; }
    // Number of strokes of a card (0 when it has none / on any error).
    uint16_t strokeCount(uint32_t cardIdx) const;
    // Fills count/px (px = the em square the masks live in). False when absent.
    bool strokeInfo(uint32_t cardIdx, uint16_t* count, uint16_t* px) const;
    // The i-th stroke of a card. False when out of range / absent.
    bool strokeAt(uint32_t cardIdx, uint16_t i, Stroke* out) const;
    // Bytes of the decoded (raw 1bpp) mask of a stroke: ceil(w/8)*h.
    static size_t strokeBitmapSize(const Stroke& s) { return static_cast<size_t>((s.w + 7) / 8) * s.h; }
    // Reads the mask into buf (cap >= strokeBitmapSize) as raw 1bpp, decoding
    // encodings 1 and 2 on the way, like readGlyphBitmap.
    bool readStrokeBitmap(const Stroke& s, uint8_t* buf, size_t cap) const;

    // --- example words (v3, optional section; none in a v1 or v2 pack) ------
    // True when the pack has an example-words section (words_off != 0).
    bool hasExampleWords() const { return hdr_.wordsOff != 0; }
    // Number of example words of a card: 0, 1 or 2 from this builder (at most
    // one per kind, the on'yomi word first). 0 when absent or out of range.
    uint32_t exampleWordCount(uint32_t cardIdx) const;
    // Copies up to `cap` of a card's example words into `out`, in pack order,
    // and returns how many it copied (0 when the card has none, or on a read
    // error). Each word holds three strings, so with streamed tables the
    // strings of at most kStringSlots / 3 words (five) stay valid together.
    uint32_t exampleWords(uint32_t cardIdx, ExampleWord* out, uint32_t cap) const;

private:
    // Card's stroke block: offset of its first entry, count, px and (v2) the
    // offset of its first mask. False when the card has none.
    bool strokeBlock(uint32_t cardIdx, uint32_t* entriesOff, uint16_t* count, uint16_t* px,
                     uint32_t* firstMask = nullptr) const;
    // Validates one card's stroke block at open() time; `count` receives its
    // stroke count.
    PackError checkStrokeBlock(uint32_t blk, uint32_t total, uint16_t* count) const;

    // In memory: allocates and reads the three tables. NoMemory leaves them
    // released for the caller to fall back.
    PackError loadTables();
    void releaseTables();
    // Streamed: the caches, the code points and the glyph index.
    PackError loadIndex();
    // Both modes, at open(): one glyph entry (sorted after `prev`, a known
    // encoding, its data inside the file) and one card (string and distractor
    // offsets inside their sections).
    PackError checkGlyphEntry(const Glyph& g, const Glyph* prev) const;
    PackError checkCardEntry(const uint8_t* c) const;
    PackError checkStrokes() const;
    // The example-words section at open(): header, card index and entries.
    PackError checkWords();
    // Card `cardIdx`'s word range [first, end) from the index.
    bool wordRange(uint32_t cardIdx, uint32_t* first, uint32_t* end) const;

    // Streamed helpers (stream_ set).
    struct Stream;
    const uint8_t* streamCard(uint32_t idx) const;
    const Glyph* streamGlyphBlock(uint32_t block, uint32_t* count) const;
    const char* streamStr(uint32_t off) const;

    PackSource* src_ = nullptr;
    Allocator alloc_{nullptr, nullptr};
    PackHeader hdr_{};
    uint8_t* cards_ = nullptr;  // raw card table
    Glyph* glyphs_ = nullptr;
    char* strings_ = nullptr;
    Stream* stream_ = nullptr;  // streamed: the caches
    // v3 example words, set by checkWords(): the word table and its stride.
    uint32_t wordsTable_ = 0;
    uint32_t wordEntrySize_ = 0;
    // strokeAt()'s last stroke (v2): its block's entries offset (0 = none), the
    // stroke index and the offset of its mask. Reset by close().
    struct StrokeCursor {
        uint32_t entries = 0;
        uint16_t idx = 0;
        uint32_t mask = 0;
    };
    mutable StrokeCursor strokeCursor_;
};

// What a deck list shows of a pack without opening it: the deck name, the
// language and the card count from the header (and the name from the string
// pool), after the same header checks as PackReader::open(). Two small reads;
// the tables are not loaded or validated.
struct PackInfo {
    char name[65];  // the header's deck name, cut at 64 bytes; "" on failure
    char lang[5];
    uint32_t cards;
    uint16_t version;
};
PackError peekPackInfo(PackSource& src, PackInfo* out);

// The code points of a pack's cards (the first field of each card), in table
// order, after the same header checks as PackReader::open(): what deleting a
// deck or resetting its progress needs to know (docs/srs.md section 2.1),
// without loading the glyph table or the strings. The card table is read 1 KB
// at a time. `out` is replaced; it is left empty on failure.
PackError readPackCodepoints(PackSource& src, std::vector<uint32_t>* out);

}  // namespace tgc
