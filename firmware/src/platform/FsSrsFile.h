#pragma once
// SrsStore::StateIo over LittleFS (`/state/srs.bin`) with a `.bak` fallback and
// temp + rename atomic writes. Arduino/ESP32 only; not part of the native build.
// Design: docs/srs.md section 4.
#include <Arduino.h>
#include <LittleFS.h>

#include <vector>

#include "platform/FsQuiet.h"
#include "srs/SrsStore.h"

namespace tgc {

class FsSrsFile : public StateIo {
public:
    static constexpr const char* kDir = "/state";
    static constexpr const char* kPath = "/state/srs.bin";
    static constexpr const char* kBak = "/state/srs.bak";
    static constexpr const char* kTmp = "/state/srs.tmp";
    // The portal's restore keeps the state it replaces here, so a failed
    // restore (or a user who changes their mind) never loses it.
    static constexpr const char* kBeforeRestore = "/state/srs.before-restore.bin";

    // The main file; SrsStore::begin() asks for the backup when it fails its
    // checks.
    bool load(std::vector<uint8_t>& out) override { return readFile(kPath, out); }

    bool loadBackup(std::vector<uint8_t>& out) override { return readFile(kBak, out); }

    void noteLoadedFromBackup(bool fromBackup) override {
        fromBackup_ = fromBackup;
        if (fromBackup) Serial.println("srs: srs.bin is missing or damaged, state from srs.bak");
    }

    // Save sequence (docs/srs.md section 4). M = srs.bin, B = srs.bak,
    // T = srs.tmp. The new bytes are written to T first; then:
    //   a) the state came from M: rename M -> B (replacing the older B), so B
    //      is the last good M. A cut here leaves B and T, both loadable.
    //   b) the state came from B (M missing or damaged): M is not renamed over
    //      B; a damaged M is removed, a missing one needs nothing. A cut here
    //      leaves B and T, both loadable.
    //   c) rename T -> M. A cut before it leaves the state of a) or b); after
    //      it, M is the new state and B the one before it.
    // So at every point at least one of M, B, T loads, and the good backup is
    // never overwritten by a damaged main file.
    bool save(const std::vector<uint8_t>& data) override {
        LittleFS.mkdir(kDir);
        File f = LittleFS.open(kTmp, "w");
        if (!f) return false;
        size_t n = 0;
        if (!data.empty()) n = f.write(data.data(), data.size());
        f.flush();
        f.close();
        if (n != data.size()) return false;

        if (fromBackup_) {
            if (fsExists(kPath) && !LittleFS.remove(kPath)) return false;  // step b
        } else if (fsExists(kPath)) {
            LittleFS.rename(kPath, kBak);  // step a (failure ignored, as before)
        }
        if (!LittleFS.rename(kTmp, kPath)) return false;  // step c
        fromBackup_ = false;  // M is the good file now
        return true;
    }

private:
    bool fromBackup_ = false;

    static bool readFile(const char* path, std::vector<uint8_t>& out) {
        if (!fsExists(path)) return false;  // open() would log a missing file
        File f = LittleFS.open(path, "r");
        if (!f) return false;
        const size_t n = f.size();
        out.resize(n);
        const size_t got = n ? f.read(out.data(), n) : 0;
        f.close();
        if (got != n) {
            out.clear();
            return false;
        }
        return true;
    }
};

}  // namespace tgc
