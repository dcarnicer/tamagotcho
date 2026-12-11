#pragma once
// Multiple-choice question builder. Pure C++ (no Arduino).
#include <cstdint>
#include <string>

#include "pack/PackReader.h"

namespace tgc {

// Meaning: prompt is the kanji, options are meanings. Reading: prompt is the
// kanji, options are kana readings. MeaningToKanji: prompt is a meaning, options
// are kanji (options[i] holds each card's first gloss, used for dedupe).
enum class QuizMode : uint8_t { Meaning, Reading, MeaningToKanji };

// Which kind of reading a Reading question uses.
enum class ReadingKind : uint8_t { None, On, Kun };

// How on'yomi answers are written (Settings > Study > On'yomi): in katakana,
// as the pack has them, or in hiragana for readers more used to it. Kun'yomi
// are hiragana either way; the ON / KUN pill tells the kinds apart. The detail
// card keeps katakana.
enum class OnKana : uint8_t { Katakana, Hiragana };

constexpr int kMaxOptions = 4;

class Rng {
public:
    virtual ~Rng() = default;
    virtual uint32_t next() = 0;
    // Uniform-ish value in [0, n). n must be > 0.
    uint32_t below(uint32_t n) { return next() % n; }
};

// Small deterministic generator (xorshift32); seed the device one from esp_random().
class XorShiftRng : public Rng {
public:
    explicit XorShiftRng(uint32_t seed = 0x2545F491u) : s_(seed ? seed : 0x2545F491u) {}
    uint32_t next() override {
        s_ ^= s_ << 13;
        s_ ^= s_ >> 17;
        s_ ^= s_ << 5;
        return s_;
    }

private:
    uint32_t s_;
};

struct Question {
    uint32_t cardIndex = 0;
    QuizMode mode = QuizMode::Meaning;
    ReadingKind readingKind = ReadingKind::None;  // only for Reading
    int count = 0;                                // 2..kMaxOptions (fewer only for tiny packs)
    std::string options[kMaxOptions];             // display strings
    uint16_t optionCard[kMaxOptions] = {0, 0, 0, 0};  // card index each option belongs to
    int correct = 0;                              // index into options
};

// Display helpers (exposed for tests).
// Meanings are "; "-separated ("day; sun; Japan"): how many, and the i-th
// (0-based) one. Empty list -> 0 / "".
int meaningCount(const char* meanings);
std::string meaningAt(const char* meanings, int index);
// First reading of a "、"-separated list with '.' okurigana markers removed
// ("た.べる、く.う" -> "たべる"). Empty if the list is empty.
std::string firstReadingDisplay(const char* readings);
// Every reading of the list, still "、"-separated, '.' markers removed
// ("た.べる、く.う" -> "たべる、くう"). Empty if the list is empty.
std::string readingsDisplay(const char* readings);
// `s` with katakana shifted to hiragana (ァ..ヶ -> ぁ..ゖ, ヽヾ -> ゝゞ); every
// other character, the long-vowel mark ー included, stays as it is.
std::string toHiragana(const std::string& s);

// True if the card has a reading of this kind (None -> false).
bool hasReading(const Card& c, ReadingKind kind);

// The reading a card offers when no kind is requested: On if it has on'yomi,
// else Kun, else None.
ReadingKind readingKindOf(const Card& c);

// Builds a question for `cardIndex`. Returns false if the card cannot be asked
// in this mode (no meaning / no reading) or fewer than 2 distinct options exist.
// Distractors: the card's precomputed list first (cards with a reading of the
// asked kind in Reading mode), then random cards of the same kind, then random
// cards of any kind (a card without the asked kind offers its other one). A
// reading distractor is never one of the target's readings, of either kind.
// For Reading mode, `readingKind` is the kind to ask for; if the card has none
// of that kind, its primary kind is used instead (so kanji with only on'yomi or
// only kun'yomi can still be asked). None means the card's primary kind.
// On'yomi options are written in `onKana`. Readings that differ only in script
// (ジツ, じつ) are one reading here, so a question gets the same options in
// either script.
bool buildQuestion(const PackReader& pack, uint32_t cardIndex, QuizMode mode, Rng& rng, Question* out,
                   ReadingKind readingKind = ReadingKind::None,
                   OnKana onKana = OnKana::Katakana);

// True when buildQuestion() can build a question for the card in at least one
// of the three modes: a never-seen kanji gets no intro card otherwise (it could
// be introduced but never asked, leaving a due learning record forever).
bool canAsk(const PackReader& pack, uint32_t cardIndex, Rng& rng,
            ReadingKind readingKind = ReadingKind::None,
            OnKana onKana = OnKana::Katakana);

// Rewrites the options of a Reading question in `onKana`, as buildQuestion()
// would have written them: the setting changed with the question on screen.
// Questions of the other modes are left as they are.
void restyleReadings(const PackReader& pack, OnKana onKana, Question* q);

// The kind the next Reading question asks for, so on'yomi and kun'yomi take
// turns: pass want() to buildQuestion(), then report the kind it asked
// (Question::readingKind). The turn follows the kind actually asked, not the
// one wanted: a card without the wanted kind is asked its other kind and the
// wanted kind stays next, so a deck where many cards have no kun'yomi still
// asks kun'yomi on the next card that has one instead of skipping the turn.
class ReadingTurn {
public:
    ReadingKind want() const { return nextKun_ ? ReadingKind::Kun : ReadingKind::On; }
    void asked(ReadingKind k) {
        if (k == ReadingKind::On) nextKun_ = true;
        else if (k == ReadingKind::Kun) nextKun_ = false;
    }

private:
    bool nextKun_ = false;  // on'yomi first
};

}  // namespace tgc
