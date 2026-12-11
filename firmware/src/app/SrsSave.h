#pragma once
// The SRS state file's save points (docs/srs.md section 4): every screen and
// the loop write it through saveProgress(), so a failed save is never taken for
// a success and no flush point can write over a file the store refused to load.
// Arduino only.
#include <cstdint>

namespace tgc {
namespace app {

// Saves the store through its atomic path (temp + rename) and clears the
// answers pending only when the write worked; `now` is millis(). False when it
// failed: the answers stay pending for the next flush point and the loop's
// flush backs off (saveRetryDue()). True when the file was written, or when
// there was nothing to write: a store that failed to load has no answers yet,
// and the damaged (or newer-version) file stays on disk until the first one.
bool saveProgress(uint32_t now);

// May the loop's flush try now? False for 120 s after a failed attempt, so a
// full filesystem does not write and log on every turn. The explicit flush
// points ignore it.
bool saveRetryDue(uint32_t now);

// The state file on LittleFS belongs to the store: it loaded at boot, or a save
// has succeeded since. The microSD card's progress copy is only made from such
// a file, never from one the store refused to load (docs/microsd.md D3).
bool srsFileIsGood();

}  // namespace app
}  // namespace tgc
