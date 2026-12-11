// Progress operations; see Progress.h.
#include "app/Progress.h"

#include <Arduino.h>
#include <LittleFS.h>

#include <algorithm>
#include <cstring>
#include <vector>

#include "app/App.h"
#include "app/Clock.h"
#include "app/Decks.h"
#include "app/Display.h"
#include "app/Quiz.h"
#include "app/ScreenKit.h"
#include "app/Settings.h"
#include "app/UiStrings.h"
#include "pack/PackReader.h"
#include "platform/FsPackSource.h"
#include "platform/FsQuiet.h"
#include "platform/FsSrsFile.h"
#include "platform/Storage.h"
#include "platform/WifiPortal.h"
#include "render/Widgets.h"
#include "srs/DeckProgress.h"
#include "ui/Theme.h"

namespace tgc {
namespace app {

// --- Deleting progress (docs/srs.md section 2.1) ----------------------------

namespace {

// Writes the state file through the safe path (temp + rename). False when it
// failed; the answers not yet saved then stay counted for the next flush.
bool saveProgress() {
    if (!gSrs.save(gSrsIo)) {
        Serial.printf("srs: save failed\n");
        return false;
    }
    gDirty = 0;
    return true;
}

// The code points of the pack at `path`, sorted and unique. False when it does
// not read: its kanji are then unknown, which is not the same as an empty deck.
bool packCodepoints(const String& path, std::vector<uint32_t>* cps) {
    cps->clear();
    tgc::FsPackSource src(tgc::storage::openFile(path));
    if (!src.ok() || tgc::readPackCodepoints(src, cps) != tgc::PackError::Ok) {
        cps->clear();
        return false;
    }
    tgc::sortUnique(*cps);
    return true;
}

// The code points of every deck file but `except`, in both places, sorted and
// unique: a copy of the same deck in the other place counts as another deck,
// since it stays (and shows) once `except` is gone. False when that set may be
// incomplete: a deck does not read, or the card holds decks that cannot be
// listed (its state is Removed or Unreadable, and listFiles() lists nothing
// without a mounted card).
bool otherDecksCodepoints(const String& except, std::vector<uint32_t>* all) {
    all->clear();
    const tgc::storage::CardState card = tgc::storage::cardState();
    bool complete = card != tgc::storage::CardState::Removed &&
                    card != tgc::storage::CardState::Unreadable;
    std::vector<String> packs;
    tgc::storage::listAllDecks(packs);
    std::vector<uint32_t> cps;
    for (const String& p : packs) {
        if (p == except) continue;
        if (!packCodepoints(p, &cps)) {
            Serial.printf("delete: %s does not read\n", p.c_str());
            complete = false;
            continue;
        }
        all->insert(all->end(), cps.begin(), cps.end());
    }
    tgc::sortUnique(*all);
    return complete;
}

}  // namespace

// The portal's POST /delete (WifiPortal::Hooks::onDeleteDeck): deletes pack
// `path` (on LittleFS or the card) and the progress of its kanji that no other
// deck file in either place has, so a later download of it starts from
// scratch; N5's kanji keep theirs while the Jouyou deck is installed. The lifetime statistics stay (docs/srs.md 2.1).
// Order: the records are forgotten and the state file saved (temp + rename)
// *before* the pack is removed. A power cut in between leaves the deck
// installed without that progress (deleting it again finishes the job), never
// records of a deck that is gone, which a new download of it would pick up
// again. A failed save (a full filesystem: deleting a deck is how space is
// made) is tried again once the pack is gone. The loaded deck is closed just
// before the remove, which LittleFS refuses on an open file (FAT would remove
// it under the reader). Then the decks are rescanned as after any other change: a
// deleted loaded deck gives way to its copy in the other place or to the first
// one left, and the queue is rebuilt (portalPacksChanged()).
bool portalDeleteDeck(const char* path, uint32_t* forgotten) {
    *forgotten = 0;
    const String p(path);
    if (!tgc::storage::exists(p)) return false;
    std::vector<uint32_t> deck;
    if (!packCodepoints(p, &deck))
        Serial.printf("delete %s: the deck does not read, so its progress is kept\n", path);
    std::vector<uint32_t> keep;
    const bool keepComplete = otherDecksCodepoints(p, &keep);
    if (!keepComplete)
        Serial.printf("delete %s: another installed deck cannot be read, so no progress is "
                      "forgotten\n", path);
    const std::vector<uint32_t> gone = tgc::forgetOnDelete(deck, keep, keepComplete);
    const size_t n = gSrs.forget(gone.data(), gone.size());
    const bool saved = n == 0 || saveProgress();
    closePackIfLoaded(p);  // LittleFS will not remove an open file
    const bool removed = tgc::storage::removeFile(p);
    if (!saved) saveProgress();
    Serial.printf("delete %s: %s; progress of %u of its %u kanji forgotten, %u kanji left\n",
                  path, removed ? "ok" : "failed", (unsigned)n, (unsigned)deck.size(),
                  (unsigned)gSrs.count());
    portalPacksChanged();
    *forgotten = static_cast<uint32_t>(n);
    return removed;
}

namespace {

// Set by the first restore since boot. From then on the safety copy holds the
// progress from before that restore, and a further restore must not replace it.
bool gRestoredSinceBoot = false;
// Where a restore after the first one keeps the state it displaces until the
// reload has succeeded (then it is removed); the same job as the safety copy,
// for a file the safety copy must keep.
const char* const kUndoRestore = "/state/srs.undo-restore.bin";

}  // namespace

// The portal's POST /progress (WifiPortal::Hooks::onRestoreProgress): replace
// the SRS state with the portal's validated temp file. Order matters: the
// current state is saved and then kept, so a failed rename or reload can put it
// back -- a restore never loses progress (docs/srs.md section 4). The first
// restore since boot keeps it as /state/srs.before-restore.bin; a later one
// since boot keeps the state it displaces under a scratch name, and removes it
// only once the new state has loaded, so the safety copy stays the progress
// from before the first restore. The page posts its clock right after the
// redirect, which aligns the restored day index with this device's date
// (section 5.1).
bool portalRestoreProgress(const char* tmpPath) {
    if (!tmpPath || std::strcmp(tmpPath, tgc::WifiPortal::kProgressTmp) != 0) return false;
    const String tmp = tgc::WifiPortal::kProgressTmp;
    const String state = tgc::FsSrsFile::kPath;
    const String safety = tgc::FsSrsFile::kBeforeRestore;
    const String undo = kUndoRestore;
    const bool first = !gRestoredSinceBoot;
    const String displaced = first ? safety : undo;

    // Persist the answers not yet flushed before they can be displaced.
    if (!saveProgress()) return false;

    // Keep the live file. An old copy at the displaced name is this file's: the
    // safety copy is replaced only by the first restore since boot.
    if (tgc::fsExists(displaced) && !LittleFS.remove(displaced)) {
        Serial.printf("srs: restore: cannot remove the old copy of the previous state\n");
        return false;
    }
    if (!LittleFS.rename(state, displaced)) {
        Serial.printf("srs: restore: cannot keep the current state\n");
        return false;
    }
    if (!LittleFS.rename(tmp, state)) {
        Serial.printf("srs: restore: rename failed, putting the previous state back\n");
        LittleFS.rename(displaced, state);
        return false;
    }

    if (!gSrs.begin(gSrsIo)) {
        // The portal validated the bytes, so this should not happen; if it
        // does, put the previous file back rather than leave an empty store.
        Serial.printf("srs: restore: reload failed, putting the previous state back\n");
        tgc::fsRemoveIfExists(state);
        LittleFS.rename(displaced, state);
        gSrsLoaded = gSrs.begin(gSrsIo);
        gSrs.beginSession();
        gQueue.rebuild(*gPack, gSrs, gRng, extraNewToday());
        if (gPack->isOpen()) refreshAfterRebuild(gBeforeMenu, true);
        return false;
    }
    if (!first) tgc::fsRemoveIfExists(undo);
    gRestoredSinceBoot = true;
    gSrs.beginSession();
    gSrsLoaded = true;
    gBootDay = gSrs.today();
    gExtraNew = 0;
    gDirty = 0;
    // The old question belongs to the old progress: build a fresh one for the
    // screen the settings home's "Continue" returns to, as after a pack change.
    if (!gPack->isOpen()) {
        gQueue.rebuild(*gPack, gSrs, gRng);
        gBeforeMenu = Screen::Decks;
    } else {
        gQueue.rebuild(*gPack, gSrs, gRng, extraNewToday());
        gBeforeMenu = nextItem();
    }
    Serial.printf("srs: restored from the portal: day %u, records %u\n", (unsigned)gSrs.today(),
                  (unsigned)gSrs.count());
    tgc::storage::writeProgressCopy();  // the card's copy follows (docs/microsd.md D3)
    return true;
}

// --- Settings > Study > Delete progress (docs/srs.md section 2.1) ----------
// A two-row list -- "This deck" (the loaded deck's kanji, shared ones too) and
// "Everything" (every record and the lifetime statistics) -- whose hold opens
// a confirmation: what goes, in numbers, over one row that only a hold
// confirms (the hold-progress fill shows on it); the side button cancels. Then
// back to the Study page with a note; the queue, the summary card and every
// count follow the store.
tgc::ListView gResetList;
char gResetNote[32] = "";         // the list's note ("Nothing to delete")
uint32_t gResetConfirmAt = 0;     // millis() when it opened (keyAction()'s Enter guard)

namespace {

tgc::ListView gResetConfirmList;  // the confirmation's one row
bool gResetAll = false;           // the confirmation is for Everything
std::vector<uint32_t> gResetCps;  // This deck: its kanji, sorted and unique
tgc::DeckReset gResetPreview;     // This deck: its kanji with progress, shared ones
int gResetSharedDecks = 0;        // other installed decks that share some of them
String gResetSharedName;          // the one such deck's name, when only one
constexpr int kResetRows = 2;

}  // namespace

void openReset(bool fresh) {
    if (fresh) {
        gResetList.setCount(kResetRows);
        gResetList.reset(0);
    }
    gResetNote[0] = 0;
    gScreen = Screen::Reset;
    drawScreen();
}

void drawReset() {
    auto& d = *gCanvas;
    d.fillScreen(kBlack);
    menuHeader(d, ui().resetTitle);
    const bool wide = wideRows();
    gResetList.setCount(kResetRows);
    layoutList(gResetList, kHeaderH, H - kHintH - (gResetNote[0] ? kNoteH : 0),
               wide ? layout().row1H : layout().row2H);
    wg::drawList(d, gResetList, listX(), listW(), [&](int i, int x, int y, int w, int h, bool f) {
        wg::Row row;
        row.label = ui().resetRows[i];
        row.focused = f;
        const char* second = i == 1 ? ui().resetAllCaption
                                    : (gPack->isOpen() ? gPack->deckName() : ui().resetNoDeck);
        if (wide) {
            row.value = second;
            row.keepLabel = true;
        } else {
            row.caption = second;
        }
        if (i == 0 && !gPack->isOpen()) row.muted = true;
        wg::drawRow(d, gRender, x, y, w, h, row);
    });
    menuNote(d, gResetNote, tgc::theme::kWarn);
    menuHints(d, ui().hintChoose);
    presentList(gResetList);
}

namespace {

// The other installed decks' share of the loaded deck's kanji with progress:
// how many of them (over all those decks) and, when a single deck shares any,
// its name.
void resetSharedPreview() {
    gResetSharedDecks = 0;
    gResetSharedName = "";
    std::vector<String> packs;
    listPacks(packs);
    std::vector<uint32_t> all;
    for (const String& p : packs) {
        if (p == gCurrentPack) continue;
        // A deck that does not read shares nothing in the preview (a count only;
        // the reset itself forgets this deck's kanji whatever the others have).
        std::vector<uint32_t> cps;
        packCodepoints(p, &cps);
        if (tgc::deckResetPreview(gSrs, gResetCps, cps).shared == 0) continue;
        if (++gResetSharedDecks == 1) {
            tgc::PackInfo info;
            tgc::FsPackSource src(tgc::storage::openFile(p));
            const bool named = src.ok() && tgc::peekPackInfo(src, &info) == tgc::PackError::Ok &&
                               info.name[0];
            gResetSharedName = named ? String(info.name) : packFileStem(p);
        }
        all.insert(all.end(), cps.begin(), cps.end());
    }
    tgc::sortUnique(all);
    gResetPreview = tgc::deckResetPreview(gSrs, gResetCps, all);
}

// A hold on a row: the confirmation, or a note when there is nothing to delete.
void openResetConfirm() {
    gResetAll = gResetList.focus() == 1;
    gResetNote[0] = 0;
    if (gResetAll) {
        if (gSrs.count() == 0 && gSrs.answeredTotal() == 0 && gSrs.reviewMs() == 0 &&
            !gSrs.hasStudied())
            snprintf(gResetNote, sizeof gResetNote, "%s", ui().resetNothing);
    } else if (!gPack->isOpen()) {
        snprintf(gResetNote, sizeof gResetNote, "%s", ui().summaryNoDeck);
    } else {
        // An unreadable loaded deck shows as having nothing to reset.
        packCodepoints(gCurrentPack, &gResetCps);
        resetSharedPreview();
        if (gResetPreview.records == 0)
            snprintf(gResetNote, sizeof gResetNote, "%s", ui().resetNothing);
    }
    if (gResetNote[0]) {
        drawScreen();
        return;
    }
    gResetConfirmList.setCount(1);
    gResetConfirmList.reset(0);
    gScreen = Screen::ResetConfirm;
    gResetConfirmAt = millis();
    drawScreen();
}

}  // namespace

void drawResetConfirm() {
    using namespace tgc::theme;
    auto& d = *gCanvas;
    d.fillScreen(kBlack);
    menuHeader(d, ui().resetTitle);
    // What goes: the deck (or "Everything") in the label face, then in numbers.
    const char* what = gResetAll ? ui().resetRows[1] : gPack->deckName();
    gRender.drawLabel(d, what, kGutter, kHeaderH + 4, W - 2 * kGutter, 20, kWarn, kBlack,
                      tgc::Renderer::kTextUi, tgc::Align::Centre);
    const int rowH = layout().row1H;
    const int rowsTop = H - kHintH - rowH - 2 * kMarkerBand;
    const int textTop = kHeaderH + 28;
    char text[200];
    if (gResetAll)
        snprintf(text, sizeof text, ui().resetAllFmt, (unsigned)gSrs.count());
    else
        snprintf(text, sizeof text, ui().resetDeckFmt, (unsigned)gResetPreview.records);
    const int used = drawCaptionLines(d, text, kGutter, textTop, W - 2 * kGutter,
                                      std::max(0, (rowsTop - textTop) / 10), kWhite);
    // Kanji other decks share go too: said in warn colour, under a small gap.
    const int sharedTop = textTop + 10 * used + 6;
    if (!gResetAll && gResetPreview.shared > 0 && rowsTop - sharedTop >= 10) {
        if (gResetSharedDecks == 1)
            snprintf(text, sizeof text, ui().resetSharedOneFmt, gResetSharedName.c_str(),
                     (unsigned)gResetPreview.shared);
        else
            snprintf(text, sizeof text, ui().resetSharedManyFmt, (unsigned)gResetPreview.shared);
        drawCaptionLines(d, text, kGutter, sharedTop, W - 2 * kGutter, (rowsTop - sharedTop) / 10,
                         kWarn);
    }
    gResetConfirmList.setCount(1);
    layoutList(gResetConfirmList, rowsTop, H - kHintH, rowH);
    wg::drawList(d, gResetConfirmList, listX(), listW(),
                 [&](int, int x, int y, int w, int h, bool f) {
                     wg::Row row;
                     row.label = ui().resetConfirmRow;
                     row.focused = f;
                     wg::drawRow(d, gRender, x, y, w, h, row);
                 });
    wg::Hints hints;
    hints.hold = ui().hintDelete;
    hints.side = &tgc::kIconBack;
    hints.sideWord = ui().hintCancel;
    drawHints(d, hints);
    present();
}

namespace {

// The confirmation's hold: forget, save (temp + rename), and let the queue and
// the screen the settings return to follow, as after a deck change: the
// question kept for them may be a card whose progress just went.
void applyReset() {
    size_t n = 0;
    if (gResetAll) {
        n = gSrs.resetProgress();
        snprintf(gMenuNote, sizeof gMenuNote, "%s", ui().resetAllDone);
    } else {
        n = gSrs.forget(gResetCps.data(), gResetCps.size());
        snprintf(gMenuNote, sizeof gMenuNote, ui().resetDoneFmt, (unsigned)n);
    }
    saveProgress();
    Serial.printf("progress: %s: %u kanji forgotten, %u left, %u answers\n",
                  gResetAll ? "everything" : gCurrentPack.c_str(), (unsigned)n,
                  (unsigned)gSrs.count(), (unsigned)gSrs.answeredTotal());
    gExtraNew = 0;
    gQueue.rebuild(*gPack, gSrs, gRng);
    if (gPack->isOpen()) gBeforeMenu = nextItem();
    gResetCps.clear();
    gResetCps.shrink_to_fit();
    gMenuPage = st::Page::Study;
    gScreen = Screen::Menu;
    drawScreen();
}

}  // namespace

void resetLoop(int a, int b) {
    if (a == 1) {
        const bool note = gResetNote[0] != 0;
        gResetNote[0] = 0;
        moveListFocus(gResetList);
        if (note) dropPartialPush();  // the note goes: the whole frame
        drawScreen();
    } else if (a == 2) {
        openResetConfirm();
    }
    if (b && gScreen == Screen::Reset) backToMenu();  // the Study page
}

// Only a hold deletes; a tap does nothing, the side button cancels.
void resetConfirmLoop(int a, int b) {
    if (a == 2) {
        applyReset();
    } else if (b) {
        gScreen = Screen::Reset;
        drawScreen();
    }
}

}  // namespace app
}  // namespace tgc
