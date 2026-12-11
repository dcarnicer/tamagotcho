// The SRS state file's save points; see SrsSave.h. One store, one save path:
// docs/srs.md section 4.
#include "app/SrsSave.h"

#include <Arduino.h>

#include "app/App.h"
#include "srs/SavePolicy.h"

namespace tgc {
namespace app {

namespace {

tgc::SavePolicy gSave;
// A save has succeeded since boot, so the file on disk is the store's even when
// the load at boot failed (the first answer wrote it).
bool gSavedOk = false;

}  // namespace

bool saveProgress(uint32_t now) {
    if (!tgc::SavePolicy::mayWrite(gDirty != 0, gSrsLoaded || gSavedOk)) return true;
    if (!gSrs.save(gSrsIo)) {
        // Logged, not shown: a notice would need a string in all four UI
        // languages, and this is rare (a nearly full filesystem).
        Serial.printf("srs: save failed, %d answers stay pending\n", gDirty);
        gSave.failed(now);
        return false;
    }
    gDirty = 0;
    gSavedOk = true;
    gSave.succeeded();
    return true;
}

bool saveRetryDue(uint32_t now) { return gSave.retryDue(now); }

bool srsFileIsGood() { return gSrsLoaded || gSavedOk; }

}  // namespace app
}  // namespace tgc
