#pragma once
// When the app may write the SRS state file over the one on disk, and when the
// loop's own flush may try again after a failure (docs/srs.md section 4,
// docs/microsd.md D3). Pure C++, no Arduino: the writing itself is the app's
// (app/SrsSave), this only decides what a write means. Unit tested natively
// (test_srs).
#include <cstdint>

namespace tgc {

struct SavePolicy {
    // A failed flush is retried after the loop's idle flush window (docs/srs.md
    // section 4), not on the next turn: a full filesystem would otherwise write
    // and log every loop.
    static constexpr uint32_t kRetryMs = 120000;

    // May a flush point write the store to disk? `ours` says the file on disk
    // is the store's own (it loaded at boot, or a save has succeeded since):
    // with it, a flush point always writes, since the file carries the clock's
    // day carry even when no answer is pending. A file that is not ours is a
    // damaged one, or one of a newer version, which the store left alone on
    // purpose; only an answer (`dirty`, the first one after a failed load)
    // replaces it. Without an answer, a setting or a clock change stays in
    // memory and the file stays as it was. The microSD card's progress copy
    // asks the same `ours` (app/SrsSave's srsFileIsGood()): a file the store
    // refused to load must not replace the card's last good backup.
    static bool mayWrite(bool dirty, bool ours) { return dirty || ours; }

    // A failed attempt at `now` (millis()): the loop's flush may try again
    // kRetryMs later. An explicit flush point (a sleep, the menu, a setting)
    // does not ask: those are rare, and often the last chance before RAM goes.
    void failed(uint32_t now) {
        retryAt_ = now + kRetryMs;
        waiting_ = true;
    }
    void succeeded() { waiting_ = false; }

    // Overflow-safe across millis()'s wrap.
    bool retryDue(uint32_t now) const {
        return !waiting_ || static_cast<int32_t>(now - retryAt_) >= 0;
    }
    bool waiting() const { return waiting_; }

private:
    uint32_t retryAt_ = 0;
    bool waiting_ = false;
};

}  // namespace tgc
