# Decisions

Short log of non-obvious choices. Newest last.

## 2026-10-16 – Project scope and shape

- **Name:** Tangochō (単語帳), after the ring-bound flashcards the StickS3 resembles.
- **Kanji only** for now; vocabulary may come later.
- **Multiple choice, not typed answers.** Does not sync progress to WaniKani.
- **No hard dependency on WaniKani.** Default content from KANJIDIC2 (EDRDG,
  CC BY-SA 4.0). WaniKani becomes an optional importer using the user's own
  API token, so no WaniKani content is redistributed.
- **Pre-rendered glyphs in packs** instead of a CJK font in firmware: a full
  Japanese font is several MB and only a few hundred glyphs are needed per deck.
- **Default font: Klee One** (Fontworks, SIL OFL 1.1). Textbook (教科書体)
  style, closer to handwritten stroke shapes than a gothic font, which matters
  for learners. User-selectable in the builder.
- **SRS: FSRS** (open algorithm, as in Anki). Multiple choice gives weaker
  signal than recall, so grade = Again on miss, Hard on slow correct, Good on
  fast correct.
- **Repo language: English** for docs and code; it is meant to be published.

## 2026-10-16 – Phase 0 implementation choices

- **No OTA partitions.** Single 2 MB factory app, rest of flash to LittleFS
  (~5.9 MB on StickS3, ~13.9 MB on T-Display-S3). Firmware is ~590 KB, so
  OTA can be added later by splitting the app space.
- **Reading questions use one reading**: first on'yomi, else first kun'yomi,
  with the okurigana dot removed for display (`た.べる` → `たべる`).
  Distractors use the same reading kind when possible.
- **Kanji square baseline is its bottom edge**; all pack offsets are absolute
  (clarified in the spec after the first implementation pass).
- **M5Unified/M5PM1 pinned to git commits** for reproducible builds.

## 2026-10-17 – Phase 0/1 validated on hardware

- **On-device check done** on a StickS3 with the N5 Spanish pack: LittleFS,
  pack open/validation, kanji + text glyphs, buttons (B moves, A selects),
  reveal feedback, next card, and meaning/reading alternation all work.
- **Header uses the built-in GFX font.** The deck name is now drawn with
  `Font0`, same size as the battery indicator (left-aligned), matching the
  MEANING/READING label. Trade-off: a non-ASCII deck name would no longer
  render; default names are ASCII, so accepted.
- **Quiz tracing over serial** behind `-DTGC_QUIZ_LOG` (enabled in
  `platformio.ini` for now): prints each question (mode, codepoint, options,
  correct) and each answer. Cheap and useful while the UI and scheduling settle.
- **Option text size is a builder/authoring choice**, not a firmware one
  (glyphs are pre-rendered): 18 px (`--text-px`) looked too large for four
  options on the 135 px panel, 14 px is preferred on device. Builder default
  left at 18 pending a decision.

## 2026-10-17 – On/kun readings and random meanings

- **Reading questions ask both on'yomi and kun'yomi.** Before, any kanji with
  on'yomi was always asked with it, so kun readings only appeared on kun-only
  kanji. `buildQuestion` now takes the kind to ask for and the app alternates
  on and kun; a requested kind falls back to the card's primary kind for
  single-kind kanji. Distractors are matched by "has a reading of the asked
  kind", not by the distractor's own primary kind.
- **Meaning options pick one meaning at random** from the card's list (up to 3
  per pack) instead of always the first, so a multi-meaning kanji surfaces all
  of them over time. Each option is picked so it does not repeat a gloss already
  shown; a card with no free meaning is dropped as a distractor.
- **Distractors sharing *any* meaning with the target are excluded** by the
  builder (`same_level_similar_strokes`), not just those sharing the first,
  since the random pick could otherwise make two options correct at once.
- Options are deduplicated by card index, not by display string: with random
  meanings the same card could otherwise arrive twice and produce a different
  gloss the second time.

## 2026-10-17 – Quiz layout: per-mode options and large kana

- **Reading answers: a 2×2 grid.** Readings are short (1–3 kana) and wasted the
  full width; the grid gives each cell about 65×52 px and fits larger kana.
- **Meaning answers: one per row, full width**, drawn with the built-in GFX font
  (Font0) at 2× so Latin text is legible, matching the header and labels. The
  font has no glyph for some characters (e.g. uppercase-accented letters); such
  a question falls back to the pack's set-2 glyphs (never mixing fonts inside a
  word). `render/GlcdCp437.h` maps the Latin-1 letters Font0 keeps in its CP437
  slots and is unit-tested natively.
- **New glyph set 3 = large option text**, rendered at `--option-px` (default
  20) and described by header bytes 53–55 (`option_px`, `option_line_height`,
  `option_ascent`; 0 = absent, so no version bump). Reading answers use set 3
  when the whole question fits the cell, otherwise the small text. Readers fall
  back from set 3 to set 2 when a code point is absent from set 3.

## 2026-10-17 – One-button quiz control

- **The front button drives everything**: a tap cycles the highlight, a ~600 ms
  hold confirms it; once revealed, a tap moves to the next card. The side button
  stays as a tap shortcut (and is kept free for the deck menu).
- Tap and hold are separated by acting on release: the tap runs when the button
  goes up and is suppressed if a hold already fired, so a long press is never
  also counted as a tap. `main.cpp` keeps its own press timing (`isHeld` +
  `millis()`); the HAL still exposes press/hold edges.

## 2026-10-17 – Typical options for beginners

- **Meaning options use only a card's first gloss** (`kOptionMeanings = 1` in
  `Quiz.cpp`, correct option and distractors alike): even the first two surfaced
  too many odd senses, so for now the canonical first gloss is used until a
  better meaning source is found.
- **The builder caps non-English gloss lists to the English sense count.**
  KANJIDIC2's Spanish lists are not a translation of the English ones and often
  add derived or wrong senses (母: "madre", "base", "cimientos"; 火: "fuego",
  "flama", "llama"; 39 of 79 N5 cards have more Spanish senses than English).
  The English list is the canonical count, so `make_cards` keeps at most
  `len(en)` entries per language. 月 keeps ["mes", "luna"]; 母 becomes ["madre"].
  Caveat: this does not fix every odd 2nd gloss (日 still gives "día", "solar").
- Reading options already use each card's first reading, which is the typical
  one. Caveat: KANJIDIC's reading order is not frequency-based (九's first kun
  reading is the rare ここの), so a per-reading frequency source may be worth
  adding later (roadmap, phase 3).

## 2026-10-17 – Deck selector

- The firmware lists the `*.tgc` files in `/packs` (sorted) and opens the one
  saved in NVS (`Preferences`, namespace `tangocho`), falling back to the first.
  A new pack replaces the live one only after it validates, so a bad file cannot
  strand the device without a deck.
- Hold the side button to open a `DECKS` menu: tap moves, hold opens, the side
  button goes back; the loaded deck is marked `*`. NVS survives `uploadfs` (only
  LittleFS is replaced), so the choice sticks across firmware/fs updates.

## 2026-10-17 – Distractors: visual similarity and confusable readings

- Each card now has **two distractor lists**. The **meaning** list ranks
  candidates by visual similarity computed from the glyphs themselves: a 16×16
  average-ink vector of the em square, compared by cosine (so 日/百, 水/木,
  一/午 rank together). Same JLPT level first, then closest stroke count; cards
  sharing a gloss with the target are excluded.
- The **reading** list ranks candidates by how confusable their reading *of the
  same kind* is: Levenshtein distance 1–3 between first on/kun readings (e.g.
  カ/ゴ/フ, ショウ/ジョウ); identical readings are skipped (the quiz dedupes
  them anyway).
- Pack format: the reading list offset reuses the card's reserved u32
  (`distract_read`, offset 28; 0 = reuse the meaning list), so it is a
  backwards-compatible v1 extension. The firmware asks for it in Reading mode
  and falls back to the meaning list when absent.

## 2026-10-17 – Meaning-to-kanji questions

- A third question type: the prompt is the card's first gloss and the options
  are kanji in the 2x2 grid (set 1). This is the one place where confusable
  *kanji* are actually shown, so it uses the meaning list (ranked by visual
  similarity) as its distractors.
- `QuizMode::MeaningToKanji` reuses the meaning path in `buildQuestion` (first
  gloss, gloss-deduped options, so no two options can mean the same). The app
  rotates Meaning -> Reading -> MeaningToKanji and falls back to another mode
  when a card cannot be asked one way. `preview.py` gained `--mode kanji`.

## 2026-10-17 – No wall clock on the StickS3; day rule tightened

- The M5PM1 (I2C 0x6E) has an RTC domain with 32 B of retained RAM and a "timer
  counter" (0x38..0x3B), but after arming it the read-back is the programmed
  value (2 000 000 s) on every boot, including across a power-off: it is a reload
  register, not a free-running counter. **The StickS3 has no RTC chip at all**
  (the official pinmap lists only the BMI270 and the M5PM1 on the internal I2C,
  and M5Unified's RTC probe reports absent), so there is no accessible wall
  clock. Real time would need Wi-Fi/NTP (phase 4) or a user-set date; the
  session-day heuristic stays and the prototype was removed.
- The boot rule was too loose anyway: `beginSession()` advanced the day whenever
  `answered_total > 0` (lifetime), so *every* reboot after the first answer
  advanced a day. It now advances only when the *previous session* had an
  answer, tracked by a persisted `flags` bit that is set on every answer and
  cleared on boot (a reboot with no answers no longer moves the day).

## 2026-10-17 – Options must not duplicate the target's readings/meanings

- A reading option that is *another* reading of the prompt kanji (日 = ニチ/ジツ;
  a distractor showing ジツ) is a second correct answer. `Quiz.cpp` now rejects
  any candidate whose asked-kind reading is one of the target's readings of that
  kind, and any candidate whose gloss is one of the target's meanings.
- The builder excludes the same candidates from the precomputed reading list, so
  the pack carries no dead entries. The runtime check is the safety net (it also
  covers the random-walk fallback); packs built earlier still play correctly, so
  rebuilding them is optional.

## 2026-10-17 – Phase 2 SRS design (see docs/srs.md)

- **FSRS-5, fixed default weights, three grades** (Again on a miss, Hard on a
  slow correct, Good on a fast correct), day granularity. At 90% retention the
  constants cancel and the interval is `round(S)`, clamped to [1, 365] days,
  with ±5% fuzz. No on-device optimisation.
- **State is keyed by codepoint and shared across packs** (knowing 日 does not
  reset when the deck changes). A 16-byte record; the file is `/state/srs.bin`
  with a CRC-32 and a temp+rename atomic write, flushed every 8 answers or 120 s.
- **No wall clock**: a persisted monotonic *day index*, +1 per boot that follows
  a session with answers (a `flags` bit) and +1 per 24 h of uptime. Only
  differences matter; intervals therefore mean "sessions", not wall-clock days
  (documented trade-off; the M5PM1 has no readable clock).
- Pure logic in `firmware/src/srs/` (no Arduino, native-tested); LittleFS I/O in
  `firmware/src/platform/`; wiring in `main.cpp`.

## 2026-10-17 – Settings menu hierarchy

- **The menu is now settings, not a deck list.** `Screen::Menu` is a five-row
  settings home (Seguir / Mazos / Fecha / Nuevas/día / Velocidad), still reached
  by holding the side button from the quiz. The deck list moved to its own
  `Screen::Decks`, and the date row to the "Fecha" setting, so new settings no
  longer pile rows onto the deck list.
- **One shared `Screen::Choice`** draws a title and four value rows; the open
  picker and its candidate values are held in `gChoice`/`gChoiceValues[]`. It
  serves both the daily new-card cap (3/5/10/20) and the Hard threshold
  (1.5/3/5 s or "no" = 0xFFFF to disable Hard). Holding a row applies the value,
  saves the state file and rebuilds the queue when the new-card cap changed.
- **Rows use the built-in 2x font** (`drawCentred` with `kTextBuiltin`) so the
  accented labels render; deck rows stay on the 1x `Font0` and only the loaded
  pack shows `due/new` counts (counting every pack would mean opening each one).

## 2026-10-17 – On-device localisation follows the pack language

- Every on-device string lives in a `UiStrings` table reached through `ui()`;
  `loadPack` calls `setUiForLang(gPack.header().lang)`, so "es" selects Spanish
  and any other code (or no pack yet) falls back to English. The error screen
  runs before a pack opens, so it always draws the English defaults.
- The pack's `lang` is the only signal for now; letting the user override the UI
  language (independently of the meaning language) is still open (roadmap).
- Header hints and the date rows draw through the built-in GFX font
  (`drawCentred` with `kTextBuiltinSmall`/`kTextBuiltin`) so accented Spanish
  ("atrás", "día") renders. The Font0 `smallText` path stays ASCII-only, so the
  done screen uses plain "dia".

## 2026-10-17 – On-device statistics screen

- `SrsStore::stats()` sums the state table once into `Stats`
  (`seen`/`learned`/`answers`/`reps`/`lapses`, pure and native-tested). A card is
  **learned** once its stability reaches 21 days (`stabilityCds / 100 >=
  kLearnedStabilityDays`), i.e. a ~3-week interval; the threshold is inclusive
  and in whole days.
- The settings home gained a sixth row ("Statistics"/"Estadisticas") opening
  `Screen::Stats`: the internal date (reusing `formatDate`), seen/pack total,
  the loaded pack's due/new (`packDueNew`), lifetime answers, accuracy
  `(reps - lapses) / reps` as a percentage (guarded for a zero divisor) and the
  learned count. All labels come from the `UiStrings` en/es table; the side
  button returns to the settings home, as on the other settings subscreens.
- Accuracy is computed in the UI from `Stats`, not stored: the header already
  keeps `reps`/`lapses` per card and `answered_total`, so no format change was
  needed (v1-compatible).

## 2026-10-17 – Landscape orientation option

- The panel rotation is a user setting ("Orientation"/"Orientación", appended to
  the settings home) persisted in NVS (`Preferences` namespace `tangocho`, key
  `land`, default false = portrait). **Portrait is untouched by default**: the
  landscape branches are guarded by `W > H`, so a bug in landscape cannot change
  the portrait rendering or the boot path.
- The HAL gained `setOrientation(bool)`/`landscape()`; `width()`/`height()` read
  the display and therefore follow the rotation. `setup()` applies the saved
  value right after `board::begin()` (which sets portrait) and before the canvas,
  so the back buffer matches the panel from the first frame.
- `applyOrientation()` (called when the setting is confirmed) rotates, picks up
  the new `W`/`H`, deletes and recreates `gCanvas` (PSRAM, internal-RAM
  fallback), persists the choice and redraws.
- Landscape quiz (240x135) is two columns: the prompt (kanji, or the meaning for
  meaning→kanji) is centred in the left column `max(largePx, W*2/5)` wide, and
  the existing option layout (rows / 2×2) is bounded to the right column. Lists
  (settings home, deck list, date, choice, stats) compute their row step from the
  available height and drop to the built-in 1x font when 2x no longer fits;
  portrait keeps its original steps and 2x font exactly.

## 2026-10-17 – Mistake detail card

- After a **wrong** answer the reveal is no longer "tap → next": a tap (or hold)
  now opens a new `Screen::Detail` card and the **next** input starts the
  following question. A correct answer keeps the old one-tap flow. The last
  answer's correctness lives in `gLastCorrect`; `afterReveal()` decides.
- The card shows the kanji (set 0, large), all meanings, all on/kun readings (the
  okurigana `.` markers stripped by `joinReadings`), the stroke count and the
  card's own accuracy `(reps - lapses)/reps` from the SRS record when it has one
  ("correct 3/5"). No new storage: everything is already in the card + record.
- Portrait: kanji centred in the upper ~45% (the quiz's `min(large_px + 6, 45%)`
  box), details below. Landscape: two columns mirroring the quiz (kanji left,
  details right). Latin values use the built-in font when it covers them (2x,
  shrunk to 1x), else the pack glyphs; readings use **set 2**, falling back to
  set 3 only when set 2 overflows and set 3 fits (kana are short and set 2 keeps
  the card compact). The meanings block takes the height left after reserving a
  label + one line per optional reading and one line each for strokes/accuracy;
  it ellipsises rather than clipping, as elsewhere in `main.cpp`.
- Input: tap/hold/side tap → next question; side hold → the settings home.
  `TGC_QUIZ_LOG` gains a `D U+xxxx` line when the card is shown.

## 2026-10-17 – Streak and review time in the SRS header

- The day streak and the lifetime review time reuse the header's reserved bytes
  32..47 (`streak_current`, `streak_best`, `last_study_day`, `review_ms`); see
  docs/srs.md §4.1. **No version bump**: the bytes were documented reserved, are
  not validated, and `0` means "absent", so an old file loads as zeros and an old
  reader still validates the CRC over the whole (unchanged, 48-byte) header.
- The streak is advanced inside `grade()` on the first answer of a new SRS day
  (exactly the next day → +1, any other day → 1); same-day answers never change
  it; both counters saturate at `0xFFFF`. Known quirk: `last_study_day == 0`
  doubles as the "never studied" sentinel, so the very first answer on day index
  `0` (the fresh-store day) does not start a streak; it disappears after the
  first day change. Documented rather than special-cased to keep the header
  field's "0 = absent" meaning.
- `addReviewMs()` is called from `holdAction()` with the same `rt_ms` that grades
  the answer, so there is no new timing source. `Stats` grows `streakCurrent`/
  `streakBest`/`reviewMs` and `Screen::Stats` gains "streak C/B" and "time Xh Ym"
  lines (localised; the duration picks h/m, m/s or s).
- Per-kanji accuracy stays derivable from the record (`(reps - lapses) / reps`)
  and is surfaced by the detail card; no per-card storage was added.

## 2026-10-17 – On-device UI language picker

- The UI language used to be purely pack-driven (`setUiForLang` on the pack's
  `lang`). A new NVS preference (`tangocho`/`ui`, int) adds **Auto (0, the
  default)**, English (1) and Español (2). The settings home gains a
  "Language"/"Idioma" row that opens the shared `Screen::Choice` with the three
  endonyms (Auto / English / Español); applying persists the value and re-renders
  immediately. Auto is byte-for-byte today's behaviour ("es" → Spanish, anything
  else → English), so nothing changes unless the user chooses.
- The decision is a tiny pure helper, `ui/UiLang.h`'s
  `uiLangCodeFor(pref, packLang)` (header-only, native-tested through `-Isrc`).
  English/Spanish force the table regardless of the pack, so an explicit choice
  survives a pack in another language; an unknown preference behaves like Auto.
- The settings home now has **9 rows** (the Wi-Fi row was added later);
  `drawMenu`'s existing step/`labelFont` fallback already shrinks the rows to fit
  both orientations (portrait keeps the 2x font for short labels and drops the
  long ones to 1x, landscape uses 1x).

## 2026-10-17 – Meaning distractors prefer a shared classical radical

- **KANJIDIC2 classical radicals are parsed** into `RawKanji`/`Card`
  (`radicals: list[int]`, the `rad_value rad_type="classical"` numbers, 1..214).
  Nelson reclassifications are ignored; names/Unicode are not imported. A
  missing/empty `<radical>` block yields an empty list. Radicals are a
  **builder-side ranking signal only** — the pack format and `docs/pack-format.md`
  are unchanged (v1, no field, no version bump).
- **Scoring key for the meaning list** (best first): same JLPT level, then
  shared classical radical, then visual (ink-vector cosine) similarity, then
  closest stroke count, then the seeded random tie-break and card index. Level
  stays the *first* key so a radical never lifts a candidate above one at the
  target's own level; within a level a shared radical outranks raw ink
  similarity. **Why radical before similarity:** a shared radical is a
  deliberate, explainable confusion axis (same dictionary family — 氵, 木, 口…)
  and is less noise-prone than the cosine of two glyph bitmaps; the point of the
  feature is exactly to surface those siblings when the ink score alone would
  miss them. Same-level membership is what counts as "otherwise plausible".
- **No-radical data degrades exactly to the old ordering:** a pair with no
  shared radical makes the new key term constant, so hand-written fixtures and
  the mini fixture are byte-identical (the committed `fixtures/mini.tgc` needs no
  regeneration; its three kanji have distinct radicals anyway).
- **Existing hard rules and the contract are unchanged:** gloss-sharing
  candidates and `j == i` are still excluded, the result is still deterministic
  for a seed, and `MAX_DISTRACTORS` / best-first still hold. Packs built before
  this change **still play correctly and need no rebuild**; only future builds
  compute different (better) distractor lists.

## 2026-10-17 – Stroke order from KanjiVG

- **Format: a new optional section, not a version bump.** The header's old
  `reserved` u32 at offset 60 becomes `stroke_off`; `0` means "no stroke data",
  which is every pack built before this change and every pack built without
  `--strokes`. Old readers ignore offset 60, so the extension is v1-compatible
  (the same pattern as the reading-distractor and set-3 extensions). The section
  carries a per-card index, per-card blocks and 1bpp masks; the full layout is
  in docs/pack-format.md.
- **Per-stroke masks, not pre-rendered frames.** Storing one 1bpp mask per
  stroke and compositing on device costs ~1.1-1.2 KB per kanji at 96 px
  (`--strokes` adds ~90-95 KB to the 79-card N5 pack; a mask's pixel count, and
  so its cost, scales with the em square's area -- see docs/pack-format.md
  "Limits") and lets the device choose
  colour, pacing and orientation. Pre-rendering N frames per kanji
  (or one 4bpp image per frame) would multiply the size and freeze the look;
  the strip is also only loaded on demand, like glyph bitmaps.
- **1bpp, own ink only.** A mask is one stroke's ink (not the earlier strokes
  baked in), so the device composites `0..i-1` in full ink and `i` highlighted.
  Full coverage is the right model for a hand-drawn stroke mask; 4bpp would only
  add antialiasing bytes the 135 px panel cannot show.
- **The em square is the reference, not the glyph's ink box.** Masks are placed
  in the same `large_px` square `Renderer::drawKanji` uses for set 0
  (`(boxX + (boxW - px)/2, boxY + (boxH - px)/2)`), so stroke data is
  independent of how the font cropped a particular kanji and of the font in use.
  `blocks.px` is required to equal `large_px`; the reader rejects a mismatch.
- **KanjiVG paths are centre lines, so they are stroked, not filled.** The task
  sketch said "polygon"; KanjiVG actually ships open centre-line paths
  (`stroke-width:3` in a `109x109` viewBox), and filling a straight stroke as a
  polygon would draw nothing. The builder flattens M/L/H/V/C/S/Q/T/Z into
  polylines and strokes them with `ImageDraw.line(width ≈ 3*px/109, round caps)`,
  then crops each stroke to its bounding box. Unsupported commands (arcs) skip
  that path with a warning.
- **`--strokes` is opt-in.** Default packs stay small and need no KanjiVG
  download; with the flag omitted the emitted bytes are identical to the v1
  writer's for the same inputs (asserted by a test against a committed baseline).
- **Animation** runs only on the mistake detail card, only when the loaded pack
  has stroke data for the shown card: one stroke every ~550 ms with the current
  one in yellow, a ~1.2 s hold on the last, then loop; the frame is redrawn only
  when it changes. With no stroke data the card is byte-for-byte today's card
  (no input-handling change).

## 2026-10-17 – On-device Wi-Fi portal (phase 4)

- **A small `platform/WifiPortal` class owns the AP and an `esp32 WebServer`**
  (`begin`/`poll`/`end`), started from the new settings-home row "Wi-Fi" (or at
  boot when there is no pack) and stopped on exit. It is decoupled from
  `main.cpp` by a two-callback `Hooks` struct: one fills a `PortalStats` value
  (SRS counters + loaded pack card count) and one is called after `/packs`
  changes so the app rescans the folder and reloads the live pack (the
  boot-only upload-ready handling is described below).
- **The access point is open (no password), SSID `Tangocho-XXXX`** from the AP
  MAC's last two bytes, IP 192.168.4.1. Deliberate trade-off: joining is
  trivial, but anyone in radio range can list, upload or delete packs and read
  the statistics. The portal is meant to be started for a moment and stopped;
  this is stated on the page, in README and in the header.
- **One self-contained HTML page, no external assets or JS**, at `/`, with the
  pack list (size + delete), an upload form (`multipart/form-data`,
  `accept=".tgc"`), a URL-download form, the SRS statistics and the free space.
  `/api/stats` returns the same counters and the pack list as JSON. No auth.
- **Uploads stream to `/packs/.upload.tmp`** with `server.upload()` and are
  renamed over the destination only after they validate (see the later "Uploads
  are atomic" entry); the body never has to fit in RAM. The filename is reduced
  to a basename and restricted to `[A-Za-z0-9._-]`, must end `.tgc`, and is
  length-capped, so a write can never escape `/packs`. A whole-file size cap, a
  running cap and a **96 KB reserve** (against the ~5.9 MB StickS3 filesystem)
  reject an upload that would fill the disk. Before the rename the first 4 bytes
  must be `"TNGC"` and a cheap `PackReader` probe (PSRAM-backed) must open it;
  otherwise only the temp is deleted, so a bad upload cannot strand the device.
- **URL download is staged through `poll()`** so the on-device screen paints
  "downloading..." before the (blocking) fetch starts; downloads stream via
  `HTTPClient::getStream()` to `/packs/.fetch.tmp` and are only renamed over the
  target after the same magic/probe validation, so a failed download leaves the
  existing packs untouched. **Plain `http://` only**: TLS to arbitrary hosts is
  untested and may fail on flash/memory, so `https://` is refused rather than
  silently attempted. No resume yet.
- **Trace channel:** the portal always logs over serial (`[wifi] ...`) because
  upload/fetch results matter even when `TGC_QUIZ_LOG` is off; the app also logs
  portal start/stop and the SSID/URL behind `TGC_QUIZ_LOG`.

## 2026-10-17 – Empty filesystem boots into the Wi-Fi upload screen

- A device whose filesystem has no pack no longer shows "No pack found" and
  halts; it starts the portal and shows the Wi-Fi screen with instructions
  ("upload-ready"). `loop()` polls the portal and, as soon as an upload (or URL
  download) has loaded a pack, rebuilds the queue and goes to the quiz. This is
  the practical answer to a fresh device and to a launcher-formatted filesystem,
  where `uploadfs` is not available. `LittleFS.begin()` failing is still fatal
  (the portal cannot help without a filesystem); so is an AP that will not
  start, which keeps the old error screen.
- In upload-ready mode the Wi-Fi screen is the **only** screen: the side button
  is ignored, because there is no quiz to return to. This is the *boot-time*
  state only: a portal opened later from Settings and then emptied stays
  leavable (see the later "upload-ready is a boot-only flag" entry), and
  uploading a new pack on the boot screen continues into the quiz.

## 2026-10-17 – M5Launcher and the app-only `.bin` (documented, not verified)

- `pio run -e sticks3` produces `.pio/build/sticks3/firmware.bin`, an
  **app-only** image (ESP image magic `0xE9`, no bootloader, no partition
  table), as before; USB flashing with `-t upload`/`-t uploadfs` is unchanged.
- Per the M5Launcher wiki, Launcher installs a normal app-only `.bin` into an
  OTA app partition and manages **its own** partition table, attaching a
  SPIFFS/LittleFS data partition (its docs mention a 448 KB minimum for an empty
  data partition). Our `partitions/sticks3_8MB.csv` (2 MB app slot, `spiffs` at
  `0x210000`) is not the table the launcher uses.
- **Conclusion, stated honestly:** installing the app under M5Launcher is
  plausible — our ~1.2 MB build should fit a launcher-created app partition —
  but **we have not verified it on hardware**, and we cannot claim that the
  launcher's filesystem partition is the one our `uploadfs` layout writes or
  that it is large enough for multi-MB packs. Open question to settle on a real
  StickS3. Until then, the **Wi-Fi upload is the reliable way** to populate
  `/packs` once the firmware is running, because it does not depend on who owns
  the filesystem partition. Written up in README.md.

## 2026-10-17 – CI scope

- **Two jobs, on push to `main`, PRs and manual dispatch.** Firmware: install
  PlatformIO on Ubuntu, run `pio test -e native` and build `sticks3` and
  `tdisplay-s3`. Pack builder: `uv run pytest`. The pure logic (`pack/`, `quiz/`,
  `srs/`) is native-tested, so the host job is meaningful without a device; the
  board builds prove both HALs still compile. A `concurrency` group cancels a
  superseded run of the same ref.
- **`~/.platformio` is cached, keyed on the PlatformIO version and a hash of
  `firmware/platformio.ini`.** The version is read after `pip install` (a cache
  restore key must be known first), and the ini hash covers the pinned platform
  (`espressif32@8.0.0`) and the exact `lib_deps` commits, so a dependency bump
  invalidates the cache. Action majors are pinned (`checkout@v7`,
  `setup-python@v7`, `cache@v6`, `setup-uv@v10.3.3`); no secrets are used.
  (Updated 2026-11-19 with the dependency bump below.)
- **CI does not build packs.** KANJIDIC2/Klee One/KanjiVG downloads are slow and
  produce multi-MB CC BY-SA artifacts, so prebuilt packs belong in the release
  workflow and only when the maintainer asks (below). CI also does not touch
  hardware: everything device-specific stays "verified by hand, documented" as
  before.

## 2026-10-17 – Release artifacts: merged image and ESP Web Tools (unverified)

- **Two images per board.** `pio run -e <env>` still yields the app-only
  `firmware.bin` (published as `tangocho-<env>.bin`; what M5Launcher installs and
  what `pio run -t upload` writes to the app slot). A **merged single-file
  image** (`tangocho-<env>-merged.bin`, flashed at offset 0) is added for ESP Web
  Tools, which wants one file rather than an offset list.
- **The merged image mirrors what PlatformIO flashes, and no `boot_app0` is
  included.** `tools/release/merge_image.py` reads the offsets from
  `firmware/partitions/*.csv` and merges bootloader `0x0`, partition table
  `0x8000` and the table's `app` partition. `boot_app0.bin` (the Arduino "which
  OTA slot" record at `0xe000`) is included **only if the table has a `data,ota`
  partition**; ours have none (single factory app, no OTA), so it is omitted —
  which is exactly what PlatformIO does for the same table, and avoids writing
  `boot_app0` over our `phy_init` partition at `0xe000`. Writing it anyway would
  be harmless on the current board (phy_init is unused) but wrong.
- **A merged image flashes an empty filesystem**, so the natural first-boot path
  is the existing Wi-Fi upload screen rather than `uploadfs`.
- **Least privilege.** The workflow defaults to `contents: read`; only the
  publish job sets `contents: write`, and it is the only job with the token.
  Triggers are tag push `v*` and `workflow_dispatch` (with an explicit tag
  input, validated to start with `v`).
- **Unverified on hardware.** The offsets match `pio run -t upload` and were
  checked by running the merge locally against the real partition tables, but no
  one has flashed a merged image from a browser (ESP Web Tools) or with
  `esptool write_flash` on a real StickS3. Stated as such in README and in the
  release notes.
- **Prebuilt packs are opt-in.** (Superseded 2026-10-18: packs come only from
  `decks.yml`, see "Decks release" below.) A dispatch input `build_packs` (with
  `packs_jlpt`/`packs_langs`) builds N5 (and, on request, deeper levels) for en
  and es with `--strokes`, writes the catalog, and attaches them. Off by default
  because redistributing CC BY-SA data is a maintainer decision ("Before
  publishing"); when packs are attached, the release notes carry the combined
  KANJIDIC2/KanjiVG/Klee One attribution automatically.

## 2026-10-17 – Device catalog format: line-oriented text

- **The catalog is TAB-separated text, not JSON.** The device has no JSON
  library and this file is small: one `#` comment line with the format version,
  one documented `#` column line, then one record per line
  `name<TAB>lang<TAB>cards<TAB>bytes<TAB>sha256<TAB>url`. A firmware parser is
  then a line split plus `strtoul`/hex, with no allocation beyond the line
  buffer. It is also greppable and diffable for humans. An optional
  `catalog.json` is written for release pages but is never read on device.
- **`sha256` per file** so the device can verify integrity after download (the
  check itself is a follow-up). `inspect` now prints the same digest.
- **Deterministic**: records sorted by file name; `--base-url` makes URLs
  absolute (with an optional `{file}` template) and defaults to the bare file
  name, meaning "relative to the catalog's own URL". `name` is the file name
  without `.tgc`, i.e. the name the device saves the download as.
- **`catalog` refuses an empty directory or an invalid `.tgc`** (exit 1) so a
  broken build cannot silently enter a release.
- **The device-side fetch/parse is not implemented** (roadmap phase 5,
  follow-up); the format is the contract to implement against and is kept
  minimal for that reason.

## 2026-10-17 – Optional WaniKani importer (phase 4)

- **An importer, not a content source.** `tools/pack-builder/src/tangocho_pack/
  wanikani.py` builds cards from the kanji a user has **unlocked** on WaniKani,
  using the user's own API v2 token. No WaniKani content is shipped and nothing
  is fetched unless the user explicitly passes `--wanikani-token` (or sets
  `WANIKANI_TOKEN`) to `build`. The importer then hands the cards to the
  unchanged `build_pack`, so glyphs, distractors (including the radical ranking)
  and `--strokes` all apply as usual. Reserve from the start: WaniKani is a
  trademark of Tofugu LLC; the content is theirs; packs built this way are the
  user's own responsibility and are not redistributed (docs/data-sources.md).
- **Unlocked only.** `/assignments` says what the user can study: an assignment
  must have `unlocked_at`, not be `hidden`, and have `subject_type == "kanji"`.
  The request asks the API for exactly that (`subject_types=kanji&unlocked=true
  &hidden=false`, plus an optional `levels=` filter) **and** re-checks the flags
  locally, so a locked/hidden kanji in the data can never slip through — this is
  what the canned fixture pins. Subjects are fetched with `types=kanji` and
  joined by subject id; nothing is written back to WaniKani.
- **Token handling.** The token is read from the flag or the environment and
  used only in the `Authorization: Bearer` header; it is never logged, printed
  in `--help`/output, cached to disk or committed. HTTP 401/403/429 become
  clear, token-free `WaniKaniError` messages, and requests are spaced to stay
  under the documented 60-requests/minute limit. The network layer is a
  `transport(url, token)` callable so tests inject canned pages and never touch
  the network.
- **English-only meanings.** WaniKani ships English meanings only; there is no
  honest translation, so a non-English `--lang` **falls back to English and sets
  the card's fallback flag** rather than refusing the build. This matches the
  KANJIDIC2 importer's convention (flag bit0), so the device and the detail card
  behave identically for both sources. Chosen over "refuse" because it keeps the
  common `--lang es` pipeline working and the fallback is already surfaced.
- **Readings.** The API returns all readings in hiragana; on'yomi are shifted to
  **katakana** so the pack contract (`onyomi` katakana, `kunyomi` hiragana) holds
  for both importers and the reading distractors compare like with like. Readings
  are primary-first then accepted-first, deduped; `nanori` are dropped. Meaning
  and reading lists are capped/ordered the same way as KANJIDIC2 (meanings to
  `MAX_MEANINGS`).
- **Unknown metadata is 0.** `jlpt`/`grade`/`strokes`/`freq` have no WaniKani
  equivalent, so they stay 0; the ordering hint is WaniKani level then subject
  id, which the builder assigns as the deck-local `level`.

## 2026-10-17 – Uploads are atomic: never destroy the pack they replace

- The upload handler used to open (and delete) the final `/packs/<name>` at
  `UPLOAD_FILE_START` and delete it again in `abortUpload()`, so a dropped
  connection, a size cap or a 0-byte body destroyed a working pack and left the
  loaded pack a dangling file handle. It now streams into `/packs/.upload.tmp`
  (hidden, so the listers skip it) and removes the destination and renames the
  temp over it **only after** the whole body arrived, passed the size caps and the
  magic/`PackReader` probe -- exactly the URL-download scheme. Any abort removes
  only the temp.
- The dead early checks (`up.totalSize` is always 0 in this WebServer core) are
  replaced by the request's declared length via `WebServer::clientContentLength()`
  (0 = unknown/chunked -> the write-time cap decides), with a small multipart
  envelope slack so a pack that only just fits is not refused. "Pack too large"
  and "Not enough space" stay reachable at the early and the write-time checks.
- `onPacksChanged()` now fires whenever `/packs` may have changed: a successful
  upload, a successful fetch, and a fetch whose rename failed after the old
  destination was already removed (delete already fired it unconditionally).

## 2026-10-17 – The upload-ready state is a boot-only flag

- `gWifiUploadReady` doubled as "booted with no pack" and "the folder is empty
  now", so deleting every pack from a portal opened via Settings stranded the user
  on the Wi-Fi screen (the side button was inert). Renamed to `gWifiBootUpload` and
  set **only** at boot (cleared when the app advances to the quiz); opening the
  portal from Settings no longer touches it, and `portalPacksChanged()` no longer
  sets it. The side button is inert only in the genuine boot-time state.

## 2026-10-17 – Streak "has studied" flag (header `flags` bit1)

- `noteStudyDay()` used `last_study_day == 0` both as "never" and as the valid day
  index 0, so no answer on day 0 started a streak. First-vs-consecutive now uses a
  persisted "has studied" bit (header `flags` bit1, `kSrsFlagHasStudied`); day 0
  starts a streak of 1 like any other first answer. A file written before the bit
  recovers it from a non-zero `last_study_day` on load, so no v1 file resets a
  running streak. Header bytes only, so still v1-compatible.

## 2026-10-17 – Review follow-ups: stroke limits and small fixes

- `--large-px > 128` with `--strokes` used to truncate the i8 stroke offsets;
  `build_pack` now refuses it before rendering, and `write_pack` rejects both
  `large_px > 128` and `strokes_px != large_px` so the public writer cannot emit a
  pack the reader rejects (docs/pack-format.md "Limits").
- The stroke-section size estimate was much too optimistic: masks scale with the
  em square's area, so the committed 32 px fixture (~130 B/card) implies
  ~1.1-1.2 KB/card at 96 px (~90-95 KB for the 79 N5 cards), not 0.4-0.6 KB.
- `parse_kanjidic` strips (and treats whitespace-only as absent) numeric values
  instead of letting `int()` raise on them; `merge_image.py` reads one byte of the
  app image for the magic check instead of the whole file; the dead
  `PortalStats::packName` field/assignment is removed; the firmware README's
  tap-after-wrong-answer wording and the stale "8 rows" settings-home count are
  corrected.

## 2026-10-18 – Power management and the backlight buzz

- **The firmware never slept.** `loop()` ran every 10 ms at 240 MHz with the
  backlight at 50 %, forever, and the Wi-Fi portal had no timeout, so the
  battery drained in hours even when the device sat unused.
- **Idle policy (in `main.cpp`):** dim after 30 s without input; after 2 min
  (5 min while the portal is up, where any HTTP request counts as activity) save
  the SRS, stop the portal and, **on battery, deep-sleep** with the front button
  (Select) as the ext0 wake source. On **USB power** only the panel goes dark:
  deep sleep would drop the USB serial port and make flashing awkward, and there
  is no battery to save; unplugging is polled every 5 s and then sleeps. The
  press that wakes a dark panel (or the chip) is swallowed until released; a
  press on a merely dimmed panel brightens it and acts normally.
- **Deep sleep feeds the SRS clock.** Before sleeping the app stores the RTC
  timer (`esp_rtc_get_time_us()`) and a magic in `RTC_DATA_ATTR` memory; a wake
  adds the difference through the new pure `SrsStore::addElapsedMs()`. Only a
  real power-off now leads to the "how many days?" screen, because `RTC_NOINIT`
  survives deep sleep. A store that failed to load and has no answers is not
  written on idle, so a damaged `srs.bin`/`.bak` is not overwritten unasked.
- **CPU at 80 MHz** (240 MHz while the portal runs). Rendering is light and the
  SPI/LEDC clocks come from the 80 MHz APB either way.
- **Brightness setting** (settings row 10, NVS `tangocho`/`bri`, 12/25/50/100 %,
  default 50 %). The settings rows keep a 1 px gap on the short landscape screen
  so ten rows still fit the 1x font.
- **Backlight PWM moved from 256 Hz to 25 kHz.** M5GFX drives the StickS3
  backlight (GPIO38, LEDC ch 7, 9-bit) at 256 Hz; at partial duty the current
  pulses made an audible buzz on USB power (through the charger's inductor),
  which stopped when unplugged. `BoardSticks3::begin()` calls
  `ledcChangeFrequency(7, 25000, 9)` after `M5.begin()`. Diagnosis by reading the
  M5GFX source. **Hardware check (same day): the buzz is still audible with
  an ear close to the device on USB**, so the 256 Hz PWM was not (or not the
  only) cause. The change stays (25 kHz is harmless and removes an audible
  frequency); the buzz is an open item on the roadmap.
- **Unverified on hardware:** whether the M5PM1 keeps the rail up through a
  long ESP32 deep sleep (if it cut power, the next start would be a power-on and
  show the date screen: degraded but safe) and the deep-sleep current.

## 2026-10-18 – Review fixes: response time, meaning→kanji, pack swap, logs

- **Response time** is now question shown → hold press-down minus 400 ms per
  navigation tap, instead of restarting the clock on every tap, which ignored
  the thinking time before the first tap (docs/srs.md §3).
- **Meaning→kanji options** also reject a candidate whose *own* glosses contain
  the prompt: it would be a second correct kanji. The builder already excluded
  these from the precomputed list; the random-walk fallback did not.
- **`loadPack` opens the new reader next to the live one** and swaps it in only
  after it validated (`gPack` is now a `unique_ptr`), instead of closing the
  live pack first; the separate probe open is gone. A glyph-cache allocation
  failure leaves a consistent "no pack" state.
- **`TGC_QUIZ_LOG` is off in `sticks3`** (and so in releases); the new
  `sticks3-dev` env turns it on.
- The quiz header re-reads the battery every 30 s and redraws when it changed.
- `docs/srs.md` §5 described a boot rule the code no longer had; rewritten.

## 2026-10-18 – Auto-rotation from the IMU

- **Setting.** Orientation gains **Auto** (first row, as in the language
  picker) on boards with an accelerometer; the T-Display-S3 keeps Portrait and
  Landscape only. It is stored as NVS `tangocho`/`orient` (0 portrait,
  1 landscape, 2 auto), replacing the bool `land`: the first boot reads `land`
  once, writes `orient` and removes `land`, so landscape users keep landscape.
  **New users still get portrait**: the axis mapping below is unconfirmed on
  hardware, and portrait is what the docs describe. The rotation Auto picks is
  never persisted. Auto on a board whose IMU did not start behaves as portrait.
- **Rotations.** Auto uses 0 (portrait) and **both landscape directions** (1
  and 3), so the text is upright whichever way the stick is turned, but **not
  2** (portrait upside down): with the front button under the thumb below the
  screen, upside-down poses are mostly transient (tipping the device toward
  you, lying down), and phones leave it out for the same reason. That sector
  keeps the current layout; the filter can allow it with one mask bit. The
  fixed Landscape choice stays rotation 1.
- **The buttons do not move, only the picture.** Every on-screen hint names
  the button ("side: back", "tap/hold", "side hold: menu") instead of pointing
  at it, and options are reached by cycling, not by position, so no hint
  becomes wrong in rotation 1 or 3. In rotation 1 the front button is to the
  right of the screen, in rotation 3 to the left.
- **Filter (pure `imu/OrientationFilter`, native tests in `test_imu`).** "Up"
  in the screen plane is θ = atan2(x, y), clockwise from the panel's top edge;
  rotation r is centred on r·90°. A different rotation needs the pose within
  30° of its centre (±15° hysteresis on each 45° boundary, so a turn of at
  least 60° from the current centre) held continuously for **500 ms**. Samples
  are ignored when the screen is within 25° of horizontal (face up or down) or
  when |a| is outside 1 ± 0.3 g (shaking, taps), and an ignored or dead-band
  sample, or a gap of more than 1 s between samples, restarts the settle time.
  At boot one sample picks the nearest allowed sector at once (no settle,
  nothing is on screen yet), falling back to portrait when flat or unclear.
- **App.** The accelerometer is polled every 100 ms, only while Auto is on and
  the panel is on (not while it is off on USB idle). A settled change goes
  through the same path as the setting (rotate, new canvas, redraw the active
  screen) but **only while no button is down**: a change that settles during a
  press waits for the release, so tap/hold timing and the highlighted option
  never change under the finger. Selecting Auto keeps the current picture (the
  hold that selected it is still down); the IMU takes over after the release.
- **A rotation is not user activity.** It does not brighten a dimmed panel or
  reset the idle timers, as on phones: a stick turning over in a bag or pocket
  must still dim and sleep. The picture does rotate while dimmed.
- **Axis mapping, to be confirmed on hardware.** M5Unified remaps the StickS3's
  BMI270 (`IMU_Class.inl`: "X=+Y, Y=-X, Z=+Z"). Applied to M5Stack's StickS3
  axis diagram (chip X toward the USB end, Y toward the screen's right edge, Z
  out of the screen) this gives X = screen right, Y = top (HAT) end, Z = out of
  the screen, with the front button below the screen: exactly the frame
  M5Stack documents for the StickC Plus2, whose MPU6886 M5Unified does not
  remap. LovyanGFX rotation r puts the picture's top at the panel's top, right,
  bottom or left edge (read from its software rotation in `Panel_HasBuffer`,
  which its MADCTL tables are meant to match), so the picture is upright when
  the +1 g reaction points r·90° clockwise from the top edge. Hence the HAL's
  panel frame is M5Unified's frame unchanged. Confidence is moderate (two
  diagrams and the source agree; nothing measured); the swap/sign constants
  live only in `BoardSticks3.cpp`, and the `sticks3-dev` log prints each
  rotation with its sample.
- **IMU power.** M5Unified starts the BMI270 with the accelerometer and
  gyroscope in normal mode and never suspends it: its BMI270 driver has no
  `sleep()` and `M5.Power` does not touch the IMU. So it kept running through
  the ESP32's deep sleep, if the M5PM1 keeps its rail up. `board::deepSleep()`
  now writes PWR_CTRL = 0 and PWR_CONF = adv_power_save (the chip's power-on
  reset state) first; `M5.begin()` soft-resets and re-initialises it on the
  next boot, exactly as after a power-on. Unmeasured: the current saved, and
  whether the rail stays up at all. The gyroscope also runs while awake for
  nothing; turning it off is a possible follow-up.

## 2026-10-18 – Power button sleeps, "Sleep" row, critical battery

- **Why.** On the StickS3 the M5PM1 owns the power button. A click "resets" the
  ESP32 and a double click powers it off, and both cut its rails (M5PM1
  datasheet v1.9, §V.3: reset = shutdown, 500 ms, power on), which clears the RTC
  timer and RTC memory and so leads to the "how many days?" screen. That was
  the main way the day clock got lost.
- **Registers** (I2C 0x6E, through M5Unified's `M5.Power.M5pm1`; the pinned
  M5PM1 library is not needed): `Device_ID` 0x00 = 0x50 and `Device_Model`
  0x01 = 0x20 identify the chip. Both registers arrived with PM1 firmware 6,
  the release that added `BTN_STATUS` (older firmware has a UID there), so
  they double as the version check. `BTN_CFG_1` 0x49 bit0 `SINGLE_RESET_DIS`
  (factory 0x2A: double-click gap 250 ms, long press 2 s, click 250 ms,
  `DL_LOCK` 0), `BTN_CFG_2` 0x4A bit0 `DOUBLE_POWEROFF_DIS`, `BTN_STATUS` 0x48
  bit7 "pressed since the last read" (the read clears it), bit0 "down now".
  Only bit0 of the config registers is changed (read-modify-write), and each
  write is read back.
- **What the firmware does.** At every boot `board::begin()` checks the
  board, the PMIC type and the ID/model. It enables the double-click
  power-off, then sets `SINGLE_RESET_DIS` and reads `BTN_STATUS` once to drop
  a stale press. `board::powerButtonClicked()` polls `BTN_STATUS` every 100 ms
  (a 1-byte read; M5Unified already reads `IRQ_STATUS3` on every
  `M5.update()`). The app treats a press like "sleep now": save the SRS, stop
  the portal, show "Sleeping / progress saved, the front button wakes me" for
  1.5 s, store the RTC timestamp as the idle path does, deep-sleep. On a dark
  panel (idle on USB) the press only turns the panel back on, like the other
  buttons. The error screen (`halt()`) sleeps on a press too.
- **The double-click power-off is kept on purpose: it is the escape hatch.**
  A long press is not a force-off. It restarts the ESP32 into **download
  mode** (rails cycled with BOOT held low; the green LED blinks every 500 ms).
  The register map lists `BTN_CFG_1`/`BTN_CFG_2` as untouched by reset,
  download mode and power-off. With both bits set, a long press (or a hung
  app) would leave a device that no button can get back into the app: a click
  no longer resets, a double click no longer powers off. Only a host reset
  over USB or a flat cell would help. So a double click stays a real power-off,
  which still forgets the day: a deliberate act, and the first press of it
  already starts the (atomic) SRS save. The boot re-enables it if another
  firmware turned it off, and it only disables the click reset once that
  worked.
- **Persistence.** The PM1 runs from the cell while the device is "off", so
  the setting survives ESP32 resets, deep sleep, download mode and PM1
  power-off. It returns to the factory value only on a PM1 cold start (cell
  disconnected or flat with no USB). It is re-applied at every boot anyway.
  Side effect: other firmware (another M5Launcher app, a reflash) inherits
  "click does nothing" until it clears the bit. A build with
  `-DTGC_PM1_CLICK_SLEEP=0` puts the factory button back at boot.
- **No power-button wake.** `IRQ_STATUS1..3` only latch while a PM1 GPIO is in
  IRQ mode, and M5Unified sets none on the StickS3. The StickS3 pin map shows
  PM1 G1 wired to ESP32 G13 (RTC-capable), so a power-button wake from deep
  sleep looks possible: PM1 G1 as the IRQ output, every IRQ but the click
  masked, ext0 on G13. It is **not done**. The datasheet says that with the
  click reset disabled and an IRQ GPIO, the PM1 LED blinks every 200 ms, and
  it is unclear whether that is continuous. Every unmasked charge, VBUS or IMU
  event would also wake the chip. Neither can be checked without hardware. The
  front button stays the only wake source; a power-button press during sleep
  does nothing and is dropped at the next boot.
- **"Sleep" settings row** (row 11, "Sleep"/"Suspender", not "Power
  off"/"Apagar"). It does the same as the button: a deep sleep that keeps the
  day clock, not a power-off. Both explicit paths deep-sleep **on USB power
  too**. They are an explicit request, unlike the idle timeout (which only
  blanks the panel on USB to keep the serial port). Charging carries on in the
  PM1. To flash, wake the device with the front button, or long-press for
  download mode. Eleven rows fit: portrait 135x240 steps 19 px (was 21),
  landscape 240x135 hits the 10 px floor and drops the 1 px gap so the
  highlight still clears the 8 px font, T-Display-S3 steps 27 px (2x font
  kept) and 13 px in landscape.
- **Critical battery.** M5Unified maps the PM1's cell voltage linearly,
  `(mV - 3300) / 8`, so 3 % is about 3.32 V and the figure is noisy under load.
  `power/BatteryGuard.h` is pure and native-tested. It takes a reading every
  10 s on every screen. Three readings at or below 3 %, with no reading of 6 %
  or more in between, trigger the sleep: save, then a localised "Battery low /
  Charge me" notice, then deep sleep with a flag in RTC memory. USB/charging is
  never critical. On a wake after such a sleep the app takes the best of three
  readings first. It carries on only at 6 % or more (hysteresis) or on USB.
  Otherwise it shows the notice again and goes back to sleep **without**
  touching the stored RTC timestamp, so the next real wake adds the whole
  span. There is no timer wake, so it cannot flap on its own. This buys time
  to reach a charger, no more: the PM1's own low-voltage cut (`BATT_LVP`,
  factory 0x40 = 2.5 V) still powers off a cell left flat, and that loses the
  day.
- **Fail-safe.** No StickS3/PM1, an I2C error or an unknown ID/model: nothing
  is written and `powerButtonClicked()` stays false (if an earlier boot had
  disabled the click reset and the chip now fails to answer, the click does
  nothing until it does; the double click still powers off). A failed write
  puts the factory bits back (best effort). The T-Display-S3 has no PM1:
  always false.
- **Unverified on hardware** (no device attached): that the PM1 honours
  `SINGLE_RESET_DIS` and still reports the press in `BTN_STATUS`; that a
  click still **powers on** a device that is off with the bit set (the
  datasheet treats "reset" and power-on as separate wake sources but does not
  say); that a double click still works from download mode; the sleep notice
  layout; the battery thresholds against a real discharge.

## 2026-10-18 – Real date from the phone, 04:00 rollover, stepped manual date

- **An anchor, not a clock.** The SRS keeps its monotonic day index and due days
  stay in index space; the real date is an **anchor**: header byte 38 (u16,
  unused and zero in every existing file) holds the days since 1970-01-01 of SRS
  day 0, `0` = never synced. Display = anchor + `now_day`, else the old fixed
  2026-10-17 base, so v1 files load unchanged with no version bump
  (docs/srs.md §4.1). The anchor only moves on a sync, so every date the device
  shows (last used, today, statistics) derives from one number. Bytes 44..47
  stay unused.
- **The phone's browser is the source.** Opening `http://192.168.4.1` posts
  `Date.now()` and the offset (`POST /time`, form-encoded: the portal has no
  JSON parser). The offset travels as **minutes east of UTC**
  (`-getTimezoneOffset()`), the ISO sign, everywhere in the code. The portal only
  parses; the pure `srs/WallClock` decides plausibility (2026-01-01 <= t < 2100,
  offset -12..+14 h). The new hook is `bool onTime(int64_t utcMs, int16_t
  tzOffsetMin)` -- a `bool` rather than `void` so the page can say whether the
  device accepted the clock.
- **`applyWallClock(int64_t utcMs, int tzOffsetMin)` in `main.cpp`** is the one
  entry point for a real time; the NTP item will call it too. It stores the
  offset in NVS (`tangocho`/`tz`, int16, minutes east, absent until the first
  sync) because NTP only yields UTC. It saves the SRS only when the anchor or
  the day changed, so reloading the page (every upload/delete redirects to it)
  does not rewrite the 40 KB state file. A real time applied before `setup()`
  decides on the power-cut question (`gWallClockSynced`) skips the question.
- **Rollover at 04:00 local**, as in Anki, so a late session still counts for
  the evening's day. A sync sets `ms_carry` to the time since the last local
  04:00 and the existing uptime/sleep rules do the rest, unchanged. The offset is
  a snapshot: DST or travel shifts the rollover until the next sync.
- **Never rewind the index.** Real day ahead -> `advanceDays` (the new-card
  counter resets as on any day change; the streak follows the index). Real day
  behind (an overshot manual answer, or the RC oscillator running fast through
  a long sleep) -> re-anchor the display, keep the index; rewinding would put
  past reviews in the future. Re-anchoring was chosen over "freeze the index
  until real time catches up" because the uptime/sleep rules cannot know when
  that happens after a power cut.
- **First sync of a never-synced store** anchors the current index as today: it
  cannot measure a power-off gap that happened before it. This can only lose one
  gap once per device, and a sync dismisses the boot-time question (the user
  should not have to answer a question the device can answer itself).
- **Manual fallback: a stepped date.** The bucket rows are gone: the screen
  shows the last-used date (the persisted day at boot) and a proposed today with
  its weekday. Tap +1 day, hold confirms, **side hold -1 day** (never below the
  current day), side tap cancels. Stepping back was chosen over wrapping after
  +N: a wrap either caps how long an absence can be entered or makes an overshoot
  cost a full cycle of taps. On the other sub-screens any side press is "back";
  here the side hold is the minus key, and the bottom hint line says so.
  (Changed on 2026-10-20: side tap -1 day, side hold cancel, see below.)
- **A manual advance restarts the carry** (`advanceDaysManual`): after a power
  cut the time of day is unknown, and carry 0 rolls over a full day after the
  answer -- late, never early. An early rollover would hand out a day the index
  can never give back; a late one is fixed by the next answer or sync. "Same
  day" (+0) leaves the carry alone.
- **A sync while the quiz is up.** Today the portal only runs on the Wi-Fi
  screen, so a sync there just rebuilds the queue when the day changed. For a
  sync on other screens (NTP later): an unanswered question gives way to the new
  queue, an answered one or the detail card continues into it, the done screen
  re-checks. As with a date set from the settings, the question left behind the
  menu is still shown on return and may come up once more.

## 2026-10-18 – The date question survives a sleep

- Found while integrating the power-button and day-detection branches: after a
  power cut the boot shows the date question, but the idle timeout (2 min on
  battery), a power-button click or the Sleep row could deep-sleep the device
  before it was answered, and the wake then went straight to the quiz -- the
  unknown gap was silently treated as zero days.
- Every deep sleep now goes through `armSleep()`, which stores the sleep
  timestamp (as before) and `gDatePending` in RTC memory when the boot-time
  question is on screen. A wake from deep sleep with the flag set asks again.
  The proposed date starts from the current index, which by then includes the
  slept time, so stepping to the real date does not count the sleep twice. A
  critical-battery re-sleep at boot leaves the flag untouched.

## 2026-10-18 – UX refresh: generated mockups, proposal first

- The UX refresh starts as a **proposal** (`docs/ux-refresh.md`), not code: an
  audit of every screen, design tokens, a type scale, components, a regrouped
  settings tree and a phased plan, all awaiting the maintainer's approval.
- **Mockups are generated, not drawn.** `tools/ux-mockups/render.py` runs in the
  pack builder's environment and reuses its `FontRenderer`, Font0 table and
  KanjiVG rasteriser. "Before" screens are line-by-line ports of the `draw*`
  functions in `main.cpp`, rendered in RGB565 with `blend565`, so the audit's
  numbers (row heights, fallbacks to the 6×8 font) come from the real layout
  code, not from screenshots. Output is deterministic; the PNGs (native + 3x +
  a contact sheet, ~0.6 MB) are committed so the proposal can be reviewed
  without a device. The script is not part of the builder and does not change
  its behaviour.

## 2026-10-18 – Home Wi-Fi: station mode on demand, credentials in NVS `net`

- **Entered on the portal page, stored in NVS namespace `net`** (`ssid`,
  `pass`, and `cat` for an optional catalog URL override), separate from the
  app's `tangocho` namespace. The page has a "Home Wi-Fi" form (SSID with
  suggestions from a scan, password, "forget") and a catalog URL field.
- **The password is write-only.** It is never logged, never put in a page or in
  `/api/stats`, and `HomeWifi` has no getter for it: the page shows only the
  saved SSID. `WiFi.persistent(false)` keeps the driver from writing its own copy
  into its NVS area. NVS is **not encrypted** (no flash encryption on this
  device), so anyone holding it with a USB cable can read the flash -- the usual
  trade-off for a stored Wi-Fi password. Because the portal's AP is open, anyone
  in range while it runs can *replace* (not read) the home network or the catalog
  URL; a pack fetched from a hostile catalog still has to pass the same checks as
  an upload (size, SHA-256 from that catalog, magic, `PackReader` probe), so this
  is the exposure the upload form already has.
- **On demand, never left on.** `HomeWifi::begin()` joins only when the Get decks
  screen opens; the join times out after 15 s with a reason from the driver's
  disconnect event (`NO_AP_FOUND` -> "network not found"; `AUTH_FAIL`, 4-way or
  handshake timeout, 802.1X, MIC -> "wrong password?"; else "could not
  connect"). Leaving the screen, an error, or the idle timeout calls
  `WiFi.disconnect(true)` + `WIFI_OFF`. The CPU runs at 240 MHz only while the
  radio is up (the portal's rule). Download progress counts as activity for the
  dim/sleep timers (as HTTP requests do for the portal); an idle list screen
  still sleeps after 2 min, and a USB-powered panel that went dark rejoins on the
  next press.
- **SSID suggestions:** the portal scans once when it starts, in station mode
  *before* the AP comes up (~1.5 s, 100 ms per channel), so no phone is
  connected yet and the AP never shares the radio with a scan. Up to 12 names,
  strongest first, go into a `<datalist>`.
- **NTP helper only.** `HomeWifi::fetchUtcMs()` runs SNTP (`configTime`, UTC,
  pool.ntp.org / time.google.com / time.cloudflare.com) until the first sync or
  a timeout, stops SNTP again and refuses times before 2026-01-01. It is **not
  wired into the SRS**: the wall-clock integration belongs with the separate
  `applyWallClock()` change (roadmap phase 2, "real date from NTP").

## 2026-10-18 – HTTPS for Get decks: embedded root CAs

- **`WiFiClientSecure` + `HTTPClient`, redirects followed**
  (`HTTPC_STRICT_FOLLOW_REDIRECTS`): `github.com/.../releases/latest/download/x`
  answers 302 to `github.com/.../releases/download/<tag>/x`, which answers 302 to
  `release-assets.githubusercontent.com` (signed, short-lived URL). Each hop is a
  new handshake verified against the same roots. **No `setInsecure()`**
  anywhere; plain `http://` still works (the portal's URL download, a LAN
  catalog).
- **Chains on 2026-10-18** (`openssl s_client -showcerts`): `github.com` ->
  Sectigo DV E36 -> Sectigo Public Server Authentication Root E46, served
  cross-signed by USERTrust ECC; `release-assets` / `objects` /
  `raw.githubusercontent.com` -> Let's Encrypt YR1 -> ISRG Root YR, served
  cross-signed by ISRG Root X1.
- **The embedded set** (`firmware/src/platform/RootCerts.h`, 11 roots, 14.6 KB
  of PEM, copied verbatim from Mozilla's root store via certifi 2026.10.23;
  the eleven blocks are unchanged since 2026.07.22):

  | root | key | expires | why |
  |---|---|---|---|
  | ISRG Root X1 | RSA 4096 | 2035-06-04 | today's anchor for the release-asset hosts |
  | ISRG Root X2 | ECDSA P-384 | 2040-09-17 | Let's Encrypt ECDSA |
  | USERTrust ECC Certification Authority | ECDSA P-384 | 2038-01-18 | today's anchor for github.com |
  | USERTrust RSA Certification Authority | RSA 4096 | 2038-01-18 | Sectigo RSA |
  | Sectigo Public Server Authentication Root E46 | ECDSA P-384 | 2046-03-21 | github.com once the cross-sign goes |
  | Sectigo Public Server Authentication Root R46 | RSA 4096 | 2046-03-21 | Sectigo RSA, newer |
  | DigiCert Global Root G2 | RSA 2048 | 2038-01-15 | earlier GitHub asset hosts, Azure |
  | DigiCert Global Root G3 | ECDSA P-384 | 2038-01-15 | DigiCert ECC |
  | GTS Root R1 | RSA 4096 | 2036-06-22 | Google, many Cloudflare sites |
  | GTS Root R4 | ECDSA P-384 | 2036-06-22 | Cloudflare ECDSA |
  | Amazon Root CA 1 | RSA 2048 | 2038-01-17 | S3 / CloudFront |

  Checked with only these roots (`openssl s_client -CAfile roots.pem -no-CApath
  -no-CAstore -verify_return_error`): github.com, release-assets / objects /
  raw.githubusercontent.com, pages.github.com, www.cloudflare.com,
  s3.amazonaws.com, gitlab.com, codeberg.org and storage.googleapis.com all
  verify. A host under another CA needs its root added (below).
- **No clock, no date check.** The device has no RTC and this mbedTLS build has
  no `MBEDTLS_HAVE_TIME_DATE`, so certificate validity dates are not checked;
  signatures, chain and host name are. A pack's integrity is anchored in the
  catalog's SHA-256, and the catalog itself comes over this verified TLS.
- **How to update the roots:** (1) look at the chains with `openssl s_client
  -connect HOST:443 -servername HOST -showcerts`; (2) copy the root PEM blocks
  verbatim from Mozilla's store (e.g. certifi's `cacert.pem`); (3) record
  `openssl x509 -noout -subject -enddate -fingerprint -sha256` above each block
  in `RootCerts.h` and in this table; (4) re-run the `-CAfile` check above.
  Watch: Let's Encrypt's self-signed ISRG Root YR/YE (not in Mozilla's store yet)
  once the X1 cross-sign stops; the USERTrust and DigiCert G2/G3 roots expire in
  January 2038.
- **Memory.** This mbedTLS build allocates from internal RAM only
  (`CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC`): 16 KB in + 4 KB out record buffers plus
  handshake state, and ~16 KB while the 11 roots are parsed (freed when the
  handshake ends) -- roughly 40-60 KB of internal heap per connection, one at a
  time. Static RAM is ~51 KB of 320 KB and the canvas and pack tables live in
  PSRAM, so this fits; `[net] before/after TLS` lines log the free, largest and
  minimum internal heap and the free PSRAM so it can be confirmed on hardware.
  The handshake runs on the Arduino loop task, whose stack goes from 8 to 16 KB
  (`SET_LOOP_TASK_STACK_SIZE` in `NetFetch.cpp`, +8 KB internal RAM).
- **HTTP/1.0 for Get decks.** The body is read raw from the stream, so a chunked
  answer would corrupt it; HTTP/1.0 rules chunking out. GitHub's whole redirect
  chain answers HTTP/1.0 requests with a `Content-Length` (checked with
  `curl --http1.0`). The portal's request is unchanged (HTTP/1.1).
- **Flash:** the StickS3 build grows from 1,248,709 to 1,292,181 bytes (+43 KB,
  61.6 % of the 2 MB app slot), TLS included.

## 2026-10-18 – Get decks: the catalog, the download and where it lives

- **The last row of the Decks screen** ("+ Get decks" / "+ Descargar"), not a
  settings-home row: the home has 10 rows (another is on the way) and this is a
  deck action. A fresh device on the boot-time upload screen also offers it (a
  hold) once a home Wi-Fi is saved: the portal stops, Get decks runs, and the
  side button returns to the upload screen -- or into the quiz if a deck is now
  loaded.
- **Default catalog URL** (superseded the same day by `decks-v2`, see "Decks
  release" below)
  `https://github.com/dcarnicer/tangocho/releases/latest/download/catalog.txt`.
  It works only once the newest (non-pre-)release of a **public** repo carries
  `catalog.txt` and the packs, which the release workflow attaches only on
  request ("Before publishing"). A release without them makes "latest" answer
  404, which the device reports as "no catalog published at this URL yet". The
  portal's catalog field overrides it (e.g. a tag-pinned
  `releases/download/vX.Y.Z/catalog.txt`, or any http(s) host).
- **Catalog rules** (pure `catalog/` module, native-tested against the builder's
  output): no `#tangocho-catalog<TAB>N` first line -> not a catalog (an HTML
  error page, say); an unknown version -> refused ("update the firmware");
  otherwise each record is validated on its own and a bad one is skipped and
  counted, so one bad line does not hide the rest. A name must be safe as
  `/packs/<name>.tgc` with the portal's character set and no hidden names; sizes
  are 64 B..5 MB, cards 1..65535, `sha256` 64 hex digits. A bare-file-name `url`
  resolves against the **configured** catalog URL, not the post-redirect one
  (for GitHub that is a signed, expiring blob URL). At most 32 entries and a
  32 KB catalog body.
- **Download** (`NetFetch`, shared with the portal): free space is checked
  against the catalog size plus the portal's 96 KB reserve *before* connecting;
  the `Content-Length` must equal the catalog size; SHA-256 is computed while
  streaming (mbedTLS, hardware SHA) and compared, with the byte count, before
  the usual magic + `PackReader` probe and the rename of `/packs/.fetch.tmp` over
  the destination. Any failure removes only the temp. Afterwards `/packs` is
  rescanned through `portalPacksChanged()`, the portal's path.
- **"Already here"** is decided by existence and size: the same size marks a
  deck as on the device (a hold studies it), another size as an update (a hold
  downloads it, replacing the file). Replacing the loaded deck closes it first
  and reopens it afterwards, also when the download failed. A same-size file
  with other content is not detected (hashing the local file is a follow-up).
- **The portal's "download from a URL" now uses the same code.** Its messages
  are unchanged; one behaviour changed: a body shorter than its announced
  `Content-Length` is now "download failed" instead of being probed and possibly
  kept as a truncated pack.

## 2026-10-18 – NTP over the home Wi-Fi

- **The stored offset, or nothing.** NTP yields UTC; the study day needs the
  local offset. The NTP paths use the `tz` key the last phone sync left in NVS
  and **skip the sync** (logged) when it is absent rather than assume UTC: a
  wrong offset can move the 04:00 rollover across midnight and put the day off
  by one, which the index can never take back. In practice the offset is known,
  because the portal page that saves the home Wi-Fi also posts the browser's
  clock. It stays a snapshot: DST or travel is only corrected by opening the
  portal page again.
- **No radio just for the clock, except after a power cut.** NTP runs (3 s
  timeout, `HomeWifi::fetchUtcMs()`) when Get decks has connected, before the
  catalog read; a failure is logged and Get decks goes on. And when the boot
  shows the date question (power cut, or a wake that re-asks it) with a home
  Wi-Fi and the offset saved, the date screen joins in the background, once per
  boot: it is the one moment the day is unknown. Every other boot keeps the
  radio off.
- **The manual answer stays first-class.** The stepper works while the screen
  says "Syncing via <ssid>..."; confirming or skipping stops the join, radio
  off. Connected -> NTP (the loop blocks for at most 3 s, presses made meanwhile
  are dropped) -> radio off -> `applyWallClock()`, which dismisses the question
  as a phone sync does. A failed join or NTP leaves "No network (time): set it
  by hand". Joining in the background was chosen over a blocking "syncing"
  screen before the question: without the network that would cost the 15 s
  join timeout every time.
- **Power.** The CPU runs at 240 MHz only while the radio is on (`netRadioOff()`
  on every exit). The join and its outcome count as activity for the idle
  timers, so neither the 30 s dim nor the 2 min sleep can cut the join
  (up to 40 s since 2026-10-19, held off for all of it) + 3 s NTP short, and
  the status line gets a full timeout to be read. An idle
  timeout or an explicit sleep turns the radio off as for Get decks; a sleep
  while the question is open still re-asks it (and retries NTP) on the wake.
- **A new day under the settings.** `applyWallClock()` already gave an
  unanswered question (or the done screen) way to the new queue; on the portal
  and Get decks screens it now does the same for the screen the settings home's
  "Continue" returns to, so a sync there does not leave a stale "all reviewed".
- **Flash:** the StickS3 build grows by ~4 KB (the SNTP client is linked now).
  **Not verified on hardware.**

## 2026-10-18 – Integration review fixes

Found by a read-only review of the merged phase 2/4 branches (`integrate/2026-10-18`).

- **A catalog deck name may not end in '.'.** `x.` was accepted and saved as
  `/packs/x..tgc`, which the portal's delete refuses (it rejects any ".."), so
  the deck could never be removed again. `catalogNameIsSafe()` now refuses a
  trailing '.' too (native test).
- **Stale download/upload temps are removed.** `fetchPackFile()` measured the
  free space *before* removing a `/packs/.fetch.tmp` left by an interrupted
  download, and nothing else removed it, so a power cut mid-download kept up to
  5 MB occupied and every later download or upload failed "not enough space".
  `setup()` now removes `/packs/.fetch.tmp` and `/packs/.upload.tmp` right after
  mounting LittleFS (nothing can be in flight at boot), and the download and the
  portal upload discard their temp before measuring the space. `kFetchTmp`
  moved to `NetFetch.h` for that.
- **Unplugging a dark panel saves before sleeping.** On USB power the idle
  timeout saves and only blanks the panel; the uptime rule keeps advancing the
  day carry in RAM, and the unplug path went straight to `armSleep()` +
  `deepSleep()`, so a night on the charger lost those hours (04:00 rollover
  included) on the next wake. Every sleep of the running app now goes through
  `prepareDeepSleep()`: save (with the usual guard: a store that failed to load
  and has no answers is not written), portal and home Wi-Fi off, then
  `armSleep()`. The explicit sleep calls it before its notice, so the saved
  carry and the RTC timestamp describe the same moment. The critical-battery
  re-sleep at boot (keeps the first sleep's timestamp) and `halt()` (SRS maybe
  not loaded) stay as they were.
- **A pack change under the settings refreshes "Continue".** The portal (upload,
  delete, URL download) and Get decks reload, swap or close the live pack while
  the settings home waits to "Continue" into the quiz, detail or done screen,
  but only `netDownload()` refreshed the question kept for it, and only when
  it had closed the live deck itself to replace it (or none was open).
  Deleting every pack and pressing Continue drew a closed pack (crash);
  replacing or deleting the live pack showed the old question and a hold graded
  whatever card sat at that index in the new pack. `portalPacksChanged()`, the
  path both share, now notices when the live reader was replaced or closed:
  with a pack open it rebuilds the queue and builds the question Continue
  returns to (or the done screen); with none, Continue opens the deck list,
  whose "+ Get decks" row still works. The deck list was chosen over the
  boot-time upload screen because that one deliberately makes the side button
  inert, and the portal opened from the settings must stay leavable. A failed
  reload that kept the old reader keeps its question. Continue also restarts
  the answer clock of an unrevealed question, as a wake from a dark panel does:
  the question was hidden (or built) behind the settings, and that time must
  not grade it Hard. As a last line of defence, `drawQuiz()`, `drawDetail()`,
  `tapAction()` and `holdAction()` check `questionCard()` (pack open, a question
  built, its card readable) and otherwise draw "Cannot open pack / side hold:
  menu" or do nothing, so nothing is ever graded for a card that is not on
  screen.
- **A download no longer blocks the power button and the battery guard.** Get
  decks downloads block `loop()` for up to 10 min at 240 MHz, and the progress
  callback only watched the side button. It now also feeds the critical-battery
  guard every 10 s (`batteryCritical()`, shared with `loop()`) and polls the
  power button; either one cancels the download and records the sleep request,
  and `netDownload()` calls `sleepNow()` only after `fetchPackFile()` returned,
  so the temp is already removed and the old deck untouched (the wake reopens
  a deck that was closed to be replaced). A download is also refused on battery
  below the guard's resume level (6 %, `BatteryGuard::canResume()`), with
  "Battery low" in the footer. The portal's URL download has no progress
  callback and is unchanged (it is capped at 60 s).
- **"Study more" is for today only.** The done screen's +10 new-card override
  (`gExtraNew`) was never reset on a day change, so the next day started with
  yesterday's raised cap (and every further tap stacked on it). It now carries
  the day it was granted, and `extraNewToday()` drops it once the day index
  differs: one check at the point of use covers the uptime rollover, the sleep
  time, a manual date and a wall-clock sync alike, instead of a reset in each
  of those paths. Loading another deck still resets it, now also when the
  portal or Get decks swaps the live deck. Verified on the way: the NTP merge's
  `applyWallClock()` already gives the settings home's "Continue" a fresh
  question when a sync on the Wi-Fi or Get decks screen starts a new day.
- **An update that does not fit says what to do.** A download keeps the old
  copy until the new one validated, so updating a big deck needs room for both,
  and the footer only said "Not enough space". For an update (`~` row) that
  fails that way, Get decks now shows its error screen: "Not enough space" and
  "An update needs room for both copies. Delete the old one first: Settings >
  Wi-Fi, 192.168.4.1" (es: "Hace falta sitio para las dos copias...").

## 2026-10-18 – First boot formats a data partition with no LittleFS

- **Found while preparing an onboarding test.** The merged release image
  carries no filesystem (earlier docs said "an empty filesystem", which was
  wrong): the data partition is whatever was there before -- erased by a browser
  flasher, or another firmware's data. `LittleFS.begin(false)` fails on both, and
  the app stopped on "Filesystem not found / Run: pio run -t uploadfs", so no new
  user could ever reach the Wi-Fi upload screen.
- **Format only what is not ours.** `mountFilesystem()` formats the partition
  (with a "Preparing storage..." notice) only when it holds no LittleFS at all:
  neither block of the root metadata pair has the superblock's `"littlefs"`
  magic at byte 8. A LittleFS that is there but will not mount is damage, not a
  fresh device, and is never erased silently: the error screen ("Storage
  damaged") erases it only on a long press of the front button, after the press
  that woke the chip was released, then restarts. `LittleFS.begin(true)`
  (format on any failure) was rejected because it would wipe decks and progress
  on a transient or partial corruption without asking.

## 2026-10-18 – Default font: Noto Sans JP

- **Noto Sans JP Regular replaces Klee One SemiBold as the builder's default
  font** (decided with the maintainer; supersedes the "Default font: Klee One"
  bullet of the 2026-10-16 entry). The app is about *recognising* kanji in
  print, so the glyphs should look like the gothic learners meet in real texts
  (and in WaniKani) rather than Klee One's textbook (教科書体) style. Stroke
  shapes for writing are still shown by the KanjiVG stroke animation, which
  does not depend on the font. Klee One stays available: `fetch --klee-one`,
  then `build --font cache/fonts/KleeOne-SemiBold.ttf`.
- **Regular, not Medium**, after comparing previews: Medium clogs dense kanji
  at the 40 px option size, and light ink on the dark panel already looks
  heavier on the real screen than in a preview.
- **M5GFX's built-in `lgfxJapanGothic_*` fonts were rejected**: they stop at
  40 px (the prompt is 96 px), are 1bpp with no antialiasing, and cost ~534 KB
  of app flash per size. Packs keep their pre-rendered glyphs.
- **Pinned download.** `fetch` gets the Japanese subset OTF and the OFL
  `LICENSE` from the noto-cjk `Sans2.004` release tag (the latest Sans release,
  byte-identical to `main` today) into `cache/noto/`.
- **No format or layout change.** Both fonts have the same vertical metrics
  (1160/-288 per 1000), so text line heights and ascents in the header are
  unchanged. N5 builds for en/es/fr/pt and N4-N1 for es keep every card and
  every text glyph (œ, ç, ã, õ included). Packs grow ~4-7 % because gothic ink
  fills more of the em square (N5 es 375,356 -> 401,816 bytes; N3 es 1,738,280
  -> 1,829,012; N1 es 5,765,932 -> 6,026,068, which still fits the StickS3's
  6,225,920-byte LittleFS partition, but with little room to spare). Meaning
  distractors are ranked from the font's own bitmaps, so they shift too (N5 es:
  the first distractor changes on 28 of 79 cards).
- The UX mockups (`tools/ux-mockups/`, `docs/ux/`, `docs/ux-refresh.md`) were
  rendered with Klee One and are left as they are: they show layout, not the
  final typeface, and `render.py` still reads `cache/fonts/KleeOne-SemiBold.ttf`
  (fetch it with `--klee-one`).

## 2026-10-18 – Decks release: `decks-v<format>` instead of `latest`

- **Why.** The default catalog, `releases/latest/download/catalog.txt`, needed
  the newest release to carry the packs, but `release.yml` attached them only on
  an opt-in dispatch: any tag-push firmware release (never with packs) would
  become "latest" and break Get decks. There was no release yet, so it 404'd.
- **The decks get their own release with a fixed tag, `decks-v<pack format
  version>`** (`decks-v2` for format v2), created with `--latest=false` so it is
  never "latest" and no firmware release can hide it. `.github/workflows/decks.yml`
  (manual dispatch only) builds, checks and publishes it; a rebuild replaces the
  assets in place (`gh release upload --clobber`, packs first and the catalog
  last, so a device reading the new catalog finds the new packs) and refreshes
  the title and notes. A run publishes its whole set: `catalog.txt` lists exactly
  the packs it built, and `.tgc` assets left by an earlier run that it did not
  build are deleted, so the release and its catalog always agree. A format bump
  publishes a new `decks-v<N+1>` release and old firmware keeps reading
  `decks-v<N>`, so it never downloads a pack it cannot open.
- **Firmware default** (supersedes the "Default catalog URL" bullet of "Get
  decks: the catalog, the download and where it lives"):
  `HomeWifi::kDefaultCatalogUrl =
  https://github.com/dcarnicer/tangocho/releases/download/decks-v2/catalog.txt`,
  to change together with the pack reader's version. The portal's override field
  stays. Until `decks-v2` exists the URL answers 404, which the device reports as
  "No catalog published at this URL yet" -- still accurate, and also right for a
  future firmware whose `decks-v<N>` is not out yet.
- **Redirects and roots still hold.** `releases/download/<tag>/<asset>` is one
  hop shorter than `latest`: `github.com` answers 302 straight to
  `release-assets.githubusercontent.com` (signed URL), which answers 200 with a
  `Content-Length` to an HTTP/1.0 request (`curl -sIL --http1.0` on KanjiVG's
  r20260714 asset, 2026-10-18). Same hosts, so the embedded roots ("HTTPS for Get
  decks") are unchanged.
- **The tag is derived, not typed.** The workflow reads every pack's format
  version from `tangocho-pack inspect`, fails if they disagree, and publishes to
  `decks-v<that>`. It reads the per-pack cap `kCatalogMaxPackBytes` (5 MiB) from
  `firmware/src/catalog/Catalog.h` and fails if a pack is over it (Get decks
  would skip that record). It also fails unless the builder's default font is
  Noto Sans JP, the font the notes credit, so the attribution cannot go stale.
- **Default set**: JLPT N5..N1 and the full Jōyō deck, each in es and en, all
  with `--strokes` (12 packs: `n5-es.tgc` .. `n1-en.tgc`, `joyo-es.tgc`,
  `joyo-en.tgc`). Levels, languages and the Jōyō deck are dispatch inputs
  (validated against fixed lists and passed through the environment), plus
  `publish` (off: build, check and keep a workflow artifact only).
- **The Jōyō deck** (`tangocho-pack build --joyo`) is KANJIDIC2 grades 1-6 and 8
  = 2,136 kanji, named `Joyo kanji`: deck names stay ASCII because the device
  draws them in its built-in font, which has no "ō" (the builder now warns about
  a non-ASCII name). Its cards are in **school order** -- grade 1..6, then 8, each
  by newspaper frequency, kanji with no frequency rank last (fewer strokes first)
  -- because a pack's card order is its `level` hint, the order the device
  introduces new cards in (docs/srs.md). A JLPT order would only replay the N5..N1
  decks back to back; school order is the curriculum Japanese learners follow and
  starts with the simplest, most frequent kanji (日一人年大十二本中出...).
  `--order jlpt|grade` overrides either default.
- **Sizes in pack format v1** (Klee One, `--strokes`, built 2026-10-18): N5 0.42
  MB, N4 0.91, N3 2.03, N2 2.02, N1 6.80, Jōyō 11.62 (es; en within 0.1 %). N1
  and Jōyō are over the 5 MiB cap and the StickS3's 5.9 MB filesystem, so the
  default set only passes the workflow's check with pack format v2's compression;
  until then a run with those decks fails before publishing anything.
- **`release.yml` no longer builds packs** (supersedes the "Prebuilt packs are
  opt-in" bullet of "Release artifacts"): the `build_packs`/`packs_jlpt`/
  `packs_langs` inputs and the packs job are gone, the rest is unchanged. The
  firmware notes link to the decks release named in that firmware's own
  `kDefaultCatalogUrl` (read from `HomeWifi.h` when the release is made), for
  Get decks and for manual download.
- **Still open:** running the decks workflow is a maintainer decision, blocked
  on the licence of the tanos.co.uk JLPT lists ("Before publishing" in the
  roadmap).
- **Catalog order = learning order** (added at integration). Get decks lists
  decks in catalog order (own language first), and `catalog` sorted by file
  name put `joyo-*` first and N5 last. `tangocho-pack catalog --order NAMES`
  lists named packs first; `decks.yml` passes its build order, so the catalog
  reads N5, N4, N3, N2, N1, Joyo per language and a new device's selection
  starts on N5.

## 2026-10-18 – Get decks from the portal page; own language first

- **One step from the page.** With a home Wi-Fi saved, the portal page's Home
  Wi-Fi section has a **Get decks now** button (`POST /getdecks`); saving the
  network redirects to `/?wifi=saved#home`, which confirms the save and points
  at it. The device stops the portal and opens Get decks: the boot-time upload
  screen's hold, now one function (`wifiToGetDecks()`), from the boot-time
  portal and the Settings one alike. Its exit is the existing one: from the
  boot-time state the upload screen again, or the quiz once a deck is loaded;
  from Settings the deck list, whose side button goes to the settings home. The
  boot-only upload-ready flag is not touched. No home Wi-Fi saved: no button,
  and `POST /getdecks` answers 400.
- **The response goes out before the AP goes down.** As with the URL download,
  the handler only records the request and sends the page; `poll()` calls the
  new `Hooks::onGetDecks` 1 s later, so `WifiPortal` still never reaches into
  `main.cpp`. The WebServer closes the connection right after `send()` and lwIP
  delivers the buffered page in the background, so leaving on the very next
  poll could pull the AP from under it; a second is ample on a local link. A
  side press, an upload that starts the quiz or the idle timeout within that
  second stops the portal, and `end()` drops the request. `loop()` ignores the
  Wi-Fi screen's input once `poll()` has left it, so a press in that iteration
  cannot `closeWifi()` over the Get decks screen. The page says the device
  leaves this Wi-Fi to download over the home network, that the phone can go
  back to its own network, and to follow the device screen; the switch undoes
  an idle dim, since typing on the phone is not button input. A network
  forgotten within that second gets Get decks' own "No home Wi-Fi saved".
- **Own language first.** Get decks orders the catalog so that the decks whose
  `lang` is the screen's language come first, in catalog order, followed by all
  the others in catalog order (a stable partition, `orderCatalogForLang()` in
  the pure `catalog/` module, native-tested); nothing is hidden. The language is
  the string table the screens are drawn with: the Language setting, or the
  pack's language under Auto (`uiLangCodeFor()` through `setUiForLang()`).
  After every pack was deleted under Auto it stays the last pack's language,
  which is what the screen still shows. The primary subtag is compared without
  case (`es-MX` counts as Spanish). The selection still starts on the first
  deck not on the device, so now in the user's language when there is one. A
  fresh device has no pack, hence an English UI under Auto; so the page's button
  also posts the phone's `navigator.language` (hidden field, filtered to
  letters, digits and `-`), and when the setting is Auto **and no pack is
  open** that tag orders the list instead (also after every pack was deleted).
  The screens stay in their own language; the hint lives until Get decks closes
  and the boot-time hold sends none.
- **Flash:** +3.8 KB on the StickS3 build. **Not verified on hardware.**

## 2026-10-18 – Pack format v2: compressed glyphs and strokes

- **Why.** Raw 4bpp bitmaps made packs ~5.5 KB per kanji: JLPT N1 with
  `--strokes` was 6.8 MB and a Jōyō-sized pack 11.6 MB, over the 5 MB per-pack
  cap and the StickS3's 5.9 MB filesystem. Set 0 (96 px) alone was two thirds
  of a pack, and most of its pixels are 0 or 15.
- **Glyphs: encoding 1, a nibble-code RLE** (docs/pack-format.md). The stream is
  4-bit codes, high nibble first like the pixels: `1..14` one anti-aliased
  pixel, `0 L` / `F L` runs of 0 / 15, `0 0 L` copy the next `L` pixels from the
  row above; lengths are 1–3 codes (1..330). Pixels run on across row ends. The
  length is implied by the codes and never exceeds the raw size, so the glyph
  table did not change. The builder keeps encoding 0 whenever RLE is not
  strictly smaller (it never is for an empty glyph), so the worst case never
  grows. The encoder is greedy (copy if it covers >= 3 pixels and more than a
  run, else a run, else a literal); an optimal parse was only 0.1–0.2 points
  better.
- **Measured before choosing** (N4, 166 kanji, set 0 / set 1 as % of raw, Klee
  One | Noto Sans JP Medium): the crude byte RLE 31/70 | 26/59; a byte-oriented
  code (2-bit op + 6-bit count: zero run, ink run, literal block) 35/70 |
  31/69, because two thirds of the anti-aliased runs are a single pixel and a
  byte-aligned code pays a whole byte for each; the nibble code without copies
  23/50 | 20/43; **with copies 21/46 | 14/32**; zlib per glyph 25/54 | 15/37.
  Copies from up-left/up-right gained nothing (< 0.1 point). The brief asked
  for a byte-oriented code; the nibble one was kept because it is a third
  smaller and decodes with the same "next nibble" step the raw format already
  uses (no tables, no bit fields across bytes).
- **Stroke masks: encodings 1 and 2.** Alternating run lengths, empty first,
  1–3 nibble lengths (0..285), trailing empty pixels implied; encoding 2 codes
  each row XOR the row above (a vertical stroke becomes two runs). Per mask the
  builder stores the smallest of raw, 1 and 2. On N4: plain runs alone ~50 %,
  row XOR alone ~43 %, the per-mask best 33 % (zlib per mask 56 %, over a card's
  whole mask data 37 %).
- **Stroke layout change.** A stroke entry had no free byte, so v2 reuses the
  block's reserved u32 for the offset of the card's first mask and replaces each
  entry's absolute `data_off` with `encoding`, `reserved` and a u16 `size`; masks
  are back to back in stroke order. Entries stay 8 bytes, sizes are exact (the
  reader validates and fetches exactly), and the v1 per-mask 4-byte padding
  goes. `strokeAt(i)` sums the sizes of the entries before `i` in one read.
- **Why not deflate (miniz / the ROM's tinfl).** Per bitmap it is not smaller
  (numbers above), and compressing across bitmaps, where it would win, breaks
  the random access the reader relies on. Inflate also needs an ~11 KB
  decompressor state plus a dictionary window or the whole output, more flash,
  and a second implementation to cross-check in tests; the RLE decoders are
  ~200 lines with no state beyond the caller's bitmap and a 256-byte read
  window.
- **Results** (`--lang es --strokes`, defaults 96/40/18/20 px; v1 → v2 bytes):

  | deck | kanji | Klee One v1 → v2 | Noto Sans JP v1 → v2 |
  |------|------:|------------------|----------------------|
  | N5   |    79 | 424,906 → 119,944 | 459,906 → 107,440 |
  | N4   |   166 | 908,352 → 280,944 | 975,980 → 238,980 |
  | N3   |   367 | 2,027,180 → 644,120 | 2,150,336 → 539,576 |
  | N2   |   367 | 2,019,558 → 643,092 | 2,142,434 → 533,712 |
  | N1   | 1,232 | 6,795,127 → 2,236,624 | 7,160,003 → 1,837,008 |
  | Jōyō (grades 1–6 + 8) | 2,136 | 11,619,375 → 3,691,532 | 12,271,851 → 3,022,048 |

  Ratios in the Jōyō build: set 0 23 % (Klee) / 16 % (Noto), set 1 50 / 36 %,
  text sets 58–65 %, masks 34 %; the stroke section is ~340 B per kanji (was
  ~800 B). Every pack fits the 5 MB cap; the Jōyō pack with strokes is 3.7 MB
  with Klee One, a little over the ~3.5 MB target, and 3.0 MB with Noto. Pixels
  are unchanged: the firmware reader decodes the v2 N1 and Jōyō packs to the
  same bitmaps as the v1 builds (checked by hashing every glyph and mask).
- **Compatibility.** `version` is 2; readers accept 1 and 2 (in a v1 pack every
  glyph must be encoding 0 and blocks use the v1 layout), so the packs already
  on devices keep working. Firmware from before this change checks
  `version != 1` and refuses a v2 pack with "unsupported pack version" before
  reading any bitmap. The builder writes v2 only.
- **Firmware.** `pack/Rle.{h,cpp}` (pure, native-tested) decodes through a
  `ByteIn`: memory, or a 256-byte window refilled from the `PackSource`.
  `readGlyphBitmap`/`readStrokeBitmap` decode transparently, so the renderer
  and the stroke animation draw decoded data as before. The renderer now also
  keeps the decoded set-0 glyph in its scratch buffer, so the quiz's redraws
  (every button press) skip the read and decode. +1.9 KB of flash. With
  `TGC_QUIZ_LOG` (`sticks3-dev`) an `R` line gives the prompt kanji's draw
  time and the fetch (read + decode) time inside it, and the full stroke frame's
  draw time; not yet measured on hardware.
- **Tests.** `tangocho-pack fixture` also writes `fixtures/rle_vectors.bin`
  (synthetic edge cases, every glyph and mask of `mini.tgc` with its decoded
  bitmap, malformed streams); the firmware's `test_rle` suite decodes all of it
  and reads the v2 `mini.tgc` against it. `fixtures/mini_v1.tgc` is the last v1
  fixture, frozen, for the v1 reader test. The byte-identity baseline of the
  no-strokes writer is now `tests/data/mini_v2_baseline.tgc`.

## 2026-10-18 – Portal over the home Wi-Fi; task-oriented page; Wi-Fi menu

- **Why.** Tested on hardware the same day: everything worked, but (1) the
  page was ordered packs → upload → URL download → home Wi-Fi → catalog →
  statistics, which reads backwards for a first setup; (2) using the page put
  the phone on the device's open access point, without internet; (3) Settings
  had a single "Wi-Fi" row. Wi-Fi stays **off by default**: the radio runs only
  while the Wi-Fi screen is open (5 min idle timeout, HTTP requests count),
  during Get decks and the new network test, and for the one NTP sync after a
  power cut.
- **Two modes, one page** (`WifiPortal::Mode`). *Setup mode* is the open
  access point of before (`begin()`). *Home mode* (`beginHome()`) serves the
  same WebServer on the station IP after the app joined the saved network with
  `HomeWifi` (its 15 s timeout and failure reasons) and ran NTP as Get decks
  does. The portal never owns the station: `end()` leaves it up and the app
  turns it off (`stopPortal()` → `netRadioOff()`), so the radio and CPU rules
  stay in main.cpp (240 MHz only while the radio is on, 80 MHz on every exit).
  "Web portal" opens home mode when a network is saved, else setup mode;
  "Setup mode" forces the access point. A failed join shows why with "tap: try
  again, hold: setup mode" (a hold during the join skips it). At boot with no
  deck: no network → setup mode as before; a network → home mode, **falling
  back to setup mode by itself** when the join fails, the reason on screen,
  because that screen has nothing else to offer.
- **Switching.** Once a network is saved, the setup-mode page offers **Switch
  to my Wi-Fi** (`POST /home`), staged like "Get decks now" (the 1 s grace is
  now a shared `Leave` stage): the response page tells the user to go back to
  their Wi-Fi and open the address or QR code on the device, then
  `Hooks::onSwitchToHome` → `openPortal(Home)`. In home mode the same POST is
  **Reconnect** (after saving another network). **Get decks on the device
  screen** (`POST /getdecks`) stays in setup mode, unchanged; home mode lists
  the decks on the page instead.
- **QR codes** with M5GFX/LovyanGFX's own `qrcode()`, no new library. The
  version comes from `qrVersionForBytes()` (byte mode, ECC level L, which is
  what `qrcode()` uses), and the code is drawn exactly `modules × px` wide
  inside a white square with a **2-module quiet zone** (the spec's 4 would cut
  the modules from 4 to 3 px on the 135 px screen; phone cameras read 2 fine
  against the black surround -- to confirm on hardware). Setup mode:
  `WIFI:T:nopass;S:<ssid>;;` with `\ ; , : "` escaped (`wifiQrOpenNetwork()`,
  native-tested); a tap swaps it for `http://192.168.4.1/`. Home mode:
  `http://<ip>/`. Portrait stacks the QR (116 px for version 2) over the text,
  landscape puts it on the left; a URL too wide for the 1x line drops
  `http://` and the slash.
- **The catalog on the page.** Home mode reads it from `poll()` right after the
  server starts (one iteration to paint "reading catalog...", then the blocking
  `fetchCatalog()`, now shared with Get decks and the test; the page
  meta-refreshes every 2 s meanwhile), with "Try again" on a failure and a new
  read when the catalog URL changes. Rows are ordered by `orderCatalogForLang()`
  with `catalogOrderLang()`: the device UI language, else the page's `?lang=`
  choice, else the browser's top Accept-Language tag (any language, as Get
  decks uses `navigator.language`). Each row's state (Download / Update / On
  the device) is `catalogDeckState()`, the size rule the device list now shares.
- **Downloads from the page.** `POST /deck` (by name; only a catalog deck that is
  not already on the device) is staged: one poll paints the device screen, the
  next runs `Hooks::onDeckDownload` → `downloadCatalogDeck()` in main.cpp, the
  function Get decks now uses too: refused on battery below 6 %, the live deck
  closed and reopened, `fetchPackFile()` with size, SHA-256, free space + the
  96 KB reserve, magic + probe and the atomic rename, then
  `portalPacksChanged()`. The side button cancels; the power button and a
  critical battery cancel and sleep, as before. **One download at a time**:
  while one is staged or running, another download, a delete, an upload, a URL
  download and a switch are refused ("busy"). The progress callback
  (`netProgress()`) redraws the Wi-Fi screen and calls
  `WifiPortal::serviceDownload()`, which answers the page at most every 100 ms:
  `GET /` is then a small progress view (meta-refresh 2 s, no script) and
  `/api/status` gives the same as JSON. Accepted gap: an upload posted from
  another tab during a download is read (and discarded) by the WebServer inside
  that callback and can stall the TLS stream past its 15 s idle timeout; the
  progress view itself has no forms.
- **Memory.** In home mode a TLS download runs while the WebServer is up: still
  one TLS connection at a time, plus at most one short plain-HTTP client served
  between body chunks. New `[net] home portal up` and `[net] page download
  start/end` heap lines join the existing `before/after TLS` ones. **Not
  measured on hardware.**
- **mDNS.** Home mode also answers as `http://tangocho.local/` (ESPmDNS, started
  and stopped with the server). Cost **+25.9 KB of flash** (1,386,821 vs
  1,360,889 bytes on the StickS3) and an mDNS task while home mode runs. Kept
  because a bookmark survives a new DHCP address on iOS/macOS/Windows; Android
  resolves `.local` unevenly, so the QR code and the IP stay primary.
  `-DTGC_PORTAL_MDNS=0` drops it.
- **The page**, one self-contained HTML, no external assets: a status line
  (decks on the device, free space, "via <home network>" or "on the device's
  own network <AP>"), the clock line, a one-shot notice, then the task: *first
  setup* (no network saved): step 1 "Connect the device to your Wi-Fi" (SSID
  with the scan's suggestions, password), step 2 what comes next; *setup mode
  with a network*: Get decks = Switch to my Wi-Fi / Get decks on the device
  screen; *home mode*: the catalog. Then **Your decks** (the loaded one marked,
  delete), then **Advanced** as a closed `<details>` (upload, URL download,
  catalog URL, home Wi-Fi change/forget/Reconnect, statistics, JSON links),
  opened when the last action was one of these. POST handlers now redirect
  (303) with a one-shot notice instead of separate result pages; the leave
  pages and the upload result stay standalone (after a boot-time upload the
  device moves into the quiz and stops the portal right after its response). Script stays minimal: the `POST /time` clock script
  (its messages now come from data attributes), `confirm()` on delete/forget
  and `navigator.language` for Get decks; every form works without it.
- **Language.** `portalPageLang()`: the device UI language (the Language
  setting, or the loaded deck's under Auto); when Auto has no deck, the page's
  `?lang=` link (kept for the session), else the highest-q English or Spanish
  Accept-Language entry, else English. The strings live in `portal/PortalText`
  (English defaults, Spanish overriding each by name; a native test checks the
  Spanish table is complete). The device screen's status line from the portal
  (`lastMessage()`) stays English, as before.
- **Settings › Wi-Fi.** Row 6 becomes **"Wi-Fi »"** (Font0 has `»`, CP437 0xAF,
  not `›`), so the settings home keeps 11 rows; it opens a list in the
  settings style: **Web portal**, **Home: <network>|none** (a test: join, IP,
  RSSI with a word from `rssiQuality()`, the catalog -- deck count or the
  error, which is the end-to-end check that the host is reachable, TLS
  included -- and the network time when the offset is saved, applied like any
  NTP sync; then radio off; a hold repeats), **Setup mode** and **Forget
  network** (a Cancel/Forget picker with Cancel selected, so it takes a tap and
  a hold; with nothing saved, a note). The side button goes back to the list,
  and from there to the settings home.
- **The boot-only upload flag is unchanged** (set only at boot; the side button
  is inert while there is no deck). Setup mode still moves into the quiz as
  soon as an upload brings a deck. Home mode does not: its page is where the
  decks come from, and leaving under it would cut the page off mid-use; once a
  deck is loaded the screen says "side: start studying" and the side button
  stops the portal and starts the quiz.
- **Security.** Home mode exposes the unauthenticated page to the whole home
  network while the Wi-Fi screen is open -- the same trade-off as the open
  access point (anyone in radio range), stated on the page, in README and in
  `WifiPortal.h`. The password stays write-only: never in a page, the JSON or a
  log.
- **Kept:** the dim/sleep timers and their activity accounting, radio off and
  80 MHz on every exit, the battery and power-button guards during downloads,
  the boot-only upload flag, the already-here/update rule, NTP on connect.
- **Flash:** StickS3 1,319,353 → 1,386,821 bytes (+67.5 KB, 66.1 % of the
  2 MB slot): mDNS 25.9 KB, the rest the QR encoder, the page code and the two
  string tables. Static RAM 51,164 → 54,148 bytes. Pure helpers in
  `portal/PortalLogic` with native tests (`test_portal`). **Not verified on
  hardware.**

## 2026-10-18 – JLPT level lists: licence verified (CC BY)

- **The open "Before publishing" item is closed.** The N5-N1 level of each
  kanji (`jlpt_new` from davidluzgouveia/kanji-data, MIT) comes from Jonathan
  Waller's JLPT Resources (tanos.co.uk), whose "Use my data!" page licenses
  everything not for sale under **Creative Commons BY**: use freely, credit the
  site. CC BY content may go into our CC BY-SA packs with that credit, which the
  release notes, README and docs/data-sources.md already give.
- **Evidence is archived, not live:** tanos.co.uk no longer resolves (checked
  2026-10-18), so docs/data-sources.md quotes the page and links the Wayback
  Machine copy (2025-01-17 capture of a page updated 2011-10-12).
- **No other source needed.** JLPT has published no official kanji lists since
  2010; every N-level list is a community reconstruction, and the open ones
  found (e.g. OpenJLPT, CC BY-SA 4.0, 2,211 kanji, the same counts per level)
  are themselves derived from the tanos lists. KANJIDIC2's own `jlpt` field is
  the pre-2010 four-level scale (old level 2 spans N3 and N2), so it stays the
  fallback only.

## 2026-10-18 – Long readings: one row per option instead of the 2x2 grid

- **Found on hardware:** 「ちいさい」 was cut with an ellipsis. A portrait grid
  cell leaves 61 px for text, i.e. 3 kana at either kana size (18 or 20 px,
  full-width advances), and 406 of the 1,777 kun readings the Jōyō deck asks
  are 4-6 kana. Not a regression of the font change: Klee One has the same
  advances.
- **Rule:** the grid stays when every option fits a cell (large kana, else the
  small text, as before); otherwise all four options become full-width rows
  (the meaning layout), in large kana when they fit the row, which holds 6 (the
  longest first reading in Jōyō, e.g. うけたまわる). A row is 24 px tall in
  portrait; the 20 px kana ink fits it although its 30 px line box does not.
  `tangocho-pack preview` mirrors the rule.

## 2026-10-18 – About screen and firmware version

- **Why.** Before the first firmware release (v0.1.0): the packs are CC BY-SA
  and redistribute KANJIDIC2, KanjiVG, the tanos.co.uk JLPT lists and glyphs
  rendered from Noto Sans JP, but the device itself showed no attribution (the
  last open item of "Attribution for redistributed data" in the roadmap); and
  nothing told which build a device or a portal page runs.
- **The version string.** `firmware/scripts/version.py`, a PlatformIO `pre:`
  script on every board env: `$TGC_VERSION` if set, else `git describe --tags
  --always --dirty --match "v[0-9]*"`, else `"dev"`; characters outside
  `[0-9A-Za-z._+~-]` become `_`, 40 at most. The `--match` matters: the nearest
  tag in this repo is the decks release `decks-v2`, which would otherwise name
  firmware builds `decks-v2-9-g5be0ac9`.
  - **One file sees it.** A global `-D` changes every compile command, so each
    commit would rebuild the Arduino core and every library. The define goes to
    `src/Version.cpp` only (`env.AddBuildMiddleware()`), and the rest of the
    firmware calls `tgc::firmwareVersion()`; a new version recompiles that file
    and relinks (checked). `Version.cpp` falls back to `"dev"` without the
    define, and the native env never compiles it, so the pure modules and their
    tests do not depend on it.
  - **Per context.** Local: `git describe` (`v0.1.0-3-gabc1234-dirty`, or the
    commit id while no `v*` tag exists). CI (`ci.yml`): the shallow checkout has
    no tags, so the commit id. Release (`release.yml`): the firmware job exports
    `TGC_VERSION` = the resolved tag as job env (never interpolated into a
    script), and a new step fails the job when `strings firmware.bin` does not
    contain it (a tag with characters the script replaces). Permissions are
    unchanged. A manual dispatch builds the dispatched ref and labels it with
    the input tag, as its release name already did.
  - **Where it shows:** the first boot log line `Tangocho <version>`,
    `"version"` first in `/api/stats` and `/api/status`, Settings › About and
    the portal footer.
- **Settings › About.** A 12th settings row, "About" / "Acerca de", after
  Sleep (the group refactor of docs/ux-refresh.md moves it under `Device ›`).
  Built-in Font0 only, so it works with no deck. Two groups:
  - *Firmware:* "Tangochō" in the 2x font (Font0 has no "ō": a 6x2 px macron
    is drawn over the "o", whose rows 0-1 are blank), the version, "Firmware:
    MIT", "Decks: CC BY-SA", `github.com/dcarnicer/tangocho`.
  - *Deck:* "Deck: <name>" ("none" with no deck) and its credits:
    KANJIDIC2 (c) EDRDG, CC BY-SA 4.0; KanjiVG (c) Ulrich Apel, CC BY-SA 3.0,
    only when the loaded pack has a stroke section (or no deck is loaded);
    Jonathan Waller (tanos.co.uk), CC BY; Noto Sans JP, SIL OFL 1.1. "(c)"
    because Font0 has no copyright sign. The strings live in `src/Credits.h`,
    shared with the portal; labels are in the `ui()` tables (yellow, the value
    follows on the same line).
  - *Layout:* `ui/TextLayout.h`, pure and native-tested: wraps by code points
    (Font0 is 6 px monospace) at spaces; U+00A0 in Credits.h keeps "CC BY-SA
    4.0", "Ulrich Apel" or "Noto Sans JP" on one line (Font0 draws it blank);
    a word longer than a line breaks after '/' or '-' (the URL, a long `git
    describe`). Paging keeps a group together when it fits an empty page, and
    everything goes on one page when it fits. Checked with a host build of the
    same calls rendered with the vendored Font0: StickS3 portrait 1 page in
    English (content to y = 233 of 240), 2 in Spanish; landscape 2 in both;
    T-Display 1 in both orientations. When paged, the footer says "1/2  tap:
    more".
  - *Input:* as Statistics: the side button returns to the settings home; a
    front tap turns the page (after the last, back to the first). Presses count
    for the dim and sleep timers as on every screen.
  - *Spanish header:* "ACERCA DE" and "lateral: atrás" (54 + 84 px) do not fit
    135 px, so on that screen the hint moves to the footer. Other Spanish
    headers (VELOCIDAD, ESTADISTICAS...) already overlap the hint in portrait;
    left to the UX refresh's hint bar.
- **The settings home scrolls in landscape.** 12 rows at the 10 px floor below
  the 20 px top need 140 px of 135. Squeezing the top margin would fit exactly
  once and never again, so the list shows 11 rows and follows the highlight as
  the Get decks list does, with a 2 px scroll bar in the right margin. Portrait
  (18 px steps) and the T-Display (12 px in landscape) still show all 12.
- **Portal footer.** The main page ends with one small `<footer>`:
  "Tangochō <version> · MIT-licensed firmware · Decks: CC BY-SA. Kanji data: …;
  stroke order: …; JLPT levels: …; glyphs: …" and the repository link, from
  the same Credits.h strings ("(c)" becomes ©). Two new PortalText strings in
  English and Spanish; a native test checks both templates take exactly the
  arguments passed.
- **Accepted gap:** a pack records no list of its sources, so the device shows
  these credits for any deck, including one built with another `--font` or
  from WaniKani. A pack-format field (e.g. an attribution string) would fix
  that; the published decks need none.
- **Flash:** StickS3 1,386,965 → 1,395,241 bytes (+8.1 KB: version 0.4 KB,
  About and TextLayout 5.9 KB, portal footer 1.8 KB), static RAM 54,148 →
  54,156 bytes. **Not verified on hardware.**

## 2026-10-18 – v0.1.0: how the release images are flashed

- **The merged image is flashed in DIO.** `pio run -t upload -v` writes these
  boards with `--flash_mode dio` (the app switches the flash to QIO itself);
  `merge_image.py` used QIO, so its default is now DIO to mirror the USB upload.
- **Correction:** the 2026-10-17 "Release artifacts" entry says PlatformIO
  omits `boot_app0.bin` for our table. It does not: its upload writes
  `boot_app0.bin` at `0xe000`, over the unused `phy_init` partition. The merged
  image leaves it out, which is what a table without OTA needs.
- **A merged image erases the settings.** `merge_bin` pads the gaps with
  `0xFF`, so writing it at `0x0` clears NVS (home Wi-Fi, preferences, time
  zone) up to the end of the app; LittleFS starts after the 2 MB app slot and
  keeps the decks and the study progress. Updates should therefore use the
  app-only image at `0x10000`; README and the release notes say so.
- **Browser path:** ESP Web Tools needs a page that serves the image and the
  manifest together, so "point a page at the release's manifest" (as the docs
  said) does not work. The documented browser path is Espressif's esptool-js
  flasher with the merged image at `0x0`; the manifests stay in the release for
  the install page prepared on 2026-10-22 (see the entry below).
- **Verified on hardware** (v0.1.0-rc1, StickS3): the esptool path — the merged
  image booted, kept 30 SRS records and the decks, came up with no settings,
  opened setup mode with its QR and served the portal. The browser path was
  then verified with rc2 and rc3 (esptool-js; with Erase Flash first, rc3 came
  up as a new device: language picker, setup mode, portal). Without Erase
  Flash the decks stay, so there is no picker and a power-cut date question
  follows (the settings, hence the Wi-Fi and zone for NTP, are gone). Not
  verified: the T-Display-S3 merged image.

## 2026-10-18 – First-boot language picker

- **Why.** The Language setting defaults to Auto (follow the loaded deck), so
  a brand-new device, which has no deck, showed its first screens (the setup
  screen's "Scan to join" and the rest) in English, and Settings cannot be
  reached before a deck is loaded. Agreed for v0.1.0.
- **When.** Once, at boot, when NVS `tangocho`/`ui` is **absent**
  (`Preferences::isKey()`: "never chosen" is not a stored Auto) **and**
  `/packs` holds no deck: a new device, or one whose flash was erased. Not
  after a merged-image reflash of a device that still has decks (the merge
  pads the NVS, the decks stay): Auto follows the deck there, as before. Not
  on any later boot, since the choice is stored. The rule is
  `firstBootLangPicker(prefStored, hasDecks)` in `ui/UiLang.h`, native-tested.
  Accepted side effect: a device that never stored the preference (Auto was the
  silent default) and whose decks were all deleted asks once on its next boot.
- **What.** `Screen::FirstLang`, in the choice-screen look (`drawRow()`, top
  40, 40 px step, shrunk above the hints in landscape): "English", preselected
  as the default that needs no browser to guess it, and "Español"; a neutral
  header "LANGUAGE / IDIOMA" made of both tables' `langTitle`; the button hints
  of both tables, each in its own language ("tap: other  hold: OK", "toque:
  otro  larga: OK"), one line each in landscape and on the T-Display, two each
  in the StickS3 portrait, where the Spanish line is 1 px too wide. Tap moves,
  hold chooses, the side button does nothing (nothing to go back to, as on the
  boot screen that follows). It runs in `loop()` like every screen, so presses
  count for the dim and sleep timers and Auto orientation turns it.
- **Then.** The row becomes an **explicit** preference
  (`firstBootLangPref()`: English or Spanish, never Auto), stored in `ui` and
  applied with `setUiForLang()`; the boot goes on with `openBootUploadScreen()`
  (the code that was inline in `setup()`): home mode with a saved network,
  else setup mode, now in that language. Explicit rather than Auto so that a
  Spanish speaker who downloads an English deck to learn the English meanings
  keeps Spanish screens. Settings › Language still offers Auto / English /
  Español. The portal page follows the setting as before: `portalUiLang()`
  returns it, it wins over `?lang=` and Accept-Language, and the page's
  English / Español links (shown only while the device has no language of its
  own) no longer appear; the page's catalog and Get decks list that language's
  decks first.
- **Order and sleep.** With no deck there is no date question, so the picker
  is the first screen that needs reading. The "Preparing storage..." notice of
  an erased data partition (a few seconds, no input) still comes first, in
  English: the device only knows it has no deck once the filesystem is mounted.
  The SRS session starts before the picker, as it did before the setup screen.
  A power-button sleep, the idle sleep on battery or a critical-battery sleep
  while the picker is open leaves `ui` unset, so the wake shows the picker
  again (no RTC flag needed); on USB the idle timeout darkens the panel and
  the next press redraws it.
- **Flash:** StickS3 1,395,225 → 1,396,205 bytes (+1.0 KB), static RAM 54,156
  → 54,164 bytes (both built with `TGC_VERSION=dev`). **Not verified on
  hardware.**

## 2026-10-18 – No back hint in the headers; first-boot hints follow the highlight

- **Why.** Hardware test of the v0.1.0 candidate: in Spanish the right-aligned
  "lateral: atrás" overlapped header titles in the 135 px portrait (DESCARGAR,
  VELOCIDAD, ESTADISTICAS; About had already moved it to its footer). The side
  button is "back" on every settings screen, a global convention the README
  states, so the hint goes instead of being squeezed.
- **What.** `drawBackHint()` and the `backHint` strings are gone from every
  header (settings home, decks, pickers, statistics, About, Wi-Fi screens, Get
  decks, network test, date). About no longer keeps a footer copy: its footer
  is only the page number ("1/2  tap: more") when it needs two pages, and the
  freed line goes to the content. Screens where the side button does something
  else keep saying so in their own hints (the Wi-Fi screen's "side: start
  studying", and its "side: cancel" during a download from the page).
- **First-boot language picker: one language of hints.** The picker showed
  its button hints in both languages (two or four lines). It now shows only
  the hints of the **highlighted** row's language ("tap: other  hold: OK"
  under English, "toque: otro  larga: OK" under Español), redrawn as the
  highlight moves; the header stays "LANGUAGE / IDIOMA". The hint area is sized
  for the longer language (two lines in the StickS3 portrait, where the
  Spanish line is 1 px too wide), so the rows do not jump.

## 2026-10-18 – Time zone rule, manual zone, network-first date

- **Why.** Hardware test of the v0.1.0 candidate after a merged-image flash
  (which erases NVS: no home Wi-Fi, no `tz`): the boot asked for the date by
  hand. The maintainer expected the device to try the internet first, asked
  how the time zone is set, and read the stepper as "the date only goes up".
  The background NTP sync already existed but needed a Wi-Fi and an offset,
  was invisible next to the stepper, and the offset was a snapshot that a DST
  change shifted by an hour until the page was opened again. Agreed for
  v0.1.0: a DST-correct zone from the browser, a manual zone on the device,
  the network first and visibly, clearer stepper hints; the SRS day rules
  unchanged.
- **The zone is a POSIX TZ rule** (`<+01>-1<+02>,M3.5.0,M10.5.0/3`), the form
  tzdata itself puts at the end of every zone file and the smallest that holds
  "which offset when". Browsers do not expose rules, so the page derives one
  (`tzr()`, `kTzRuleJs` in `WifiPortal.cpp`, ~1.6 KB): probe
  `getTimezoneOffset()` daily over the current year, binary-search each change
  to the minute, take the lower offset as standard time, and write each change
  as `Mm.w.d/time` in the local time before it. One instant has several
  readings -- the nth weekday or "the last" one (week 5) when it falls in the
  month's last seven days; the day itself, the day before at 24:00+ or the day
  after at a negative time (tzdata writes Chile as `M9.1.6/24` and Greenland
  as `M3.5.0/-1`) -- and the one that also gives the next five years' changes
  wins. Zero changes, or anything but one each way, gives the fixed rule of
  the current offset. Names are numeric (`<+0530>`); abbreviations are not
  needed and `Intl` does not give them reliably. It posts as `tzr` next to
  `tz` and `zone`; an exception sends none and the offset alone works.
- **Checked against tzdata.** `firmware/scripts/check_tz_rules.py` (developer
  check, needs Node and a host compiler; not in CI) runs the page's own
  `tzr()` under Node for all 597 zones and evaluates the rules with the
  device's parser: identical to the browser's offsets in the year of
  derivation for all of them (tried with derivation dates in 2026, 2027, 2028
  and 2030), and over the next three years for all but Casablanca/El Aaiun,
  whose Ramadan changes no POSIX rule describes (tzdata's own footer is wrong
  there too); the next page visit refreshes it. It also lists where Node's
  tzdata (2026a) and the system's (2026e) disagree: Canada's 2026 changes and
  Morocco, data releases rather than bugs.
- **Parsed and evaluated in pure code, not newlib's `TZ`.** `srs/TimeZone`
  parses the subset real zones use (quoted or alphabetic names, offsets
  -12..+14 h, `Mm.w.d` / `Jn` / `n`, times up to ±167 h, both dates required:
  no implementation default) and gives the offset at an instant; `WallClock`
  gets `studyDayOf(utc, rule)`, `studyDayStartUtcMs()` (04:00 local; the first
  one when it happens twice, the jump when the clock skips it) and
  `studyDayLengthMs()`. `setenv("TZ")`/`localtime_r` would have worked on the
  device, but the SRS day must stay native-testable and needs the day length,
  which libc does not give.
- **The real fix is the day length.** A rule used only at sync time would
  still let the uptime/sleep carry roll over at 03:00 or 05:00 after a change
  until the next sync. The store now takes the zone (`setTimeZone()`, not in
  the file, set at boot before the slept time is added) and, when the zone has
  DST and the store has an anchor, counts its carry down with the real length
  of each study day (23/25 h on a change day). Without DST or without an
  anchor nothing changes (24 h). `test_tz` checks that any sequence of
  elapsed steps over two years leaves the same day and carry as a fresh sync
  at that instant, for seven zones on both hemispheres. `applyWallClock()`
  semantics, the never-rewinding index and the 04:00 rollover are unchanged;
  a sync just uses the offset in effect at its instant.
- **Storage and precedence (NVS `tangocho`).** `tzr` + `tzn` (the page's rule
  and IANA name), `tz` (the page's offset; all an old page left, read then as a
  fixed rule; still written for a downgrade), `tzm` (a zone chosen by hand,
  wins while set). A page visit that sends a usable rule (it parses and gives
  the posted `tz` now) replaces the phone's zone and removes `tzm`, as agreed.
  A page that sends only an offset keeps the zone in use when it gives that
  offset now (a manual choice survives an old page), else the offset becomes
  a fixed zone, as before the rule existed. NVS is written only on a change
  (the page posts on every load). Logs: `[wifi] date from browser: ... (tz
  +120 min, zone Europe/Madrid, rule <+01>-1<+02>,...)` and `clock: zone
  Europe/Madrid <rule> (from the phone | chosen by hand)` at boot and on change.
- **Manual zone: a Date submenu.** The settings home keeps 12 rows: "Date"
  becomes **"Date »"** (like "Wi-Fi »"), a two-row list: **Date: 2026-10-18**
  (the stepper, which now returns here) and **Zone: Madrid**. The zone list
  ("TIME ZONE"/"ZONA HORARIA", 1x rows as in Get decks, a scroll bar) has
  **From phone** (with the page's city, or "-") and 22 zones west to east with
  their offsets ("+1/+2"); the footer gives the selection's offsets in words
  ("UTC+1, summer UTC+2") or "open the web portal" when no page sent a zone;
  the zone in use is green and preselected. Labels are the IANA cities (ASCII,
  the same in both languages). The 22: the 18 asked for plus Caracas, Athens,
  Kolkata (a half-hour zone) and Auckland; each rule is tzdata 2026e's footer,
  checked in `test_tz` against tzdata's changes 2026-2030. Choosing one sets
  the zone for the day lengths at once and for the next real time; it moves
  neither the day nor the rollover by itself: between syncs the device knows
  no UTC time, only the carry, which may have been restarted by a manual date.
- **Network first, visibly.** When the boot shows the date question (power cut,
  or a wake that re-asks it) with a home Wi-Fi and a zone, the date screen is
  first **"Getting the date via <network>..."** with "tap: set it by hand": the
  15 s join, then NTP (≤ 3 s, blocking), then straight to the quiz. A failure
  shows the stepper with the reason ("No network: set it by hand"); any press
  skips to the stepper (radio off, no reason line). This reverses the earlier
  choice of a background join next to the stepper ("NTP over the home Wi-Fi"):
  the 15 s are now paid only when a network and a zone are known, the tap
  makes them optional, and the maintainer's expectation was exactly this
  order. Without a Wi-Fi or a zone: the stepper at once, as before. Kept: the
  join counts as activity for the dim/sleep timers, radio off and 80 MHz on
  every exit, a sleep while it runs re-asks (and retries) on the wake, NTP
  before 2026-01-01 refused. Presses are read before the poll, which may block
  for NTP, so a press during the screen always means "by hand".
- **Stepper hints.** Four hints, packed greedily into lines that fit (two
  spaces apart): "tap: +1 day", "hold: OK", "side hold: -1 day", "side:
  cancel" / "toque: +1 día", "larga: OK", "lateral larga: -1 día", "lateral:
  cancelar". The side tap cancels: from the settings it goes back, at boot it
  keeps the day and starts the quiz. StickS3 portrait: 3 lines in English, 4
  in Spanish (room below "+N days"); landscape: 2 and 3 (the status line
  still clears the "+N days" line by 2 px); T-Display: 3 in portrait, 2 in
  landscape. The header's "side: back" went the same day (entry above).
  (Since then the hint bar carries them, and the side tap and side hold
  swapped: 2026-10-20, "Date stepper: side tap -1 day, side hold cancel".)
- **Flash:** StickS3 1,395,805 → 1,407,853 bytes (+12.0 KB: the page's rule
  script 1.6 KB, the parser and day arithmetic, the zone list, two screens and
  their strings), static RAM 54,164 → 54,508 bytes. **Not verified on
  hardware.**
- **Open:** a browser that hides its real zone (privacy modes that report
  UTC) posts UTC as the phone's zone, which replaces a zone chosen by hand at
  every visit. A page option to keep the device's zone would fix it; left out
  until it is seen in practice.

## 2026-10-18 – UX refresh decisions

- The maintainer answered the ten questions of `docs/ux-refresh.md` §6; the
  full list is there. The ones that change the proposal:
- **Flat, not rounded.** Radius 0 everywhere and 2 px gaps between tiles:
  rounded corners cost pixels on a 135 px wide panel.
- **UI font = Noto Sans JP in the firmware (U3).** The maintainer prefers a
  sans and the packs already use Noto Sans JP; a firmware font works with no
  pack loaded and leaves the pack format alone.
- **Side tap in the quiz = previous option.** Two-way navigation halves the
  worst case to reach an option. Response time feeds the grade, so fewer taps
  also make "Hard after" less of a UI measurement.
- **Date › under Device, not Study.** It holds the time zone too, a device
  setting.
- **Catalog v2 without backward compatibility.** Only the maintainer runs
  the firmware, so v1 is dropped rather than published next to v2. Until
  there are other users, compatibility with released firmware or packs is
  not a constraint.

## 2026-10-18 – UX refresh phase 1: UI font, widgets, scrolling menus

- **What.** `feature/ui-foundation` delivers phase 1 of `docs/ux-refresh.md`
  (§4, with its status list) plus the UI font of phase 4: `ui/Theme.h`,
  `ui/Icons.h`, `ui/ListView.h`, `ui/UiFace.h` + the generated `ui/UiFont.h`,
  `render/Widgets`, `Renderer::drawLabel()`, and the menu screens redrawn with
  them. The quiz, the detail card and Get decks are unchanged, and so is the
  input model.
- **UI font: Noto Sans JP Regular**, the weight the packs use. Medium reads a
  little bolder at 18 px in a preview, but the earlier hardware observation
  (light ink on the dark panel looks heavier than in a preview) and the
  wish that UI labels match a pack's set-2 text both point to Regular, and it
  needs no new download (`fetch` gets only Regular). `--font` switches the
  generator for a later comparison on the device.
- **How it is stored.** A committed, generated header (`tools/ui-font/
  gen_ui_font.py`, run in the pack builder's uv environment like the mockup
  script) with `inline constexpr` tables: per face a sorted glyph table (10
  bytes a glyph: code point, 16-bit offset, size, offsets, advance; binary
  search) and one bitmap array in the pack 4bpp format, rendered by the
  builder's own `FontRenderer`, so placement and quantisation are a pack's.
  The firmware build needs no Python; `--check` tells whether the header is
  current. Output depends only on the font file and the locked Pillow /
  FreeType (named in the header). Label 18 px: ASCII, Latin-1, `· … › ‹ « »
  – —` and ✓ ▲ ▼ (Noto Sans JP has no ✗; widgets draw all four as icons);
  Numeral 32 px: digits, space, `%:/+-.`. 216 glyphs: 15,423 bytes of bitmaps
  + 2,160 bytes of tables.
- **Text metrics.** The UI faces get a compact line pitch (20 px Label, 36 px
  Numeral; the font's line box is 27 / 48 px) with the cap height (14 / 24 px)
  centred in it, which is what `drawLabel()` and `drawCentred()` use. The
  ellipsis stays "..." (three periods): Noto Sans JP's U+2026 is the CJK form,
  an em wide with the dots at mid-height. A character the UI face lacks (a
  kanji in a network name) comes from the loaded pack's text set, else a box.
- **Widgets on the Arduino side** (`render/Widgets`), not in `ui/`: they draw
  into a LovyanGFX target, and `ui/` must build natively. Their pure parts
  (list window, layout, icons, font lookup) are in `ui/` and tested there.
- **Lists.** Rows keep the layout's height (26 / 22 / 30 px; 36 / 32 / 40 for
  two lines) and scroll; the window moves as little as possible to keep the
  focus visible. The 2 px scroll bar sits in the right gutter (rows keep their
  width whether or not the list overflows), and the ▲/▼ markers sit in 4 px
  bands above and below the rows. Lists with a second text (the loaded deck's
  "12 due · 10 new", a zone's offsets) put it on a caption line under the
  label on panels narrower than 200 px and as the row's value otherwise, so
  the landscape lists show four rows instead of two.
- **Hint bar.** "• move ▬ open ◂ back". The side word needs 6 px clear of the
  front items, else only the icon shows: the Spanish "• mover ▬ abrir ◂ atrás"
  fits the 135 px portrait with 2 px between the sides (ux-refresh §2.4), which
  read as one word in a preview, so Spanish portrait shows the icon alone.
- **Strings.** Row labels lose "»" (a chevron marks rows that open a screen)
  and Spanish labels get their accents (Estadísticas, Orientación); headers
  stay Font0 and ASCII. "Date: %s", "Zone: %s" and "Home: %s" became labels
  with the date, the zone and the network as row values (the label is kept,
  the value cut). The deck caption is "%u due · %u new" / "%u hoy · %u
  nuevas" (19 characters fit the portrait caption line; "pend." did not).
  The zone list's footer went: each row now shows its offsets. Settings ›
  About lists "UI font: Noto Sans JP, SIL OFL 1.1" with the firmware.
- **Partial pushes, tried early.** A focus move on a list that does not scroll
  (settings home, decks, pickers, zones) pushes only the rows between the old
  and the new focus with `presentRegion()`, so the clipped push phase 2 relies
  on is exercised on hardware now. It is one-shot and any full `present()`
  cancels it, so rotations, notes and screen changes always push the whole
  frame. Under `TGC_QUIZ_LOG`, `drawScreen()` logs its time and the push's.
- **Flash** (both with `TGC_VERSION=dev`): StickS3 1,407,837 → 1,430,457 bytes
  (+22.6 KB: the font 17.6 KB, the rest widgets and strings), static RAM
  54,508 → 54,692; T-Display-S3 1,248,517 → 1,271,097 bytes, static RAM
  52,496 → 52,696. **Not verified on hardware.**

## 2026-10-18 – Catalog v2: deck titles

- **Why.** Get decks and the portal page listed catalog decks by file name
  (`n3-es`): the catalog had no human-readable name (`docs/ux-refresh.md` §6,
  item 8). Supersedes the column list of "Device catalog format: line-oriented
  text" (2026-10-17) and the default URL of "Decks release".
- **Format v2** (`tools/pack-builder/README.md`, "Catalog format"): a `title`
  column, the pack header's `deck_name`, **second**, after `name`, so a person
  reading the file sees file and deck side by side and `url`, the longest
  field, stays last. UTF-8, at most **64 bytes** (a 135 px row shows about 20
  built-in characters and cuts with ".."; 64 bounds the 32-entry list in RAM),
  spaces allowed, no TAB or other control character. The device also requires
  well-formed UTF-8 and skips a record that is not. Empty is allowed and shows
  `name`.
- **The builder refuses rather than truncates**: `catalog` exits 1 on a deck
  name over 64 bytes or with a control character (the device would skip that
  record), like its other "a broken build does not enter a release" checks;
  `build` warns about such a name.
- **File names follow the catalog format**: `catalog-v2.txt`, and
  `catalog-v2.json` for people (renamed too, so the pair stays together). The
  `decks-v2` tag stays the pack format; either version can change alone.
  Default URL: `releases/download/decks-v2/catalog-v2.txt`.
- **No backward compatibility**: the builder writes only v2 and the firmware
  reads only v2. A v1 file gets the unsupported-version path, but the message
  now tells an older format ("Old catalog format: set a catalog-v2.txt URL",
  since a v1 file can only come from a saved URL override) from a newer one
  ("update the firmware").
- **`decks.yml`** takes the file names from the builder and, on a rebuild,
  deletes every catalog asset it did not write (`catalog*.txt`/`.json`, i.e.
  the v1 `catalog.txt` and `catalog.json`): an old catalog in the same release
  would list stale sizes and digests for the rebuilt packs. The notes' deck
  column is the title. `release.yml` finds the decks release in the new URL.
- **Shown where a deck is chosen**: Get decks rows (same layout, the title in
  place of the file name; the ".." cut keeps whole UTF-8 characters) and the
  portal list (bold title, then `<name>.tgc · lang · cards · size`). The
  "Saved <name>" note and the page's download progress keep the file name,
  which is what the installed-deck list shows for now.

## 2026-10-18 – UX refresh phase 2: quiz, feedback, detail card, input

- **What.** `feature/ux-quiz` delivers phase 2 of `docs/ux-refresh.md` (§4,
  with its status list): the quiz header, tiles, reveal and result pill, the
  hint bar policy, the two-way option navigation, hold progress (quiz and
  every list screen), auto-advance and the restyled detail card. Pure logic in
  `ui/QuizUi.h` (`test_quizui`); `Queue::answeredCount()` for the session bar.
- **Strings (en / es).** Pills are Font0 captions, uppercase ASCII like the
  header titles (Font0 has no `Í`): `GOOD`/`BIEN`, `HARD`/`DIFICIL`,
  `AGAIN`/`OTRA VEZ`, the unit `d` in both, and the mode pills `MEANING`/
  `SIGNIFICADO`, `ON`, `KUN`, `KANJI`. The result pill takes the longest of
  "WORD · Nd", "WORD·Nd" and "WORD" that fits next to the cards left: English
  always gets the full form (worst case `HARD · 365d`, 84 of 85 px with three
  digits of cards left); Spanish `DIFICIL` drops the spaces in portrait
  (`DIFICIL·12d`) and, with a 3-digit interval and 3 digits of cards left,
  the interval. Hint bar: `• move ▬ answer` / `• mover ▬ responder` on a
  question (the menus' tap word, which covers both directions now; Spanish
  leaves 8 px to the settings icon, `siguiente` would not fit), `• next` /
  `• siguiente` after a correct answer and on the detail card, `• details` /
  `• detalles` after a wrong one; the side button shows only the settings
  icon. Caption over a meaning → kanji prompt: "which kanji means" / "qué
  kanji significa" (a fragment completed by the prompt, so no ¿?), in
  `text-dim`, not the mockup's `text-faint`: it says what is asked. Detail:
  `stroke 4/6` / `trazo 4/6`, the bare `4/13` when the worded counter of the
  card's last stroke does not fit (decided per card, so the word does not
  vanish at stroke 10; a 135 px header fits it up to 9 strokes); the accuracy
  reuses `correct 3/5` / `aciertos 3/5`, bare `3/5` when the pick needs the
  room. New `UiStrings` entries are appended at the end of the struct.
- **Colours.** `HARD` is `warn` on `surface-hi` (the token's documented role),
  `GOOD` `ok-hi` on `ok-bg`, `AGAIN` `err-hi` on `err-bg`. The detail card's
  `ON`/`KUN` tags use `mode-reading`, as the quiz's reading pill does.
- **Hint bar idle rule.** After 50 lifetime answers the bar appears once an
  unanswered question has had 8 s without input, and then stays for the rest
  of that question -- its answer and detail card included -- so the tiles do
  not jump while the user reads it, moves and answers (and a stuck user also
  sees "• details"). The next question starts without it. Revealed answers
  and detail cards never start the idle clock.
- **Session progress.** The question on screen counts as left until it is
  answered, so the counter drops on a correct answer and stays on a wrong one
  (the card is queued again). The answer count lives in `Queue` and resets
  with every rebuild (new day, another deck, "+10 new"): each is a new bar.
- **Tiles.** A row tile keeps 20 px for the check/cross only once it has one
  (6 px otherwise), so options are 14 px less cut while choosing. Grids keep
  2 px to the panel edges instead of the 4 px gutter: a portrait cell is then
  64 px, room for three option kana (`キュウ`), which the 4 px gutter missed by
  2 px; their mark goes in the top-right corner, where it clears a centred
  label. Kanji options use a grid cell and set 1 like before.
- **Hold progress.** The fill starts at 0 at 120 ms and is full at the hold
  time (`holdMsFor()`), so Short/Normal/Long all show the whole sweep; ~40 ms
  a frame. The quiz redraws its tile directly. A list screen is redrawn by its
  own draw function with the canvas clipped to the focused row and only that
  row pushed: every `drawList()` screen, including ones not written yet, gets
  the fill with no code of its own. For that, widgets now nest their clip
  rects (they used to clear them) and skip rows outside the clip; `drawList()`
  notes the focused row and `present()` hands it to the hold code, so it
  always describes the frame on the panel. The first frame is pushed whole so
  the hint bar's ▬ lights; a fill that ends gets a frame without it (the
  handler's, plus the hint bar after a partial push, or a redraw).
- **Auto-advance.** The countdown is a 2 px bar along the bottom edge (it
  fits under the tiles and in the hint bar's empty bottom rows, so it shows
  whether or not the bar is up), pushed alone. The wait never ends while a
  button is down: that press advances by itself, so a press at the end of the
  wait cannot skip two cards.
- **Detail card.** What was picked is the option's text; for meaning → kanji
  it is the picked kanji's first meaning (the option string the quiz already
  keeps), since a 40 px kanji does not fit the line. The ghost is drawn from
  the remaining KanjiVG strokes, not from the pack's glyph, so the written
  strokes cover it exactly (Noto Sans JP and KanjiVG shapes differ); every
  frame reads all the card's masks, which is the old worst case. The
  animation pauses while the panel is dim or dark (§2.6).
- **Flash** (with `TGC_VERSION=dev`): StickS3 1,431,789 → 1,437,625 bytes
  (+5.9 KB), static RAM 54,700 → 54,844; T-Display-S3 1,272,453 → 1,278,425
  bytes, static RAM 52,704 → 52,848. **Not verified on hardware.**

## 2026-10-18 – UX refresh phase 3: settings tree and secondary screens

- **What.** `feature/ux-settings` delivers phase 3 of `docs/ux-refresh.md`
  (§3 as amended by §6.6, status in §4): the settings tree, the deck list from
  pack headers, and the date, stats, done, Get decks, Wi-Fi portal, network
  test, About, error and notice screens in the flat style. The quiz and the
  detail card (phase 2) are not touched; Auto-advance and Hold time only get
  their pickers here.
- **The tree in code.** `ui/SettingsTree.h` lists each page's items, the
  chevrons and the home's icons; `main.cpp` has one `MenuItem` (label, value,
  action) per item, found by id, so a new setting is an item, a place on a
  page and a table entry. One `ListView` per page; a page variable is the
  one-level stack. Every screen opened from a page returns to it because the
  page stays put; opening the settings resets to the home; the side button
  goes page → home → out.
- **Labels by pixel budget** (UI font 18 px, captions 6 px a character, both
  orientations checked on a host render of the screens):
  - A home row leaves 93 px for label, 5 px gap and value in the 135 px
    portrait (icon and chevron take the rest). The value shows only when both
    fit whole (`Row::valueIfFits`; the Wi-Fi value is cut instead). Spanish
    "Estudio" + "10/día" (105 px) goes without in portrait; "Estadísticas"
    (99 px) did not fit at all, so the group is **"Progreso"** (screen title
    too). Landscape rows have 110 px and show every value but Progreso's.
  - Study / Device rows put the value on a caption line in portrait (label
    ≤ 107 px with the chevron) and right of the label in landscape. English
    "Auto-advance" is 116 px: the row and its picker are **"Auto next"**;
    Spanish **"Pasar solo"** (No / Rápido / Normal). Hold time is
    **"Pulsación"** (Corta / Normal / Larga; "Pulsación larga" is 127 px).
    "Nuevas/día" stays ("Nuevas por día" is 124 px). "Speed" is now "Hard
    after" / "Difícil tras".
  - Stats tiles keep nine caption characters (62 px, 4 px padding): Spanish
    "learned" is "dominadas". Spanish QR captions became "Escanea y únete" /
    "Escanea y abre la web" (the old 28-character one was cut).
- **Values.** Wi-Fi shows the radio state; the home only ever sees "off"
  (the radio runs on the Wi-Fi screens only), kept as in the mockup. Stats is
  the accuracy over every grade, none before the first answer. Date is "18
  Oct" (the header too). Hard after reads "1.5 s" / "3 s" / "off" with the
  language's decimal point. Picker rows show the duration of a timing choice,
  or "default" on the default of New per day, Hard after and Brightness.
  Picker descriptions wrap in captions and show in landscape only where every
  row still fits (the four-row pickers would scroll).
- **Counts.** `ui/DeckSummary.h` replaces `packDueNew()`. Seen is now the
  loaded deck's (total − new); the old stats screen divided the global record
  count by the deck size, which passes 100 % with two decks. Learned stays
  global. The streak reads 0 once a study day was skipped (`liveStreak()`):
  the stored value only resets on the next answer.
- **Deck list.** Names, language and card count from each pack header
  (`peekPackInfo()`, two small reads a file, redone each time the list opens:
  an update keeps the file name); the file name when a header does not read. Get decks' "Saved ..." note and
  the portal screen's download line use the catalog title, which is what the
  list shows now.
- **Errors.** One line of what happened and one action, no developer
  commands. At boot every deck is tried before "Cannot open the deck"
  ("Update the firmware from the release page": a newer pack format is the
  likeliest cause). "No decks yet" (the access point did not start) says to
  turn the device off and on.
- **Not done:** the Wi-Fi screen's "time synced" line of the mockup.
- **Flash** (`git describe` versions): StickS3 1,431,805 → 1,442,773 bytes
  (+10.7 KB), static RAM 54,700 → 54,828; T-Display-S3 1,272,469 → 1,283,561,
  RAM 52,704 → 52,832. **Not verified on hardware.**

## 2026-10-18 – New-card cap per deck; "+10 new" always adds ten

- **Found on the StickS3:** after finishing JLPT N5 (cap and one "+10 new"
  spent), switching to N4 showed the done screen, and the first press on
  "+10 new" did nothing, the second worked (it looked like "hold fails, tap
  works"). Both came from the cap being global: the header's
  `new_introduced_count` counted every deck's new cards, while the "+10"
  extra resets on a deck change.
- **Per deck now.** The record's former reserved byte is `flags`; bit0 marks
  a card whose first review was on `last_day` (set by its first grade,
  cleared by a grade on a later day). `Queue::rebuild()` counts the loaded
  deck's cards introduced today against `new_per_day`. No file format bump:
  old files have 0 there, which only under-counts the day of the update.
- **"+10 new" adds ten beyond today's introductions** of the loaded deck
  (`studyMoreExtra()` in `ui/DeckSummary.h`), whatever extra was in force, so
  the first press always brings cards when the deck has any left.

## 2026-10-19 – v0.2.0: catalog v2 makes it a required update

- **What.** The second firmware release: the UX refresh (phases 1-3), catalog
  v2 with deck titles and the per-deck new-card cap, all checked on the
  StickS3 on 2026-10-18 from `main`.
- **Why now.** The second `decks.yml` run (2026-10-18) published
  `catalog-v2.txt` and deleted `catalog.txt`, the only catalog v0.1.0 reads,
  so v0.1.0's Get decks fails against the default URL. No compatibility copy
  of the v1 catalog is kept (the maintainer is the only user); v0.2.0 is the
  fix, and its notes say so.
- **Updating from v0.1.0** needs nothing: `srs.bin` keeps its layout (the
  record byte now used as `flags` was always written 0), the new NVS keys
  (`adv`, `hold`) start at their defaults, and a catalog URL saved on the
  portal page is an override that a firmware update does not touch (clear it
  if it still points at a `catalog.txt`).
- **Pack builder** version 0.2.0 too (it writes catalog v2 only); the
  versions are kept in step by hand, there is no shared version file.

## 2026-10-19 – Home Wi-Fi: pinned to the strongest access point, 40 s join

- **Found on the StickS3** (a home network with several access points under
  one name): joins landed on a far access point (-81 dBm, a few metres from
  one at -30 dBm), where the catalog's TLS read timed out (`http -11`) and NTP
  did not answer; one join took 13.7 s, close to the 15 s timeout.
- **Two causes.** Arduino-ESP32 2.0.x defaults to `WIFI_FAST_SCAN`, which
  joins the first access point it hears with the name, so the signal sort
  never applies. And the near access point refuses a client's first tries
  for ~10-20 s (two or three `AUTH_EXPIRE` drops ~5.5 s apart, then accepted),
  after which the driver may settle on another one. Likely band steering (the
  ESP32 is 2.4 GHz only); that access point also advertises WPA2/WPA3
  transition mode, which is not ruled out as the trigger.
- **Not enough on their own** (tried on the StickS3 first):
  `WIFI_ALL_CHANNEL_SCAN` + `WIFI_CONNECT_AP_BY_SIGNAL` with a 25 s timeout,
  and then also `failure_retry_cnt = 2`, still ended on the far access point
  now and then: the driver's own retries post no events, and once they are
  spent it takes whichever access point it hears.
- **Fix.** `HomeWifi::begin()` runs its own scan for the network (async,
  120 ms a channel, at most 5 s), logs each access point seen (`[net] seen
  <bssid> ch N, R dBm, <auth>`), and joins with the strongest one's BSSID and
  channel pinned. The core's reconnect after `AUTH_EXPIRE` reuses that
  config, so the refusals are retried on that access point only. After
  `kPinnedJoinMs` (25 s) without a link it joins any access point (sorted by
  signal), up to `kConnectTimeoutMs` 15 s -> 40 s in all. Each drop is
  logged with the access point, the reason and the RSSI (`[net] dropped by
  ...`), and the join line names the BSSID and channel.
- **Verified:** five Get decks in a row, some minutes apart, all on the near
  access point (-25 to -45 dBm): four were refused twice and joined at ~17 s,
  one joined at 6 s, and every catalog read was fine. The any-access-point
  step after 25 s has not run on hardware yet (no join needed it).
- **Power:** the join can now outlast the 30 s dim, so `powerTick()` counts a
  join in progress as activity for its whole length; the idle time runs from
  its end. The boot-time date attempt can take up to ~43 s (40 s join + 3 s
  NTP) and is still skippable with a tap.

## 2026-10-20 – Date stepper: side tap -1 day, side hold cancel, below today

- **Found on the StickS3:** with the network time failing at boot, there was
  no way to go back a day. A side hold did nothing at "today" (it only undid
  the screen's own forward steps), only the explanation line mentioned it,
  and the side tap, the obvious "back" press and the quiz's "previous
  option", cancelled the screen.
- **Mapping:** front tap +1 day, front hold OK, **side tap -1 day**, **side
  hold cancel** (back to the Date submenu, or at boot straight into the quiz
  with the day unchanged). The side tap is "previous" as in the quiz; cancel
  is the rarer action and gets the hold. This replaces the 2026-10-18 "side
  hold -1 day, side tap cancels".
- **Both side actions in the hint bar.** `widgets::Hints` gains a side-hold
  word (`sideHold`), drawn with the ▬ mark at the right end after the side
  icon and its word: `◂ -1 day ▬ cancel`. Both groups on one row need
  189 px in English and 201 px in Spanish, so landscape keeps one row; the
  135 px portrait (and the T-Display's 170 px one) puts the side group on a
  second row above the front one, and the screen reserves 24 px for the
  bar. Dropping
  the side tap's word to stay on one row was rejected: that word is the
  point of the fix. Screens without a side hold word draw exactly as before.
  At the floor the side tap item is dimmed rather than hidden, so the bar
  keeps its shape. The line under the pill now only says "Hold when it shows
  today." (it no longer explains buttons the bar already shows).
- **Below the current day** (`SrsStore::setDateManual(n)`, `n < 0`): the
  device can be ahead of the real date (an overshoot confirmed earlier, a
  wrongly counted gap). The index never rewinds, so it is the manual twin of
  a `Reanchored` sync: the index is kept, `epoch_anchor` moves back by `-n`,
  and the carry restarts (late, never early), as for a forward step.
- **Only with an anchor.** A never-synced store shows the fixed 2026-10-17
  base plus the index: a day count, not a date. Writing an anchor from the
  stepper would trust that count as a real date; a user who steps back only to
  undo an overshoot, on a device whose fixed-base date was months behind,
  would get an index advanced by the whole difference at the first sync.
  Without an anchor the first sync already re-bases the display without
  touching the index, which is what the step back would have done. So a
  never-synced device keeps "today" as its floor (stepping back undoes the
  screen's own forward steps), and `/api/stats`'s `dateSynced` keeps meaning
  "a real clock set the date at least once". With an anchor the floor is
  2026-01-01, the earliest date a sync accepts, so the anchor never reaches
  `0` ("none").
- **Flash:** StickS3 1,450,977 → 1,451,497 bytes (+520), static RAM
  unchanged (55,004 bytes). Verified on the StickS3 the same day (serial
  remote, then by hand).

## 2026-10-20 – Serial remote for UI checks and screenshots

- **What:** env `sticks3-shots` (`sticks3` + `-DTGC_REMOTE=1`) reads one byte
  a command from USB serial: tap / hold either button, dump the screen, wake
  the panel, and three test hooks. `tools/screenshots/remote.py` (a `uv run`
  script) drives it. Only that env compiles any of it: the `sticks3`,
  `sticks3-dev` and `tdisplay-s3` images built from this branch are byte for
  byte main's, apart from the embedded ELF hash.
- **Presses are virtual buttons** OR-ed into the real ones before `Key`, so
  a remote press is a real press for everything downstream: activity for the
  dim and sleep timers, a dim panel brightens and acts, a dark one only wakes
  (verified on the StickS3), the hold-progress fill, the orientation lock.
  A hold stays down until `Key` fires it, so a slow loop turn cannot make it a
  tap, and while a virtual button is down the next bytes wait in the serial
  buffer: a burst runs in order, one press at a time. `w` lights the panel
  without a press, which the tool sends first so a dark panel does not swallow
  its first press.
- **The screen is the back buffer** (`gCanvas`, what the last push showed),
  not a panel readback: one text line a row, RGB565 in hex, with the row index,
  between `#shot W H <on|dim|dark>` and `#end`. Text survives the log lines
  other tasks print between rows, and the host can tell a cut row from a good
  one. ~130 KB, well under a second.
- **The USB link drops bytes now and then** (the core's USB Serial/JTAG
  driver discards what it cannot hand over within 100 ms): once in ~60 shots a
  dump came in with a row cut and its end lost, and once a log line went
  missing. The tool asks for a dump again (three tries); an `until:` on one
  log line can, rarely, time out, so a shot is the surer check.
- **DTR up, RTS down** on open: asking pyserial for both down resets the
  StickS3 on every open (the USB Serial/JTAG resets while RTS is up and DTR
  down, and pyserial sets DTR first).
- **Test hooks in place, not fakes.** `d` runs the boot-time date question
  where it is (`dateSyncBegin()` + `openDate(Screen::Quiz)`, the same calls as
  `setup()`), so nothing is rebooted or written until the stepper is answered.
  `f` / `x` pin the next home Wi-Fi join to `02:00:00:00:7E:57`, a locally
  administered BSSID no access point has, for the pinned step or the whole
  join: the driver really fails (reason 201, no AP found) and the real timeouts
  run. With `f` the any-access-point step of the 2026-10-19 entry ran on
  hardware for the first time: after 25 s on the missing access point it
  joined the strongest one (-25 dBm) at 31 s in all, and NTP answered.

## 2026-10-20 – Reading questions when a card lacks a kind

- **Context:** `--common-readings` decks drop a kind when none of its readings
  is worth asking (about 465 Jōyō kanji end up with no kun'yomi, some dozens
  with no on'yomi), so empty `onyomi` / `kunyomi` become common.
- **The relaxed pass checks both kinds.** When a deck cannot fill four options
  with the asked kind, `buildQuestion` offers a card's other kind (an on'yomi
  in a kun'yomi question). That option was compared with the target's readings
  of the asked kind only, so it could be one of the target's own on'yomi: two
  correct answers. Every reading distractor is now compared with both lists.
- **The on/kun turn follows the kind asked, not the one wanted**
  (`quiz/Quiz.h` `ReadingTurn`). The app flipped the wanted kind after every
  reading question, so a card without kun'yomi on kun'yomi's turn (asked
  on'yomi instead) used the turn up, and the next card was asked on'yomi
  again. Now the next kind is the opposite of the one asked: a fallback keeps
  the turn, and one kind comes twice in a row only when the second card lacks
  the other. In the native test deck (kun'yomi on 9 of 15 cards) kun'yomi go
  from 138 to 150 of 375 reading questions.
- The detail card's reading rows moved to `ui/QuizUi.h` (`detailReadings`):
  one row per kind present, as before, now unit tested.

## 2026-10-20 – Common readings: sources and an opt-in builder flag

Branch `feature/common-readings`; details and numbers in docs/common-readings.md.

- **Order, not format.** The device asks the first reading of a kind and treats
  every listed reading as valid, so reordering readings inside a kind changes
  the asked reading with no pack-format or firmware change, and the "no option
  is another valid reading" invariant is unaffected. No reading is dropped.
- **Sources: JMdict + JmdictFurigana + wordfreq + Tatoeba, then the Jōyō
  table.** No open source has per-reading frequencies; BCCWJ does but forbids
  redistribution (research/education only), and WaniKani/jpdb are not
  licensed. The score is assembled from CC BY-SA 4.0 / CC BY sources (word
  frequency, homograph readings, per-kanji furigana), so packs stay CC BY-SA.
  KANJIDIC2's `r_status`/`on_type` attributes are declared but unused (0 in the
  file).
- **Approved readings first.** Pure frequency asks special readings that one
  frequent word inflates (弟 ダイ from 兄弟, 納 ナッ from 納得). The official
  Jōyō table (public domain in Japan, Copyright Act art. 13) marks those as
  indented; its approved readings form the first tier. The PDF is read with
  pypdf (a new builder dependency), not with a committed transcription: the
  only machine-readable one with marks (joyodb) has no licence.
- **Opt-in.** `fetch --readings` + `build --common-readings`; the default build,
  `decks.yml` and the published decks are unchanged until the maintainer
  decides. A pack-format extension (`flags` bits 1-2: "do not ask on/kun") for
  the 465 Jōyō kanji with no approved kun'yomi was proposed; the maintainer
  chose empty kinds instead (next entry).

## 2026-10-20 – Common readings: the maintainer's decisions

The open questions of docs/common-readings.md, answered the same day and
implemented on `feature/common-readings`.

- **Approved readings first:** yes, the Jōyō table stays the first tier.
- **Empty kinds, not flags.** No pack-format extension. With
  `--common-readings` a kind with nothing worth asking is left empty and the
  device asks the other kind through `buildQuestion`'s existing fallback: for a
  Jōyō kanji, a kind with no approved reading (気 いき, 百 もも, 肉 しし); for
  another kanji, a kind no word uses. Never both kinds (the one with the higher
  total score stays: 茨, 岡, 埼, 唄, 彪, 晟, 燿), never a card's only kind. A kind
  that stays keeps every reading, last the unused ones. The builder keeps the
  emptied readings out of the precomputed reading distractors too
  (`Card.valid_*`), since the device can only exclude what the pack lists.
  docs/pack-format.md now says it: most useful reading first, the first is
  asked, every listed one is valid, a kind may be empty (an offset to `""`,
  never 0), no empty items.
- **Learner signal: JLPT vocabulary.** Jonathan Waller's tanos.co.uk lists (CC
  BY, the licence already relied on for the kanji levels), from the Internet
  Archive's 2011 copies of the original Anki decks, pinned by timestamp and
  SHA256. Key: tier, then the easiest JLPT level of a word using the reading,
  then frequency weighted by the words' levels (×16 N5 … ×1.5 N1). Neither
  pure form passed the ten test cases (lexicographic missed 出 で.る, the blend
  missed 明 あか.るい); the combination passes all of them.
- **Adopted for the published decks**, prepared only: `decks.yml` fetches
  `--readings`, builds with `--common-readings`, checks the reading
  distractors and credits the sources; `Credits.h` adds JMdict next to
  KANJIDIC2 and the other sources for the portal footer. Not run, not pushed:
  the maintainer reviews the N5 list first.
- **pypdf** stays; **jiten.moe** is not used; asking a few common
  non-approved readings (等 など) is a roadmap follow-up.

## 2026-10-20 – Spanish meanings in the English order

The maintainer decided to order KANJIDIC2's Spanish meanings by the English
order (docs/roadmap.md, phase 3). Branch `feature/es-meanings`; details and
numbers in docs/meaning-order.md.

- **Order, not format.** The device shows a card's first meaning (option,
  meaning -> kanji prompt, detail card), so reordering changes what it shows
  with no pack-format or firmware change. The builder's caps (as many meanings
  as English, at most three) apply after the reorder, so 607 of 2,310 Spanish
  cards store other glosses: the ones that translate the English list (持
  "sostener; mantener" instead of "duración; propiedad"). No gloss is added,
  removed or rewritten.
- **Source: FreeDict's eng-spa (WikDict, from Wiktionary via DBnary), CC BY-SA
  3.0**, a dated release (`2025.11.23`) pinned by SHA256; CC BY-SA 3.0 allows
  a later version for adaptations, so packs stay CC BY-SA 4.0. Not used: the
  full JMdict's Spanish glosses (the EDRDG licence covers only JMdict's
  Japanese and English parts; other languages are "covered by separate
  copyright held by the compilers"), Apertium (GPL), kaikki.org and WikDict's
  own files (unversioned), machine translation (not reproducible).
- **Matching**: normalisation, then a dictionary translation, then a related
  form (shared stem, cognate, head words, an English near-synonym) counted one
  English position later; ties and unmatched glosses keep KANJIDIC2's order,
  unmatched last. Sense-order and "covers more English glosses" tie-breaks were
  tried and not adopted: each fixed some cards (明 claro) and broke others (青
  verde, 時 hora); sense order came out about even, coverage worse. 602 first meanings change; the 8 in N5 now translate the first
  English gloss (食 comer, 書 escribir, 見 ver); the doubtful ones (明
  inteligente, 御 manipular, 構 poner, …) are listed for review.
- **The invariant, stricter**: with the flag every KANJIDIC2 meaning of a card
  (not only the stored ones) keeps meaning distractors away, in every language
  (`Card.valid_meanings`). Default packs break the invariant through the
  meanings the caps leave out (N3 en: 取 "take" offered for 受), so
  `scripts/check_meaning_distractors.py` fails on them and passes on packs
  built with the flag.
- **Spanish only.** No pinned English-French/Portuguese release under a
  compatible licence; `fr`/`pt` keep KANJIDIC2's order (a warning says so).
- **Opt-in and prepared**: `fetch --meanings` + `build --meaning-order`;
  `decks.yml` fetches it, builds with it, checks the meaning distractors and
  credits the source; `Credits.h` gains `kMeanings`, shown on About
  ("Meanings:") and in the portal footer. Not run, not pushed: the maintainer
  reviews the N5 list and the doubtful cases first.

## 2026-10-20 – Meanings: English by a learner signal, then Spanish, then overrides

The maintainer reviewed the first version (previous entry): following
KANJIDIC2's English order reproduces its quirks (原 prado, 機 telar, 私
privado, 明 inteligente, 験 efecto, 背 estatura, 支 rama, 頂 colocar sobre, 更
caer la noche…). Decided and implemented the same day on `feature/es-meanings`
(docs/meaning-order.md):

- **English first, by a learner signal**: each KANJIDIC2 English meaning is
  scored by the JLPT vocabulary words that contain the kanji (Jonathan Waller's
  lists, as for the readings), through their JMdict glosses: level weight 16 /
  8 / 4 / 2 / 1.5 (N5..N1) divided by the word's number of kanji, sense and
  gloss position, exact or partial match; a score under 2 counts as none. The
  Spanish list then follows the new English order as before. wordfreq was tried
  and adds nothing.
- **English decks too**: the same problem (機 "loom" shown today), so the flag
  reorders English for `--lang en` as well; it keeps its name,
  `--meaning-order`, since it now orders meanings in general. 524 English and
  707 Spanish first meanings change against KANJIDIC2 (298 Spanish ones
  against the first version).
- **Overrides**: a project-authored table,
  `tools/pack-builder/data/meaning_overrides.tsv` (39 lines, N5-N3 only), puts
  one of KANJIDIC2's own meanings first where the signal or the matching still
  goes wrong (機 machine, 申 decir, 中 dentro, 早 early: JMdict merges 早い and
  速い). The builder and a test check that every override names a KANJIDIC2
  meaning of that kanji and language; it is distributed with the packs under
  CC BY-SA (docs/data-sources.md). An English override comes before the
  Spanish step, so Spanish follows it. The maintainer's review of the doubtful
  N5-N3 cases added 12 of the lines (学 estudiar, 円 yen, 着 wear / vestir,
  去 past / pasado, 料 fee / precio, 好 gustar, 曲 melody / melodía): the
  first meaning is the sense learners meet at the kanji's level.
- No firmware change: the new sources (JMdict, the JLPT lists) were already
  credited, and `kMeanings` (FreeDict) is unchanged.

## 2026-10-20 – Deleting a deck deletes its progress; Delete progress in the settings

Branch `feature/delete-deck-progress`; the rules are docs/srs.md §2.1.

- **Why.** Progress is per kanji and global (`/state/srs.bin`), so a deck
  deleted on the portal and downloaded again came back with all its progress.
  The maintainer expects a delete to delete the progress, so that a new
  download starts from scratch.
- **A delete forgets the kanji no other deck has.** The portal's delete forgets
  the records of the deck's kanji that no deck still in `/packs` has, read from
  the other packs' card tables (`readPackCodepoints()`, no full open). N5's
  kanji are all in the Jōyō deck: their progress is shared and stays while that
  deck is installed. Updating a deck in place (Get decks, a page download or
  upload over the same file name) keeps everything: only an explicit delete
  forgets. The page's confirmation and the notice after it say so ("Deleted
  n5-en.tgc and the progress of 79 kanji").
- **Save first, then remove.** The records are forgotten and `srs.bin` saved
  (temp + rename) before the pack file is removed. A power cut in between
  leaves the deck without that progress, and deleting it again finishes the
  job; the other order could leave records of a deck that is gone, which the
  next download would pick up -- the very bug. A failed save (a full
  filesystem, which is when decks get deleted) is retried after the removal.
  The app does the whole delete (`WifiPortal::Hooks::onDeleteDeck`, like
  `onTime` for the clock); the handler only checks the name.
- **Lifetime statistics stay; the accuracy becomes a lifetime counter.**
  Answers, time on questions and both streaks are header counters and stay.
  The accuracy was summed from the records' `reps` and `lapses`, so forgetting
  records would have changed it: it is now `(answered_total - again_total) /
  answered_total`, with a new lifetime `again_total` (u32 in the header's last
  free bytes, 44..47; v1-compatible, an older file starts it from the records'
  lapses). Kanji seen and learned, and the `reps`/`lapses` sums of
  `/api/stats` (which gains `again`), are per record and drop with them.
- **Settings › Study › Delete progress.** Two rows: **This deck** forgets all
  the loaded deck's kanji, shared ones too (an explicit reset of that deck, so
  it may affect another deck; the confirmation says "Joyo kanji shares 12 of
  them: they reset there too", or "Other decks share ..." when several do), and
  **Everything** forgets every record and the lifetime statistics (answers,
  Again answers, time, streaks, the "has studied" flag); the clock, the
  wall-clock anchor, the knobs, decks and settings stay. A hold on a row opens
  a confirmation with the numbers, where only a hold on its one row (the
  hold-progress fill) deletes and the side button cancels; then the Study page
  with a note, the queue rebuilt and a fresh question (or the done screen) for
  when the settings close. The quiz hints come back after Everything (they
  follow the lifetime answers).
- **Label.** "Delete progress" (130 px) and "Borrar progreso" (133 px) do not
  fit a portrait page row's 107 px (the reason "Auto next" is not
  "Auto-advance"): the row says **Delete** / **Borrar** over the value line
  **progress** / **progreso**, and the screen's header spells it out. A
  native test (`test_ui`) checks the new labels and captions against the
  budget.
- **Not on the portal page.** The two resets are left off the page's Advanced
  section: the page has no password, so anyone on the home network (or in range
  in setup mode) could wipe the statistics with one request, and a JS
  `confirm()` is no hold. Deleting a deck there already deletes its progress.
- **Cost.** sticks3 flash 1,452,049 -> 1,461,329 B (+9.3 KB, 69.7 % of the
  2 MB app slot).

## 2026-10-21 – Rename: たまごっちょ (Tamagotcho)

Branch `feature/rename-tamagotcho`. The dated entries above keep the old name
as they were written (2026-10-16: "Name: Tangochō").

- **Why.** The maintainer's "marketing" rename: **たまごっちょ**, romanised
  **Tamagotcho** (Hepburn: っちょ → tcho), a 電子単語帳 (*denshi tangochō*,
  electronic flashcard book). The name crosses Tamagotchi with *tangochō* and
  fits the small device. The README says once that it was formerly Tangochō.
  Scope agreed: what users see plus the repository's tooling; internal
  identifiers and on-disk/wire formats stay.
- **The device shows the kana.** The error and done headers (`UiStrings`
  `appName`, which was "TANGOCHO") and the About title (which drew "Tangochō"
  with a hand-made macron) show たまごっちょ, from `credits::kAppName` in
  `Credits.h`. The UI font gains exactly the six kana (た ま ご っ ち ょ): in the
  18 px Label face for About, and in a new **12 px Kana face** with only those
  six for the header, which is drawn in Font0 captions (no kana) and is 16 px
  tall (18 px kana have ~16 px of ink). `widgets::drawHeader` draws a title in
  the Kana face when that face has every character of it, so every other title
  stays a caption. The name is 72 px in the header and 108 px in About, so it
  fits the narrowest panel (StickS3 portrait, 135 px) and is never cut; a native
  test (`test_ui`) checks the kana in both faces, the ink inside the header and
  a label line, and that width.
- **Romanised where only ASCII goes** (`credits::kAppNameLatin`): the boot log
  line (`Tamagotcho <version>`) and `version.py`'s build line, the setup-mode
  SSID `Tamagotcho-XXXX`, the mDNS host `tamagotcho.local`. The portal page's
  heading is `たまごっちょ Tamagotcho` (the phone has Japanese fonts), its title
  and footers say Tamagotcho.
- **Repository and tools.** `kRepo`, the default catalog URL and every
  `github.com/dcarnicer/tangocho` link point at `dcarnicer/tamagotcho`; the
  maintainer renames the GitHub repository after the merge, and GitHub
  redirects the old URLs. The pack builder is `tamagotcho-pack` (package
  `tamagotcho_pack`), still version 0.2.0: nothing outside this repository
  installs it. Firmware releases publish `tamagotcho-<env>.bin`,
  `-merged.bin` and `-manifest.json` (v0.1.0 to v0.2.1 keep their
  `tangocho-*` files). README, docs, CLAUDE.md, the LICENSE holder line
  ("Tamagotcho contributors"), the UX mockups and the release notes follow.
- **Unchanged on purpose.**
  - The pack format: magic `TNGC`, the `.tgc` extension, version 2.
  - The catalog tag `#tangocho-catalog` (and `"format": "tangocho-catalog"` in
    the JSON companion): firmware in the field checks it, so a new tag would
    make one side's catalogs "not a catalog". With the release tag `decks-v2`
    and the file names unchanged too, the published decks release stays valid
    and needs no rebuild. Its records carry absolute
    `github.com/dcarnicer/tangocho/...` URLs, which GitHub redirects after the
    repository rename (the firmware follows redirects); a later decks run
    writes the new name (the base URL comes from `github.repository`).
  - The NVS namespace `tangocho`, so the settings (language, home Wi-Fi, time
    zone, orientation, ...) survive an app-only update; `main.cpp` says so
    where it opens it.
  - `TGC_*` macros, the `tgc::` namespace, file names; the local checkout's
    directory.
- **Consequences.**
  - The join QR payload `WIFI:T:nopass;S:Tamagotcho-XXXX;;` is 33 bytes, one
    more than a version 2 code holds at ECC L, so it is version 3 (29 modules):
    on the StickS3 in portrait 3 px modules (99 px) instead of 4 (116 px); in
    landscape 3 px either way (99 px, from 87). To check that phones still
    scan it.
  - Phones that saved `Tangocho-XXXX` see a new network, and
    `tangocho.local` bookmarks stop answering.
  - Until the repository is renamed, the new default catalog URL answers 404
    (Get decks: no catalog published), so merge, rename, then flash.
- **Cost.** sticks3 flash 1,462,105 -> 1,463,337 B (+1.2 KB, 69.8 % of the
  2 MB app slot): +961 B of glyph bitmaps, +120 B of glyph tables.

## 2026-10-21 – T-Display-S3 checked on hardware; a USB host stands in for VBUS

First run of the firmware on a real LilyGO T-Display-S3 (ESP32-S3R8, 16 MB),
through the serial remote (new env `tdisplay-s3-shots`, like `sticks3-shots`):
the settings tour, the quiz (meaning, reading and kanji questions, reveal,
detail card with stroke order), the date stepper, About, setup mode with its
QR code and Get decks without a home network, in portrait (170×320) and
landscape (320×170), with N5 (es) and N4 (en) from decks-v2. The panel, its
offset and the buttons (GPIO0 confirm, GPIO14 side) work as configured. Found
and fixed:

- **Deep sleep on USB.** `externalPower()` was always false, so after 2 min
  idle the board deep-slept while on a computer and its USB port vanished until
  someone pressed BOOT. The board has no VBUS sense, so it now reports
  `HWCDC::isPlugged()`: the USB-Serial/JTAG peripheral sees the host's
  start-of-frame packets every millisecond (Arduino-ESP32 2.0.17 checks them
  in a tick hook). A plain charger sends none, so on one the board still
  sleeps after 2 min as on battery; that is the price of no extra hardware.
- **Orientation read "Auto"** on a board without an accelerometer (the
  default since 2026-10-19), where it draws portrait. The Device page and the
  picker now show what is drawn; the stored setting stays Auto, as before.
- **Get decks error title over its detail.** The title was centred in a 40 px
  box while the detail started 26 px below the box's top: a one-line title
  (any landscape panel, also the StickS3's) overlapped it. The box is now as
  tall as the title's lines.
- `tools/screenshots/scenarios/tour.txt` still cancelled the date stepper with
  a side tap, which has meant -1 day since 2026-10-20; it now uses a side hold.

esptool note: Homebrew's esptool 5.2.0 read this board's (and the StickS3's)
flash at ~11 KB/s over USB-Serial/JTAG and failed at 921600 baud ("Serial data
stream stopped"); PlatformIO's bundled esptool 4.9.0 read it at ~80 KB/s.
Use the bundled one for flash backups.

## 2026-10-21 – M5Stack Cardputer ADV: a third board, with a keyboard

Branch `feature/cardputer-adv`. Envs `cardputer-adv` and `cardputer-adv-shots`.
**Built and native-tested only: no Cardputer ADV was at hand**, so everything
marked *to confirm* needs the device.

- **The board.** Stamp-S3A (ESP32-S3FN8: 8 MB flash, no PSRAM), the 1.14"
  ST7789V2, a 56-key keyboard behind a TCA8418 on the internal I2C bus (SDA
  G8, SCL G9, INT G11), the G0 button, the battery on G10, a power switch.
  M5GFX and M5Unified (the pinned commit; M5GFX follows M5Unified's
  `>=0.2.31`, as for the StickS3, and resolved to 0.2.34 in this worktree
  against 0.2.33 in an older checkout) detect it as `board_M5CardputerADV`:
  panel, backlight, In_I2C, BtnA = G0 and the battery ADC come from them. The
  env is `esp32-s3-devkitc-1` with `qio_qspi` and no `BOARD_HAS_PSRAM` or
  PSRAM workaround, the StickS3's 8 MB partitions, no M5PM1.
  `[common_esp32s3]` lost its PSRAM settings to `[common_psram]`, which
  `sticks3` and `tdisplay-s3` extend: a verbose StickS3 build gives the same
  flag set for each of its 111 compile and link commands (only `TGC_VERSION`
  moves).
- **Landscape only, no Auto.** Rotation 1, the one M5Stack's Cardputer
  examples and M5GFX's autodetect use (the keyboard below the picture; *to
  confirm*). `board::fixedLandscape()` drops the Orientation row from the
  Device page (`settings::pageItems(p, true)`) and `fixedRotation()` returns
  1 whatever NVS holds. The board has a BMI270, but a device with a keyboard
  under its screen is not turned to read it: `hasAccel()` is false and
  M5Unified does not even start the IMU (it stays in its power-on suspend),
  nor the speaker and the microphone.
- **Keys as actions, not fake presses.** `ui/KeyInput.h` maps each key to one
  of five actions and `keyAction()` (main.cpp) turns an action into the
  screen's own, mostly the button event it stands for, through the screen's
  existing loop (the per-screen dispatch moved unchanged into
  `handleInput()`):
  - down `.` and right `/` = the front tap (next option, row, day, page);
  - up `;` and left `,` = the side tap where it already means previous (the
    quiz's options, the date stepper's day less), a list's focus up
    (wrapping, every list screen: `listFocusUp()`), nothing elsewhere (after
    an answer, the detail card, the done screen);
  - on the quiz's 2x2 answer grid (readings, kanji) the arrows go by the
    layout instead: up and down change row, left and right column, each
    wrapping (`gridOption()` in ui/QuizUi.h). Added after the first hardware
    test: stepping through the tiles in order, as the buttons do, felt wrong
    on a keyboard (maintainer, 2026-10-21);
  - Enter = the front hold, at once on the press: no hold timing, no fill;
  - Esc (`` ` ``, Esc in its Fn layer) and del = the screen's back or cancel
    (the side tap of menus and lists, the side hold of the date stepper and
    pickers); the quiz, the detail card and the done screen have no back, so
    there it opens the settings home like the menu key;
  - Tab = the menu key: the side hold of the quiz flow (the settings home),
    on the settings home itself back where it was opened (a toggle), from the
    settings screens without a radio (decks, pickers, statistics, About, the
    Date and Wi-Fi submenus, Delete progress) straight to the settings home.
    The Wi-Fi screens, Get decks and the network test leave with Esc, which
    also stops their radio; the boot-time date question and the first-boot
    language picker ignore Tab.

  The arrows' legends need Fn, but there is no text entry anywhere, so the
  plain keys are arrows too and Fn does not matter (nor for Esc). **Tab** is
  the menu key rather than `opt`: an ordinary key with its own legend, right
  under Esc in the left column, so "leave this" and "the menu" sit together;
  `opt`, `alt`, `ctrl`, `fn` and `shift` are modifiers (the M5Cardputer
  library reports them as held state), easy to press with another key by
  accident. Tab's usual "next field" does not apply: there are no fields.
- **Repeat, wake, swallow.** Held arrows repeat after 400 ms every 120 ms,
  on the lists and the date stepper only (`keyRepeatsHere()`); only the last
  key pressed repeats, and a late loop turn gets one repeat, never a burst.
  Enter, Esc and Tab never repeat. A key press is input for the idle timers
  and wakes the panel like a button: a dim panel brightens and the key acts, a
  dark one only wakes (that press is dropped and does not repeat). Presses
  read while input is swallowed (after a blocking catalog read, join or
  download) are dropped. During a download Esc or del cancels it like the
  side button. The Delete progress confirmation ignores an Enter in its first
  500 ms: Enter on the list row opens it, and a double Enter must not delete.
- **Hint bars name keys.** The same words; the marks become keycaps (a
  surface-hi box with an icon or a caption: up/down, right, left, the return
  arrow, `esc`, `tab`). `boardHints()` picks the front tap's key (up/down
  where it moves a focus, right where it steps or turns a page, Enter where
  any key goes on), Enter for the hold, esc for back or cancel, `tab` with the
  word "settings" for the side's settings icon, and on the date stepper left
  for its side tap with esc for its side hold ("→ +1 day ↵ OK … ← -1 day
  esc cancel"). Every screen's bar fits one 240 px row in both languages
  (test_quizui). The damaged-storage screen keeps the button marks: only a G0
  hold erases there. The sleep, battery, date and damaged-storage texts that
  name the front button get keyboard forms ("Any key wakes me", "Press Enter
  when it shows today", "Hold the G0 button").
- **Buttons.** G0 is `Button::Select`, with the StickS3 front button's tap
  and hold; there is no `Button::Next` (never down). The remote's virtual side
  button still works, for tests.
- **TCA8418: a small driver of our own**, not the M5Cardputer library: the
  register setup and the key numbering are taken from its ADV reader (MIT,
  credited in `ui/KeyInput.h` and the board file) and the mapping is a pure,
  tested function; the library would bring its own M5Unified dependency, an
  ISR and a vector of held keys. The FIFO is read when INT is low, and every
  100 ms anyway (in case INT is not wired as assumed); an overflow is reported
  as "every key up", so a lost release cannot leave an arrow repeating. *Key
  numbering, the setup and INT to confirm.*
- **Deep sleep wakes on G0 or any key** (ext1, any low, G0 and G11). First G0
  and every key must be up (a release asserts INT too), the FIFO drained and
  the interrupt cleared, so INT is high when the chip sleeps; a key still down
  after 3 s leaves G0 as the only wake source. The waking key is flushed from
  the FIFO at boot, as the StickS3 drops its waking press. *To confirm, with
  the sleep current.*
- **Power.** `batteryPercent()` is M5Unified's reading of G10 (3.3 to 4.15 V
  mapped to 0-100; *to check against the cell*). `isCharging()` stays false
  (M5Unified reports the charger as unknown on this board). `externalPower()`
  is Arduino's `HWCDC::isPlugged()`, true while a USB host sends start-of-frame
  packets: plugged into a computer, with or without a terminal open
  (`isConnected()` would also want the CDC port read); a plain charger reads as
  battery, so the app sleeps there as on battery. The backlight keeps M5GFX's
  256 Hz PWM (the StickS3's 25 kHz change was about its charger's buzz,
  unknown here). No power button: `powerButtonClicked()` is false.
- **Memory without PSRAM** (the numbers are in docs/architecture.md, "Memory
  without PSRAM"). The canvas (64.8 KB), the packs' tables, the renderer's
  cache and the SRS table move from PSRAM to the internal heap, next to Wi-Fi
  and TLS. With the tables in memory N1 (142 KB with the renderer's index)
  and Jōyō (251 KB) cannot fit beside the canvas and Wi-Fi at all, and N2-N3
  (54 KB) leave little room once TLS is up. So:
  - `PackReader` gets `PackMemory::Streamed`: the card table, the glyph table
    and the string pool read on demand through the `PackSource`, with small
    LRU caches (two card blocks, six glyph blocks, sixteen string slots) and,
    in memory, every card's code point and the first key of every 32 glyphs:
    6.9 KB for N5 up to 17 KB for Jōyō. Same validation at open. Pointers to
    strings and glyphs live until enough others were read: `buildQuestion()`
    copies the target's strings, and the passes over every card use
    `codepointAt()` or `card(i, &c, false)`. A board without PSRAM always opens
    packs this way (also the probe of a downloaded pack); a board with PSRAM
    keeps the tables in memory (`InMemoryOrStreamed`: streamed only if they
    ever do not fit). The native suite runs the pack and quiz tests in both
    modes, and a comparison over all twelve published decks (`TGC_PACK_DIR`)
    finds every card, glyph, bitmap, stroke mask and question identical.
  - The renderer's cache of decoded small glyphs gets a 16 KB budget (96
    slots, the least recently drawn first) without PSRAM; with PSRAM it stays
    unbounded (a whole Jōyō deck's small kanji would be 1.5 MB).
  - The SRS table grows 64 records at a time instead of doubling, and the
    queue rebuild reserves its lists: a doubling of 32 KB next to the old copy
    is the kind of request a fragmented internal heap refuses.
  - The estimate with Wi-Fi and a TLS download running leaves about 30 to
    70 KB free (more with smaller decks or fewer records); *to measure*: the
    `pack ...: tables streamed` line gives the heap after a deck loads, the
    `[net]` lines the heap around TLS.
- **Cost.** cardputer-adv: flash 1,416,817 B (67.6 % of the 2 MB app slot),
  static RAM 55,084 B (`.dram0.data` 23,692 + `.bss` 31,392), IRAM 75,838 B.
  sticks3: 1,462,105 -> 1,467,497 B (+5.4 KB, 70.0 %), static RAM 55,180 ->
  55,212 B.
- **Hardware checklist** (flash `cardputer-adv-shots`, then `cardputer-adv`):
  1. Boot: the log says `kbd: TCA8418 ready`, the picture is upright over the
     keyboard (else change the rotation in `BoardCardputerAdv.cpp` begin()),
     the hint bar shows keycaps, the Device page has no Orientation row.
  2. Keys, by hand and with `remote.py key:...`: every key of the table in
     firmware/README.md on the quiz, a list (focus up wraps), a picker, the
     date stepper (left -1 day, right +1 day, Esc cancels), About (right
     turns the page), Get decks (up/down, Enter downloads, Esc cancels a
     download); `key-hold:down` on a long list repeats; letters only wake. A
     wrong key on the screen means the numbering in `ui/KeyInput.h` is off.
  3. The battery percent in the header against a meter; on a charger and on
     a computer (`externalPower()`): idle 2 min on the computer only blanks
     the panel, on the charger it sleeps.
  4. Sleep from Settings › Device › Sleep; wake with G0, then with a letter
     key; hold a key while it goes to sleep (it must not bounce back up).
  5. Memory: load Jōyō, open Get decks and download N1 while watching the
     `pack ...` and `[net]` heap lines; the minimum since boot should stay
     above ~20 KB.

## 2026-10-21 – On'yomi answers in hiragana (a Study setting)

- **What.** Settings › Study › On'yomi ("Lecturas on"): Katakana (default) or
  Hiragana, for learners who read hiragana more easily (the maintainer's
  request). It changes the **answer options** of on'yomi questions only. The
  detail card after a wrong answer keeps katakana, the picked answer
  included: "En la tarjeta está bien que sea katakana". Kun'yomi are
  hiragana either way; the header's ON / KUN pill tells the kinds apart, as
  it has since the UX refresh. NVS `tangocho`/`onkana`: 0 katakana, 1
  hiragana.
- **Packs keep katakana.** The pack contract does not change. The device
  shifts the code points when it builds the question (`buildQuestion()`'s
  `onKana`). A change of the setting with a question on screen rewrites
  that question (`restyleReadings()`), so it shows at once.
- **Readings compare in hiragana.** When distractors are picked, two
  readings that differ only in script are one reading. So a distractor that
  sounds like a reading of the target (火's カ against 日's kun'yomi か) is
  left out in both scripts. Two options that read the same in hiragana never
  both appear. A question therefore has the same options in either script,
  and switching never shows two identical tiles. In katakana this drops an
  on'yomi distractor in a kun'yomi question (and the reverse) that sounds
  like one of the target's readings: a confusing option anyway.
- **Glyphs.** A pack only carries the glyphs its strings use, so the builder
  now adds the hiragana form of every on'yomi character to sets 2 and 3
  (`pack.on_hiragana()`; docs/pack-format.md). The validator requires them in
  v2 packs. v1 packs are exempt: they predate the setting, and the frozen v1
  fixture still reads. The decks published before this change lack some of
  these glyphs: ょ and ゅ in set 2 of N4 and Jōyō, and じ in both sets of N5.
  A missing glyph draws as a box until `decks.yml` runs again. There is no
  fallback: no backward compatibility, the maintainer updates the decks.
- **Cost.**
  - Decks (es): N5 105,120 → 106,424 B, N4 237,624 → 239,316 B, Jōyō
    3,032,404 → 3,032,552 B.
  - Firmware: sticks3 flash 1,468,409 → 1,470,061 B (+1.6 KB), static RAM
    unchanged.
- **Checked on a StickS3.**
  - Hiragana options on an on'yomi question (音: おく おん けん ひん).
  - A switch to katakana and back on the same question (地: たちこし ↔
    タチコシ).
  - A wrong answer whose card shows × タ and ON チ、ジ.

## 2026-10-21 – v0.3.0: the new name, the Cardputer ADV, notes from a file

- **What.** The third firmware release, from `main` d9fa864 plus this
  release's docs, workflow and version changes. It brings the rename to
  たまごっちょ (Tamagotcho), the Cardputer ADV, on'yomi answers in hiragana
  and everything since v0.2.1 (Delete progress, the date screen's buttons,
  reading questions when a card lacks a kind). The decks were rebuilt the same
  day (`decks-v2`, run 39589421091).
- **Cardputer ADV images.** `release.yml` builds `cardputer-adv` like the other
  boards: app-only, merged (8 MB, the StickS3's partition table) and an ESP
  Web Tools manifest. A local `tools/release/merge_image.py` run made its
  merged image (DIO header, as the StickS3's).
- **"What's new" from a file.** The release job checks out `docs/releases`
  and puts `docs/releases/<tag>.md` between the title and the assets (a
  warning when it is missing). Before, it was added by hand after the run. The
  notes no longer say which images were checked: each release's file says.
- **Updating from v0.2.1** keeps everything. The NVS namespace stays
  `tangocho`. `srs.bin` is v1-compatible: `again_total` starts from the
  records' lapses. The new `onkana` key starts at katakana.
- **Pack builder 0.3.0**: the `tamagotcho-pack` name, the reading and meaning
  order, and the hiragana glyphs for on'yomi.

## 2026-10-21 – One image for the StickS3 and the Cardputer ADV

- **Why.** M5Burner lists a firmware under several devices but takes one
  `.bin` per version, and the board was chosen at compile time. The maintainer
  wanted one entry for both M5 boards.
- **What.** A new env, `m5stack` (`-DTGC_BOARD_M5`), compiles
  `board/BoardSticks3.cpp` and `board/BoardCardputerAdv.cpp` into the
  namespaces `tgc::board::sticks3` and `tgc::board::cardputer`;
  `board/BoardM5.cpp` defines every `tgc::board` function by forwarding to the
  board found at boot. Nothing outside `board/` changed: the app already asked
  the board at run time (`hasKeyboard()`, `fixedLandscape()`, `hasAccel()`),
  and the pack memory mode already followed the PSRAM. The single-board envs
  stay; the release builds `m5stack` as a fourth image
  (`tamagotcho-m5stack[-merged].bin`).
- **Which board.** Decided before `M5.begin()`, which needs it (the
  Cardputer's `begin()` frees G11 from the RTC domain, and G11 is the StickS3's
  front button): the StickS3 has 8 MB of PSRAM, the Cardputer ADV none.
  `begin()` then logs `board: <name> (M5 image)` and says so when M5Unified's
  own detection disagrees.
- **PSRAM.** The image is the octal-PSRAM framework build (`qio_opi`), as the
  StickS3's. On the Cardputer the PSRAM init fails ("PSRAM ID read error ...
  Bailing out") and the boot goes on (`CONFIG_SPIRAM_IGNORE_NOTFOUND`); the
  display on G33-G38 works. Checked on hardware first with the v0.3.0 StickS3
  app on the Cardputer. That run also showed that in this core (2.0.17)
  `psramFound()` reads **true** when the init failed (`psramInit()` sets the
  flag without checking under `CONFIG_SPIRAM_BOOT_INIT`), so it opened a deck
  in internal RAM (130 KB) and would have put the canvas in PSRAM. The app now
  asks `tgc::hasPsram()` (`platform/Psram.h`: a SPIRAM heap exists) for the
  pack memory mode, the glyph cache budget and the canvas.
- **Cost.** Flash 1,476,457 B for `m5stack` against 1,470,685 B for `sticks3`
  (+5.6 KB). On the Cardputer the PSRAM framework build leaves less internal
  heap for TLS than `cardputer-adv` does: after the handshake of a Get decks
  download 93 KB free and a 54 KB largest block (60 KB the lowest since boot),
  against 107 KB and 67 KB. Enough; watch it if TLS or the canvas grow.
- **Checked on hardware (2026-10-21).**
  - StickS3, `m5stack-shots`: `board: StickS3 (M5 image)`, the PM1 button,
    tables in memory (290 KB internal heap free), quiz, settings and the
    Orientation row (Auto).
  - Cardputer ADV, `m5stack-shots`: `board: Cardputer ADV (M5 image)`, the
    keyboard, landscape, N1 opened streamed (210 KB free), a Get decks
    download (N2 es, 533 KB in 13.5 s).
  - Cardputer ADV, the merged `m5stack` image at `0x0` after an Erase Flash:
    boots as a new device (storage formatted, the language question).

## 2026-10-21 – v0.4.0: the M5 image, on M5Burner

- **What.** The fourth firmware release, the same day as v0.3.0: the
  `m5stack` image (one build for the StickS3 and the Cardputer ADV, above), the
  small follow-ups (NTP asks twice; the Date page and the Wi-Fi menu no longer
  cut words in portrait) and the new README. `release.yml` builds four
  boards now; the `m5stack` merged image is the one published on M5Burner, as
  one entry listing both devices (docs/m5burner.md).

## 2026-10-21 – A deck unreadable after the second download: WiFiClientSecure's close(0)

- **Symptom.** On the Cardputer ADV, after a Get decks download the loaded
  deck sometimes read nothing until a reboot: its name was "" (log
  `pack : 1232 cards`), the done screen said "All caught up" for a deck never
  studied, and every read of its file failed. First seen 2 times in 4, "after
  a portal session".
- **Reproduced** on the StickS3 with packs forced streamed: always on the
  **second** download of a boot. A health check every second and errno on the
  failed read showed `EBADF` (errno 9): the `FILE*` was fine, its descriptor
  closed. The new reader died in `loadPack()`'s swap, when the old reader's
  file closed, so both had the same descriptor number.
- **Found** by linking a debug build with `-Wl,--wrap=_open_r
  -Wl,--wrap=_close_r` (in this IDF, newlib reaches the VFS through those
  aliases, so wrapping `esp_vfs_open` does nothing) and logging every LittleFS
  descriptor with the call stack of each close. A deck file had descriptor
  **0**, and a `close(0)` came from `WiFiClientSecure::stop()` called by
  `HTTPClient::~HTTPClient()` at the end of `fetchPackFile()`.
- **Cause (Arduino-ESP32 2.0.17).** `stop_ssl_socket()` ends with
  `memset(ssl_client, 0, ...)`, so after a stop the socket number reads 0,
  not -1. Each request stops its client more than once (`HTTPClient::end()`,
  then the destructor, then the client's own), and the next `stop()` sees
  `socket >= 0` and calls `close(0)`. The first TLS request of a boot closes
  stdin; the lowest free descriptor is then 0, so the next file opened takes
  it, and after a download that is the reloaded deck; the next TLS request
  (another download, the portal's catalog) closes it. Every board was
  affected, the StickS3 too (its glyphs are read from the open file).
- **Fix.** `platform/NetFetch.cpp` uses `TlsClient`, a `WiFiClientSecure`
  whose `stop()` and destructor turn socket 0 into -1 before and after the
  base `stop()`. An lwIP socket is never 0 here (sockets take descriptors
  from `LWIP_SOCKET_OFFSET` = 64 - 16 = 48), so 0 can only mean the zeroed
  context. No core patch: the pinned platform stays as it is.
- **Checked** on the StickS3 (streamed, debug build): four TLS requests in a
  boot (the portal's catalog, three downloads through the portal's `/deck`),
  no `close(0)`, no file on descriptor 0 any more, the deck readable
  throughout. The debug build lives on the branch `debug/dead-pack-file`.

## 2026-10-22 – Weakest kanji in the portal

- **Weakest kanji.** The statistics now have the aggregate per-kanji view the
  roadmap asked for. It lives in the Wi-Fi portal, where the roadmap wanted the
  richer views and where there is room for a table; the device's stats screen
  (ring plus six tiles) stays as it is. `SrsStore::trouble()` is pure and
  native-tested, and `PortalStats` carries at most 10 rows.
- **Which cards.** At least 3 reviews and one Again: fewer reviews say little,
  and a card with no miss is not trouble. Accuracy is `(reps - lapses) / reps`,
  the counter the detail card already shows; the list is worst first, ties by
  more lapses, then more reviews, then codepoint. No SRS format change: it only
  reads the existing `reps` and `lapses`.
- **JSON.** `/api/stats` carries the same rows as `trouble` (kanji, codepoint,
  reps, lapses, accuracy), so a script gets them without parsing the page.

## 2026-10-22 – Common readings the Jōyō table leaves out

- **Extra common readings.** The Jōyō table is the school curriculum; 等 など,
  経 た.つ and 被 かぶ.る are everyday readings it does not approve, so
  `--common-readings` never asked them. The project-authored `EXTRA_COMMON`
  table (`readings.py`) puts them in the approved tier for the ordering and
  `worth_asking()`; `classify()` still says "not in the table", so the reports
  keep showing the table's truth. The other readings stay in the card as valid
  answers. JLPT N3 now asks 等 など and 経 た.つ, N2 asks 被 かぶ.る.
- **Decks.** Published in `decks-v2` on 2026-10-22 (`decks.yml` run
  39746603559). The published N3/N2 packs were checked and their catalog
  SHA-256 verified.

## 2026-10-22 – Deck update checks

- **Why.** Get decks already marked a deck "update" when its size differed
  from the catalog, but only if the user opened it and compared by hand. The
  device now notices at boot and says so: the Decks group shows "N updates",
  a new Updates row opens the filtered list, and a hold replaces the pack.
- **When.** At boot, before the first question, once a day on external power
  or once a week on battery from 50 %. A power-cut boot skips it (the date
  screen already uses the radio); the next normal boot checks. A small screen
  shows the join, any press skips it, a 30 s cap gives up, and the result
  stays two seconds. The policy keeps the radio-off rule: one join, radio off
  before the quiz.
- **Size only.** `catalogDeckState()` compares the installed file's size with
  the catalog's exact `bytes`; hashing the local file against the catalog's
  SHA-256 is the follow-up (a same-size rebuild is missed). Downloads still
  check the catalog's size and SHA-256 before the atomic rename, and replacing
  a pack keeps SRS progress (per kanji, docs/srs.md section 2).
- **State.** NVS `tangocho`: `updday` (epoch day of the last completed check),
  `updcount` (a badge) and `updok` (a catalog read has succeeded, so "up to
  date" is a real answer). The updates list always reads the catalog again; a
  failed or skipped check records the day but leaves the count and `updok`.
- **No automatic download.** The check only tells; the user holds to update.
- **Checked on a StickS3 and a Cardputer ADV (2026-10-22).** On the StickS3 the
  boot check joined the saved home Wi-Fi, read the catalog and showed "All
  decks are up to date" with the radio off; a deliberately replaced
  `n4-en.tgc` (189,660 B, no strokes) was detected by the Updates row, the
  hold downloaded the catalog build (238,688 B, size and SHA-256 checked),
  removed the row and left the loaded N5 at 5 due / 67 new. On the Cardputer
  the keyboard drove the same flow, and the automatic boot check counted the
  replaced N4 (the badge showed 1; its two-second result screen passed before
  the remote could capture it). Both devices were restored afterwards; the
  Cardputer's original M5Launcher flash was backed up and written back whole.
  Still pending: capturing the automatic result screen with N > 0, the skip
  and failure paths, and the battery thresholds.

## 2026-10-22 – Decks from a kanji list

- **Why.** JLPT levels, school grades, the Jōyō set and WaniKani cover the
  common cases, but a textbook chapter or a class list is none of them.
  `build --kanji-file PATH` takes the selection from a plain UTF-8 text file.
- **Format.** One kanji per non-blank line; surrounding whitespace, an optional
  UTF-8 BOM and lines whose first non-space character is `#` are ignored.
  Duplicates keep their first occurrence. A line holding anything other than
  exactly one Unicode character is an error naming the line number. A
  character KANJIDIC2 does not have is a warning and is skipped, so one typo
  does not throw away the rest of the list. The parser is
  `kanjidic.parse_kanji_file()`, pure and tested without the cache.
- **Selection and exclusivity.** The file is the whole selection: it cannot be
  combined with `--jlpt`, `--grade`, `--joyo` or a WaniKani token (flag or
  `WANIKANI_TOKEN`), and the "give at least one selection" error now names it.
  The pack format does not change: the cards still come from KANJIDIC2, and the
  data licence is the same (CC BY-SA).
- **Order.** The file's line order is the introduction order on the device:
  a new `"file"` value in `kanjidic.ORDERS` makes `make_cards()` keep the
  input list and assign `level` 0, 1, 2, ...; it is the default with
  `--kanji-file`. An explicit `--order jlpt` or `--order grade` still sorts the
  selected set. `--common-readings` and `--meaning-order` run on the selected
  raw list (faster, and their output cannot reorder it); the meaning-override
  check still sees the full KANJIDIC2 so an override for a kanji outside the
  file is not reported as missing.
- **Deck name.** The file's stem, made safe for the device's ASCII header and
  the catalog's rules (non-printable/non-ASCII characters become spaces,
  whitespace collapsed, 64 bytes at most); an empty stem is `Kanji`.
  `--name` still overrides it and the existing ASCII/catalog warnings still
  apply. There is no CSV, Anki or spreadsheet import: the list is one character
  per line.

## 2026-10-22 – Deck updates compare SHA-256 too

- **Why.** `catalogDeckState()` compared only the installed file's size with the
  catalog's `bytes`, so a rebuilt pack with the exact same byte count was
  invisible. The catalog already carries each deck's SHA-256; the update check
  now uses it and the same `DeckState::Update` is shown by Get decks, the boot
  check, the updates list and the portal.
- **Boundary.** The comparison stays pure C++ in `catalog/Catalog.h`: a
  size-only overload for callers without a digest, and a size + digest overload
  that takes two optional 32-byte arrays. Hashing itself is Arduino-only
  (`platform/PackHash.h`, mbedTLS, 4 KB streamed reads) because LittleFS does
  not exist in the native build. `main.cpp` and `WifiPortal` hash the installed
  file only after its size matches the catalog's, so a differing size is
  decided without reading several megabytes.
- **Fallback.** A null digest (open/read/allocation failure, or no catalog
  digest) means the size-only answer. A failed hash therefore marks the deck as
  installed, never as an update. Nothing is cached: the next check hashes
  again, so replacing a file behind the firmware's back cannot leave a stale
  "up to date". On Get decks the states computed for the list are handed to the
  update count instead of hashing every pack twice; a short serial line reports
  the total hashing time of each pass.
- **Checked on a StickS3 (2026-10-22).** A custom catalog declared the installed
  `n5-en` with its exact size (106,124 B) and another SHA-256: the portal and
  the device's Updates list both showed Update. Holding it downloaded the
  published deck, removed the row and kept 5 due / 67 new. The published
  catalog then showed the other decks installed from older builds as updates
  too (same size, different digest), which is the case this change exists for.

## 2026-10-22 – Progress backup and restore in the portal

- **Why the whole SRS file.** The portal now downloads `/state/srs.bin` as
  `tangocho-progress.bin` and can upload it back. The v1 file is the only
  complete representation of progress: every deck's records plus the lifetime
  counters (answers, Again answers, time, streaks). A second JSON/text format
  would have to be kept in sync with the scheduler; the raw file is already
  versioned and CRC-checked. Settings (Wi-Fi, language, time zone) live in NVS
  and are deliberately **not** in the backup; deck files are not either (Get
  decks or an upload installs them). Restore is meant for the same v1 format.
- **Atomic and validated safety.** Uploads stream to `/state/.progress.tmp`,
  capped at the exact v1 maximum `kSrsMaxFileSize` (131,124 bytes) and checked
  against the declared Content-Length early. The temp is checked with
  `SrsStore::validateBytes()` (magic, version, header size, count/size, CRC,
  sorted codepoints) before the app is called, so an invalid, truncated or
  aborted body cannot touch the live file. That check does not build the record
  table: on the no-PSRAM Cardputer a maximum-size file (131 KB) would otherwise
  need a second buffer of the same size, so the validator allocates one buffer
  and rejects cleanly if even that fails. The download streams the file
  without loading it, and falls back to `srs.bak` when a power cut left no
  `srs.bin`, which is the file the app itself loaded.
  The app then saves pending answers, renames the current `srs.bin` to
  `/state/srs.before-restore.bin` (removing the old one first) and renames the
  temp over `srs.bin`. A failed rename or reload puts the safety copy back and
  reloads it, so every failure path leaves the previous progress loaded. The
  safety file stays after success, for a manual recovery.
- **Clock alignment.** A restored file carries another device's `now_day` and
  `epoch_anchor`. The page already posts its clock on every load, so the
  redirect after the restore triggers `POST /time`: `applyWallClock` anchors or
  advances the restored index to the real study day and aligns the 04:00
  rollover with this device's zone. This is why the restore result redirects
  instead of rendering a final page.
- **Security and UX.** The portal has no password. The download is read-only;
  the restore replaces all decks' progress, so it is behind a confirm dialog
  and refuses while a deck download or URL fetch is in progress (the existing
  Busy notice). The "no file yet" download is a notice, not an error page.
- **Checked on a StickS3 (2026-10-22).** A 244-byte backup with 12 records
  downloaded; after one wrong answer the counters were 16 answers / 3 Again;
  restoring the backup returned them to 15 / 2 and the downloaded file matched
  the backup's SHA-256. A random 244-byte upload was rejected and left the
  state untouched. The session kept 5 due / 67 new across a deck update.

## 2026-10-22 – Browser install page on GitHub Pages

- **Why GitHub Pages and not the release.** ESP Web Tools fetches the manifest
  and then the image with `fetch()`. GitHub release assets do not send CORS
  headers, so a page served anywhere else cannot read them. The page is
  therefore deployed as one Pages artifact together with the release's
  manifests and merged images; the manifests' relative paths then resolve on
  the same origin. GitHub Pages is free for a public repository and needs no
  other host.
- **Why `workflow_run`.** A release created with `GITHUB_TOKEN` does not
  reliably emit `release: published` (GitHub suppresses events from the token
  to avoid loops), so `.github/workflows/pages.yml` waits for the **Release**
  workflow to complete successfully instead. A manual dispatch takes an
  optional tag and otherwise publishes the latest release.
- **First install only.** The only images in the release that ESP Web Tools can
  write in one step are the merged images. They start at `0x0` and erase the
  NVS settings (home Wi-Fi, preferences, time zone); the LittleFS partition
  with the decks and study progress is untouched. Updates therefore stay on the
  manual path: the app-only `tamagotcho-<board>.bin` at `0x10000` (or
  M5Launcher), which keeps the settings. The page says so twice, next to the
  install buttons and in its own Updates section. The page itself has not been
  tried on hardware yet (2026-10-22); it writes the same merged image at `0x0`
  that the esptool and esptool-js runs verified.
- **Pages setup.** Pages was enabled on 2026-10-22 in **Settings → Pages →
  Source: GitHub Actions** and the v0.4.2 page deployed by a manual
  `workflow_dispatch` (run 39805320148: page, manifest and merged image all
  HTTP 200). The workflow does not use `configure-pages`'s `enablement: true`:
  that needs repository-admin rights and would flip a maintainer setting
  silently. A later Release republishes the page automatically.
- **Pinned installer.** The page loads ESP Web Tools 10.4.0 from unpkg
  (`install-button.js?module`), not `@latest`: the custom element is the only
  runtime dependency and a fixed version keeps the flash protocol stable. The
  page remains readable with JavaScript off: the manifest and merged-image
  links are ordinary downloads.
- **Renderer.** `tools/install-page/render.py` is stdlib only, replaces
  `{{TAG}}`/`{{VERSION}}`, and has a `--check` mode that fails on an unreplaced
  token or a manifest/fallback file missing from the Pages directory.

## 2026-10-23 – Battery discharge test

- **Why a test build.** The idle timeout deep-sleeps after 2 min on battery, so
  the cell cannot reach 3 % with the app running. `sticks3-batt`
  (`TGC_BATT_TEST`) pushes the dim and idle sleep out of the way, forces full
  brightness, shows the percentage in the quiz header and appends a line a
  minute to `/batt.log`, printed over USB at boot and once a minute. Test only.
- **What the run showed.** StickS3, 2026-10-23: 100 % → 0 % in about 2 h at
  full brightness. The guard slept after three 0 % readings; the gauge jumped
  from 6 % to 0 %, so the exact 3 % was not observed (the rule is native-
  tested). With USB in and the front button pressed, the device woke at 14 %
  and resumed (`boot after critical (usb)`). The 6 % no-USB resume is
  accepted as working: the gauge is unreliable at that level, and the USB
  resume plus the native `canResume` rule are the evidence.
- **The normal UI keeps the icon only.** The percentage in the header is part
  of the test build; the release screens still show the battery icon, as
  before.

## 2026-10-23 – Update count from any Wi-Fi session

- **Why.** Joining the home network is the expensive part (up to 40 s of radio);
  a catalog read once connected is a few seconds, and the portal already
  compares every entry with `/packs` for its rows. The device now refreshes the
  update count from Get decks, the portal, the network test and the boot-time
  date sync, not only from the standalone boot check.
- **Policy.** `updday` records any catalog read, so the standalone check does
  not repeat a check another session just did. The date sync is automatic and
  only adds the catalog read when `deckUpdateCheckDue()` says due; the
  user-initiated sessions refresh whatever the battery. The standalone boot
  check remains for days with no other Wi-Fi session.
- **UX.** Only the boot-time check shows the "DECK UPDATES" result screen; the
  portal, Get decks and the network test update the badge silently. The portal
  passes the states it already computed for its rows, so the refresh does not
  hash the packs twice.
- **English result.** The old "N deck updates available" was cut in the 127 px
  box ("6 deck / updates avail..."); the result now says "N updates".

## 2026-10-23 – main.cpp split into the app layer

- **Why.** `firmware/src/main.cpp` had grown to 6,832 lines: every screen, the
  quiz loop, the settings, Get decks and the deck updates, the Wi-Fi and portal
  glue, the boot and date flow and the power handling. Every feature branch
  appended to it, so branches developed in parallel (a Learning mode is next)
  conflicted there.
- **The cut.** `firmware/src/app/`, namespace `tgc::app`: one file pair per
  screen or area (the quiz, the detail card, the done screen, the settings
  tree, the pickers, statistics, About, the decks, Get decks, the deck updates,
  the Wi-Fi screen and the portal's hooks, Settings › Wi-Fi, progress, the
  clock, the date screens, power, input, the serial remote, the boot), plus
  the shared parts: `App` (the open deck, the SRS store and queue, the screen
  on top, NVS), `UiStrings`, `Display` (back buffer, pushes, rotation),
  `ScreenKit` (header, hint bar, lists, error and notice screens) and `Net`
  (what the Wi-Fi sessions share). `main.cpp` keeps `setup()` (which runs
  `boot()`), `loop()` and the two dispatchers, `drawScreen()` and
  `handleInput()`; the screens' branches of `handleInput()` became each
  screen's own loop function. docs/architecture.md, "The app layer", lists
  which file owns what.
- **Moved, not rewritten.** The code was moved verbatim, line for line; what
  other files use is declared in the module's header (default arguments moved
  there), the rest is in an anonymous namespace. `ui()`, `keysOr()`, `listX()`,
  `listW()` and `wideRows()` became inline functions in their headers, so they
  still cost no call. No string, timing, NVS key or file format changed.
- **Where new code goes.** A new screen is a `Screen` value, its own `app/`
  file pair (state, draw function, loop function) and one line in each
  dispatcher; a list screen also gets its cases in `app/Input.cpp` (the
  keyboard). Shared code goes in the module that owns the concept, never back
  into `main.cpp`; pure, testable logic still goes in a pure module.
- **Cost.** About 5.4 KB of flash (StickS3 1,486,073 → 1,491,537 B of the 2 MB
  app slot; Cardputer ADV +5.3 KB, M5 image +5.5 KB) and up to 48 B of RAM.
  In one file GCC inlined each screen into its only caller (`drawScreen()`,
  `handleInput()`, `setup()`); across files it cannot (the Arduino build has no
  LTO), so each is now a function of its own with its call, its literals and
  its unwind entry (about 3 KB of code and 2.4 KB of `.eh_frame` and exception
  tables).

## 2026-10-23 – Learning mode: proposal first, mockups in today's style

- The learning mode starts as a **proposal** (`docs/learning-mode.md`), like
  the UX refresh: today's flow of a new card, options, a recommended design,
  a phased plan and ten numbered decisions for the maintainer. Nothing in it
  is decided here; the answers will get their own entry.
- **Mockups from a sibling script.** `tools/ux-mockups/learning.py` reuses
  `render.py`'s canvas, glyph and KanjiVG helpers but draws the style the
  firmware has now (flat tiles, 2 px gaps, the Noto Sans JP UI font on its
  20 px pitch, `quizGeom()` and `render/Widgets.cpp` geometry). `render.py`'s
  "after" images are the proposal of 2026-10-18 (rounded corners, Klee One),
  which §6 of docs/ux-refresh.md changed, so they are left as the record of
  that proposal rather than restyled. The "before" images were checked
  against the device screenshots in `docs/images/`. Output is deterministic;
  the PNGs (native, 3x and a contact sheet, ~0.2 MB) are committed under
  `docs/learning-mode/`.

## 2026-10-23 – Learning mode decisions

- The maintainer accepted every recommendation of docs/learning-mode.md §6:
  an intro card for a never-seen kanji inside the daily session (no separate
  lessons mode), then two learning steps (kanji → meaning, then a reading)
  three items apart; the side tap on the intro means "known" (asked at once,
  as before); the intro is recorded as an exposure (S 0.40 d, D 5.28, a new
  `learning` flag bit) and is not an answer; Study › Introduce (On/Off, On by
  default) for all decks; intro time capped at 30 s counts as study time;
  new cards stay after the reviews.
- **Example words are not in this round.** They need pack format v3 and JMdict
  word data in the packs, and JMdict's Spanish glosses have not been measured;
  that measurement comes first, then (b) words with glosses or (c) words
  without them is decided as phase 4.
- **Order of work.** Phase 1 (SRS and queue, pure, native-tested) is built
  before the `main.cpp` split lands, with learning off unless enabled, so the
  device behaves as before; phase 2 (the intro screen) builds on the split.

## 2026-10-23 – Learning mode phase 1: choices the design left open

- **A missed step is relearned in its own mode.** Today's relearn picks the
  least used mode when it is served; after a missed step 1 and a step 2 that
  would be meaning → kanji, which the design keeps for the next day (O3). So
  the relearn of a step asks kanji → meaning (or the reading) again; any other
  relearn is unchanged. Step 2 is inserted before the relearn push, so both
  keep their gaps (3 and 5 items) and step 2 comes first.
- **The session cap counts an intro with its steps** (1 + 2 of the 200), so a
  session's screens stay within it; with 195 reviews due, one intro fits
  instead of five cold questions. With learning off nothing changes.
- **An intro is a done item, also on "known".** `answeredCount()` counts
  `introduced()` and `known()`, so done + left holds through intros; "known"
  then shortens the session by the two steps it skips.
- **Strict reports.** `introduced()` and `known()` act only on the intro on
  screen and `introduce()` only on a never-seen kanji (false otherwise), so a
  double report cannot add steps or reset a record. An intro never moves the
  mode rotation (no question was asked).
- **Intro time is a separate call**, `addIntroMs()` (capped at 30 s), so the
  app can count the intro's time on "known" too, where `introduce()` is not
  called.
- **Options are clamped:** 1 or 2 steps, a gap of at least 1 item.
- **Schedules checked** with the firmware's own store: both path (C) rows of
  docs/learning-mode.md §3.5 come out exactly (1, 4, 13, 41, 116 and 1, 2, 6,
  17, 42; 5 and 6 reviews in the first year). The first-Good row (today's and
  "known") has its fourth review on S = 98.50, a rounding boundary: the host
  gives 99 and then 263 days where the table says 98 and 261.

## 2026-10-23 – Example words: glosses in both languages, Spanish reviewed by hand

- **Why not JMdict's Spanish glosses.** Only JMdict's Japanese and English parts
  are CC BY-SA 4.0; the Spanish glosses come from HISPADIC and RUI, which have
  no licence the packs can carry (docs/example-words.md). They stay unused, as
  in docs/meaning-order.md.
- **Decision 9 is (b) in both languages.** English glosses come from
  `JMdict_e`. Spanish glosses come from a project-authored table,
  `tools/pack-builder/data/example_glosses_es.tsv`, pre-filled from the
  `JMdict_e` gloss through the pinned FreeDict dictionary (the best automatic
  source, but wrong or doubtful for about one word in five: bank → "orilla")
  and reviewed by the maintainer level by level, N5 first. A word without a
  reviewed Spanish gloss is shown with its reading only, so a level can ship
  before its review is done.
- **One format.** Pack format v3 has one gloss slot per example word, empty
  when there is none; the choice of source never changes the format.

## 2026-10-23 – Example words in packs: format v3

- **A version bump, on purpose.** The words need a header field and the
  64-byte header is full, so v3 grows it to 80 bytes (`header_size`):
  `words_off`, then three reserved u32 for later optional sections (0 =
  absent, no bump). Released firmware only requires `header_size >= 64`, so
  the section could have been a compatible v2 extension. It is v3 anyway:
  decks with words are 12–18 % larger and show nothing new on firmware that
  cannot draw them, and rebuilding `decks-v2` with them would make every
  v0.5.1 device see every deck as an update (the update check compares
  SHA-256). With v3 they go to their own `decks-v3` release and `decks-v2`
  stays byte for byte what v0.5.1 downloads (docs/pack-format.md, "Rollout
  of v3"). Reverting to the compatible form would be the version constants
  in the builder and the reader plus that section of the spec.
- **v3 only when asked.** The builder writes v3 only with `--example-words`;
  without it the output is byte-identical to the previous builder's (checked
  for N5, N1 and Jōyō in both languages, build time aside), so `decks.yml`
  keeps producing `decks-v2` until the rollout.
- **Layout.** A section header (`entry_size`, `word_count`), a card index of
  `card_count + 1` u32 (card *i*'s words are entries `first[i]` ..
  `first[i+1] - 1`) and 16-byte entries: word, reading and gloss as string
  offsets, the kind (on/kun) and the byte span of the reading the kanji
  reads (`にち` in `まいにち`, from JmdictFurigana; 2 bytes a word so the
  intro can highlight it). The strings join the main string pool:
  deduplicated with the cards' own, and the same lifetime rule and memory
  modes as a card's strings, so the reader caches nothing new; the section
  is read on demand like the stroke section and validated at open.
  `entry_size` lets a field be appended without a bump.
- **The words' kanji go into set 2**, as text glyphs at `text_px` (18 px),
  not into sets 0/1: the renderer's text routines, and the UI font's
  fallback to set 2, then draw a word with no change.
- **`skip` rows apply in every language.** The table is the Spanish glosses',
  but a skip judges the word (本木: rare), and English and Spanish decks show
  the same words; the next candidate is taken, and `sync-glosses` drafts it
  for review.
- **English glosses: one change to the measured rule.** A gloss over 24
  characters first loses its parenthesised notes and is dropped only if it is
  still too long; the research's rule left 水 "water (esp. cool or cold)", 来る
  "to come (spatially or temporally)" and 北海道 without a gloss in N5.
- **One pick, in the builder.** The research's selection moved into
  `tamagotcho_pack/words.py`; the two scripts import it and print exactly
  what they printed before. A word whose characters the pack's font lacks is
  left out with a warning (never with Noto Sans JP), not replaced.
- **`sync-glosses` only appends.** Existing rows are never rewritten, so a
  review in progress is safe; its drafts carry a `CHECK:` note and FreeDict's
  suggestion. After the N5 review it appended the replacements for the five
  skipped words: 旗本 (本 もと), 途中 (中 チュウ), 川柳 (川 セン), 幾何学
  (何 カ); 円 まる.い has no other word.

## 2026-10-23 – The intro card as built

Learning mode phases 2 and 3 and the intro's example words
(`feature/learn-intro`; docs/learning-mode.md §5, "What building it
changed").

- **One "next item" for every caller.** `newQuestion()` became `nextItem()`,
  which returns the screen to show (Quiz, Intro or Done) without drawing it;
  the callers that set `gScreen` take `showNextItem()`, those that set
  `gBeforeMenu` take the value. No caller keeps a two-way branch.
- **An intro is never left stale.** Every rebuild drops the open intro from
  the queue, whose `introduced()` / `known()` then refuse it. Each rebuild
  with an intro on screen or behind the settings replaces it with the new
  queue's next item (`refreshAfterRebuild()`: New per day, Introduce, a date
  set by hand or synced, a failed restore); the deck, restore and reset paths
  already took a fresh item. Should one slip through, a press on it records
  nothing and goes on.
- **The intro's clock starts with its first frame**, not when the queue hands
  it over: one made ready behind the settings (a deck change) is seen only
  when they close. The press guard (400 ms) restarts on that frame, on the
  turn to page 2 and when the settings close. A press that went down inside
  the guard is dropped up to its release; keys, which have no release here,
  only inside it.
- **The layout is pure** (`introLayout()`, `planIntroCard()`,
  `planIntroWords()` in `ui/QuizUi.h`) over a per-code-point advance, so
  `test_quizui` checks it with the UI font's real advances (18 px for kana
  and kanji) and the widest strings of the N5 decks; `wrapLines()` copies
  `Renderer::wrap()`'s rules so the plan and the drawing agree.
- **Words: inline only when none would be lost** (the T-Display-S3's
  portrait), else page 2. **Landscape page 2** sets each word's form and
  reading side by side over a one-line gloss across the panel, the head as one
  text line (the kanji from the text set, which holds it in a deck with
  words): two 112 px columns cut two N5 English glosses at the third line,
  the full 232 px fits every one on one. Portrait keeps the mockup.
- **Study › Introduce sits under New per day** (both are about new cards);
  Spanish values "Sí" / "No". Changing it rebuilds with the day's "+10 new"
  kept (`extraNewToday()`).
- **Keys**: the intro joins the quiz flow (Esc and Tab open the settings);
  left and up are "known" (the side tap), right, down and Enter go on, so the
  hint bar's side keycap is ← (`boardHints()` maps the check icon to it).
- **The detail card is unchanged**: its kanji box, animation, counter and
  reading rows moved to `app/KanjiCard` as they were, the animation keyed to
  `gAnim.cardIndex` instead of the question on screen.

## 2026-10-24 – decks-v3 with v0.6.0

- **Steps 2 and 3 of the v3 rollout together** (docs/pack-format.md,
  "Rollout of v3"): `decks.yml` builds every published deck with
  `--example-words`, which makes them v3 and sends them to `decks-v3`, and
  `HomeWifi::kDefaultCatalogUrl` points at `decks-v3/catalog-v2.txt` in the
  same release, v0.6.0, the first that shows the words (the intro card).
  `decks-v3` is published before the firmware tag, so the default URL
  answers from the first boot of v0.6.0.
- **Spanish decks ship before their review.** Only N5's table is reviewed;
  `n4-es` .. `joyo-es` show their words with the reading alone until each
  level is reviewed and the decks rebuilt in place (the update check then
  offers them, their SHA-256 changing).
- **`decks-v2` is left as it is**, for v0.5.1 and older; no rebuild planned
  (no backward compatibility, decisions of 2026-10-18).

## 2026-10-24 – The portal can replace and delete the loaded deck

- **Found on the StickS3:** an upload under the loaded deck's file name failed
  with `upload rename failed`. The app keeps that file open (`gSource`: the
  glyphs are read from it), and esp_littlefs refuses to unlink an open file
  ("Has open FD") or to rename over one ("dst is open"). Get decks closed the
  deck before its download; the upload, the URL download and the delete did
  not. The delete is the worse case by the same rule (not seen on the device):
  it forgets the deck's progress and saves before it removes the file (save
  order, docs/srs.md §2.1), so it lost that progress and kept the deck.
- **A hook, `Hooks::onBeforeReplace(path)`**, so the portal still knows
  nothing of the loaded deck: the app closes it when `path` is its file
  (`closePackIfLoaded()` in `app/Decks`, which Get decks and the delete use
  too) and says whether it did; then the portal calls `onPacksChanged`
  whatever the outcome, which reopens the new file, or the old one when the
  swap failed. A failed rename after the old file was removed rescans as well,
  as the URL download already did.
- **When:** an upload calls it only after its body validated, right before
  the remove and the rename, so a rejected upload leaves the deck open and the
  question kept for "Continue" as it was. The URL download calls it before it
  starts, as Get decks does: `fetchPackFile()` validates inside, and a callback
  into NetFetch for one rarely used form was not worth it; a failed download
  then reopens the deck, with a fresh question (`portalPacksChanged()`).

## 2026-10-24 – OTA firmware updates

Design in docs/ota.md; every decision of its §8 taken as recommended.

- **Two app slots, the space from LittleFS.** 8 MB boards: `app0`/`app1` of
  1.75 MiB and LittleFS 5.94 → 4.44 MiB (the Jōyō deck and N1 no longer fit
  together); the T-Display-S3: 2 MiB slots, LittleFS 11.94 MiB. `nvs` and
  `app0` keep their offsets; `phy_init` goes.
- **The move is by hand, once, over USB**: progress backup on the portal,
  flash, Get decks, restore. LittleFS starts elsewhere and is formatted;
  settings and Wi-Fi stay in NVS when the parts are written at their offsets.
  No migration tool (one user, no backward compatibility).
- **A release manifest**, `tamagotcho-firmware.txt` (docs/ota.md §3.1), read
  from `releases/latest/download/`; each device takes the row of its own
  build environment. Development builds only read an overridden manifest URL.
- **Looked for with the deck update checks** (the same Wi-Fi sessions and
  battery policy) plus Check now; installed only by hand from Settings ›
  Device › Firmware, through Arduino's `Update` (streamed, size and SHA-256
  checked before the slot switches).
- **Rollback**: the framework's bootloader has it; the image defers the
  verdict (`verifyRollbackLater()`) and marks itself valid after `setup()`
  and 10 s of the loop. A rolled-back version is remembered and not offered
  again.
- **Later**: Previous version (switch back by hand) and a firmware upload on
  the portal for development.

## 2026-10-24 – OTA phase 1: the layout and the release side

docs/ota.md §6, phase 1: the two-slot tables of §2, the manifest of §3.1.

- **`TGC_ENV` is a `build_src_flags` with `${this.__env__}`**, set once in
  each board's base env (`sticks3`, `tdisplay-s3`, `cardputer-adv`,
  `m5stack`). The derived envs copy `build_flags` with
  `${env:sticks3.build_flags}`, which expands in the parent and would carry
  its name; an option inherited through `extends` expands in the inheriting
  env, so `sticks3-shots` gets `"sticks3-shots"`, once. It cannot sit in
  `common_esp32s3`: PlatformIO expands every section for the project checksum
  of `pio run`, and `${this.__env__}` fails outside an `env:` section. Only
  `src/` gets it, which is where it is read.
- **The manifest script finds each env's table in platformio.ini**
  (`board_build.partitions`, followed through `extends` as PlatformIO does)
  rather than in a second list in `release.yml`, and takes the envs from the
  `tamagotcho-<env>.bin` files of `dist/`, sorted by name. A table must have
  two or more app slots of one size, the limit an image is checked against;
  every image over it is listed and nothing is published.
- **Release tags must be `vMAJOR.MINOR.PATCH`** (the resolve job, before any
  build): the manifest's `version` line has to parse that way, and a device
  takes any other version for a development build, which never updates.
- **`boot_app0.bin` is a release asset**, staged by the StickS3 job only (the
  same framework file for every board), so the app-only USB update has
  everything it needs: `write_flash 0xe000 boot_app0.bin 0x10000
  tamagotcho-<board>.bin`. `merge_image.py` now always gets it (the tables
  have `otadata`) and fails without it.

## 2026-10-24 – OTA: device side as built

Phase 2 of docs/ota.md (its §9 lists what differs from the design).

- **Valid before any deep sleep, rollback from a fatal boot screen.** The
  framework's bootloader skips `otadata` on a deep-sleep wake
  (`CONFIG_BOOTLOADER_SKIP_VALIDATE_IN_DEEP_SLEEP`), so a pending image most
  likely survives a sleep still pending; the hardware test confirms it.
  `prepareDeepSleep()` marks a pending image valid once the loop has started
  (setup() returned: the filesystem, a deck or the no-deck screens), which is
  right either way. A pending image that reaches `halt()` or the
  damaged-storage question rolls back at once, since sleeping there would wake
  into it again. An install marks a pending image valid first: it overwrites
  the slot the rollback would go to. Else valid after 10 s of the loop.
- **`verifyRollbackLater()` is true only on our layout**: an app M5Launcher put
  into its own slots is marked valid by `initArduino()` as before.
- **A rollback is told by an NVS record**, not by the IDF: the install writes
  `otanew` (the version) and `otaslot` (the slot) once the image matched and
  before `Update.end()` switches the slot (no record, no switch); the new
  image clears them when it is marked valid; a non-pending boot in the other
  slot with them set is a rollback, remembered in `otabad` (never offered
  again, dev builds included) and said once at boot after the deck opens.
  `esp_ota_get_last_invalid_partition()` names `ota_0` on a device whose
  `otadata` is erased, and the image's app description carries the IDF's
  version, so neither is reliable alone; the first is logged.
- **Install re-reads the manifest** in its own session, so a badge from an
  earlier boot never installs a stale row; the RAM row is for the screen.
- **The sessions skip the manifest when no server answered the catalog**
  (connect or TLS failure), so a session without internet is not slower; the
  manifest body has 10 s.
- **The home's Device row marks an update without a version**:
  "Dispositivo" leaves 1 px of its 93 (portrait), "Device" + "v0.7.0" misses by
  3. Wide rows (landscape) carry the update arrow in place of the chevron; in
  portrait the arrow (3 px wider than the chevron) cut the label to
  "Dispositi..." on the StickS3, so narrow rows colour the gear icon amber
  instead (seen on the device, 2026-10-24). The Firmware row names the version
  ("v0.7.0 available", 19 cells at most).
- **The NetFetch sink**: `fetchToSink()` holds the request, the announced size,
  the timeouts, the progress and the size and SHA-256 checks;
  `fetchPackFile()` keeps its space checks, temp, probe and rename around a
  file sink with the same order of checks. The OTA sink refuses a byte past the
  manifest size itself; `ota::install()` leaves Update open and
  `ota::activate()` (`Update.end()`, without `evenIfRemaining`) runs only after
  both checks passed and the record was written. Two new statuses: `NoSlot`,
  `BadImage`. Version strings are kept up to 40 characters (a manifest's
  `vX.Y.Z` is at most 33).
- **The blocking-transfer progress is shared**: `netTransferBegin()`,
  `netProgress()`, `netTransferEnd()`, `netSleepIfAsked()` in `app/Net` serve the
  deck download and the install (side button / Esc cancel, the power button and
  a critical battery cancel and sleep).
- **The manifest URL override** is NVS `net`/`fwurl`, next to the catalog's
  `cat`, written by the portal (`POST /fwurl`); http:// is accepted there as for
  the catalog. The build environment is `TGC_ENV` (phase 1 sets it per env;
  `platform/Ota.cpp` falls back to "unknown", which no row matches).
- **Strings**: "Buscando..." for Spanish "Checking..." ("Comprobando...", 137
  px, is one word too wide for the 127 px portrait line) and "Secure link
  failed" / "Sin conexión segura" on the Firmware screen (the shared TLS
  message takes three lines there). `test_settings` checks them.


## 2026-10-24 – Decks on the microSD card

Design in docs/microsd.md.

- **Decks on the card, progress on LittleFS.** With a FAT32 card mounted,
  every deck lives in `/tamagotcho/decks/`; the SRS state stays on LittleFS
  (small, written every 8 answers, safe from a pulled card) and a copy goes
  to `/tamagotcho/progress.bin` at sleep and after a restore.
- **LittleFS decks move to the card by themselves** whenever a card mounts
  (the maintainer's choice over "stay, the portal moves one"): copy, check
  size, SHA-256 and the pack probe, rename over a card copy of the same name
  (the device's own copy wins), then remove the LittleFS file; NVS `pack`
  follows the deck. A full card stops the move; nothing is lost on a failure.
- **FAT32 only**: the framework's FatFs has no exFAT. A card that does not
  mount is reported ("format it as FAT32") and the device carries on with
  LittleFS.
- **Pins in the board layer** (Cardputer ADV: SPI3, 40/39/14/12; the panel is
  on SPI2, see "microSD: as built"), so the
  watch's slot can be added when it is ported.

## 2026-10-24 – microSD: as built

docs/microsd.md §8 describes it; the choices the design left open:

- **The card's heap is about 13 KB, not 6-8.** This framework's FatFs has
  4 KB sector buffers (FF_MAX_SS follows the flash's 4 KB wear-levelling
  sector), one for the volume and one per open file. Two open files (the
  loaded deck and one more) is the least that works, so listings use
  readdir() and stat(): the core's `openNextFile()` opens every file it
  lists. A deck read from the card gets a 512-byte stdio buffer (the core
  gives FAT files 4 KB, since FAT's stat() has no block size): one sector,
  no 4 KB read behind each glyph. The `[sd]` mount line logs the heap.
- **"No card" and "not FAT" told apart** by an `fs::SDFS` subclass that
  mounts the way `SD.begin()` does and reads the card type before
  unmounting: `SD.begin()` is false for both.
- **One deck per file name in normal use.** The deck list shows LittleFS's
  copy when both places have the name; storing a deck removes its copy in the
  other place, the move replaces the card's. Closing "the loaded deck" before
  a replace, and reopening "the same deck" after a rescan, go by file name.
- **The move counts a same-name card copy as room** (it goes first when the
  deck fits only in its place), hashes the source as it reads it and the
  card's temp again from the card, and runs on every mount but the one after
  a read error (nothing can have reached LittleFS meanwhile).
- **A pulled card**: only the card's decks stop at their first failed read
  (each read waits for the SD driver's timeouts without a card); the loop
  then unmounts and mounts the card again. Three failures within a minute
  with the card answering give it up ("not readable"). The deck list and Get
  decks ask a mounted card whether it still answers (a few ms), since no
  deck of it may have been read.
- **The progress copy is written whenever the state is saved for a sleep**,
  the dark panel on USB included, and after a restore.
- **The SD code is in every image** (about 47 KB of flash on the boards
  without a slot): the board answers at run time, as the `m5stack` image
  needs. Static RAM +244 to +268 B.
- **Strings**: Spanish "Mazos a la tarjeta..." for the move ("Pasando los
  mazos a la tarjeta..." takes three label lines in the 127 px portrait);
  "SD" for the pill and in the free-space lines of both languages (the Wi-Fi
  screen has 20 cells next to the QR code). `test_settings` checks them.
- **Sizes** (`TGC_VERSION=v0.0.0-cmp`, `firmware.bin` against `c8d2e0b`):
  cardputer-adv 1,475,824 → 1,522,288 B (+46,464), m5stack 1,534,496 →
  1,582,272 B (+47,776), sticks3 1,528,384 → 1,576,096 B, tdisplay-s3
  1,369,696 → 1,417,408 B; all within the 1,835,008-byte slots (2 MiB on
  the T-Display-S3).

## 2026-10-27 – A card-full notice, and the move retried from the deck list

A card that fills up during the boot move used to stop the move and leave the
"Moving decks to the card..." screen behind; only the serial log said why.
The state is not a download error (nothing is lost; the decks stay on
LittleFS), so it gets a notice rather than an error screen:

- After the move, if a deck did not fit, the boot shows **"Card full"** with
  "N decks stay on the device. Free space and reopen Decks." for 3 s. N is the
  blocked deck and the ones after it, not earlier copy failures.
- The deck list keeps a top line, "Card full: N decks on the device", next to
  its "Card removed"/"Card not readable" lines. Opening the list retries the
  move when the last one stopped for room, so freeing space is enough; no
  reboot or card reinsert. A successful retry clears the line.
- The move still stops at the first deck that does not fit: later decks are
  not tried (the card is full), and the loaded deck is left where it was.
- Checked on a Cardputer ADV (2026-10-27): a 64 MB FAT32 card with 471 KB
  free kept 2 decks then 1 ("2 mazos"/"1 mazo"), showed the boot notice and
  the deck list's line, moved the deck and cleared the line after the fillers
  were deleted and Decks reopened, and an exFAT partition showed "Tarjeta
  ilegible: formatéala en FAT32".

## 2026-11-06 – M5Burner rejected v0.7.0; the merged image boots

M5Stack rejected v0.7.0 with "after multiple tests on actual devices, the
firmware you uploaded failed to boot the device". The release's merged image
does boot; the rejection is not reproducible:

- **Cardputer ADV** (8 MB, no PSRAM): `write_flash --erase-all 0x0
  tamagotcho-m5stack-merged.bin` (v0.7.1) boots, mounts the 29.7 GB FAT32 card
  and opens JLPT N2.
- **Cardputer ADV over M5Launcher, no erase**: the same image boots and
  formats the new LittleFS at `0x390000` (the old data there is not a
  LittleFS).
- **StickS3 over v0.6.0, no erase**: v0.7.1 boots, detects that the new
  spiffs offset has no LittleFS and formats it (first-boot language picker).
- **StickS3 over the new layout, no erase**: v0.7.1 boots; v0.7.0's merged
  image also boots.
- The image itself: the bootloader is byte-identical to v0.6.0's, the
  partition table is the new one, the app region equals the app-only image,
  and `boot_app0.bin` at `0xe000` has the expected seq 1/CRC. Full backups
  were taken before each test and restored afterwards.

So the likely cause is the file attached to the M5Burner version: the entry
needs `tamagotcho-m5stack-merged.bin` at `0x0` (1,647,968 B for v0.7.0,
1,648,672 B for v0.7.1), not `tamagotcho-m5stack.bin` (1,582,432 B /
1,583,136 B), which is an app image for `0x10000`. Check the version's
`binFileName` and size first; if it was the merged image, re-upload it (a
truncated upload is the other possibility). v0.7.1 can be resubmitted with
the merged image; the v0.7.0 attachment explains the rejection. v0.7.1 also
fixes v0.7.0's full-card boot screen, so a reviewer with a full card could
have seen v0.7.0 stay on "Moving decks to the card..." and taken it for a
failed boot.

## 2026-11-06 – v0.7.1 arrives over the air from the published release

The last open OTA check was done on a StickS3 running v0.7.0, with the home
Wi-Fi `Shimokitazawa` saved and the N5 deck open (51 records):

- Settings > Device > Firmware read the published manifest, offered v0.7.1,
  downloaded `tamagotcho-sticks3.bin` (1,577,440 B) into `app1` in 23.2 s over
  HTTPS, and restarted into it.
- The new image booted as `v0.7.1 (sticks3) in app1`, was pending, and marked
  itself valid after 10 s of the loop.
- The time zone, the N5 deck and all 51 records survived. No rollback, no
  settings or deck changes were needed.

This closes the last "only hardware can tell" item of docs/ota.md §7.

## 2026-11-06 – A notice when a newer firmware is found

The badge alone (an amber gear or arrow on the home's Device row, and the
Firmware row's "v0.7.1 available") was too easy to miss; the maintainer asked
for a notification. Released in v0.7.2:

- After the boot deck check, `finishUpdateCheck()` calls
  `firmwareUpdateNotice()`. When no check is due, boot calls it before the
  first question instead; a badge left by Get decks, the portal or the network
  test is announced then.
- The notice is `fwAvailableFmt` ("v0.7.1 available") in the label face and
  `fwUpdateWhere` ("Settings > Device > Firmware") in captions, for 4 s or
  until a press; the press that dismisses it is swallowed. It never interrupts
  a quiz.
- Once per version: NVS `fwnotified` keeps the version announced. The badge
  stays until the device runs it or the offer clears. A new version announces
  again; the same one never twice.
- It reuses `showNotice()` and the rollback notice's wait loop (now
  `waitNotice()`), so no new screen machinery. The native tests still pass and
  `sticks3`/`m5stack` build; the notice itself has not been seen on hardware
  yet.

## 2026-11-06 – A local dist builder and the M5Burner package

The release workflow built `dist/` only in CI. A local `make dist
VERSION=vX.Y.Z` now mirrors it (`tools/release/build_dist.py`): the four
release envs, app-only and merged images, ESP Web Tools manifests,
`boot_app0.bin`, `tamagotcho-firmware.txt` and `SHA256SUMS.txt`.

- It also writes the M5Burner package from the template in `m5burner/`:
  `Tamagotcho-<version>.bin` (the merged `m5stack` image at `0x0`, for the
  Publish dialog), `tamagotcho-<version>.zip` (for the M5Stack-Firmware PR
  route) and the unpacked package with `m5burner.json`, cover, README, licence
  and, when `docs/releases/<version>.md` exists, the version description.
- The merged image is the one M5Burner takes; the app-only image goes at
  `0x10000` and cannot boot from `0x0`. The package script states that.
- `make m5burner VERSION=... MERGED=path` packages an existing merged image
  without rebuilding, for the released assets.
- `dist/` is git-ignored. The M5Burner device names in the template are
  `StickS3` and `Cardputer ADV`, one entry for both.
- Tests (`tools/release/test_build_dist.py`) cover the version normalizer, the
  app-image check and the package layout; CI already runs the `tools/release`
  unittest discovery.

## 2026-11-18 – Spanish example glosses: N4 reviewed

The N4 rows of `data/example_glosses_es.tsv` were reviewed level by level, as
N5 was on 2026-10-23. `sync-glosses --jlpt 4` appended the 268 words the deck
picked; 78 FreeDict suggestions were clearly wrong for the word (手
"manecilla", 会社 "compañía de bomberos", 春 "fuente", 者 "chero", 死亡 "el
arcano de la muerte") and were rewritten, and seven words were skipped as bad
examples: rare readings or surnames (上田, 稲田, 字 あざ, 一朝一夕, 千秋),
the ateji 半田 ("solder") and the rare 大字. The builder then picked the next
candidate (田んぼ, 新田, 今夕, 千秋楽). The table now has 274 N4 rows (267 `ok`,
7 `skip`); three asked readings still have no usable word. The N4 Spanish pack
builds with 297 example words and a gloss for all 297, where before the review
only the 11 words shared with N5 had one. Glosses stay within the table's
24-character budget; the review changed no builder code.

## 2026-11-18 – N2 meanings hand-checked

The N2 changes flagged by `scripts/meaning_order_report.py` were reviewed. Nine
overrides were added for clear errors, each using one of KANJIDIC2's own
meanings: 額 amount / cantidad de dinero (金額, and the forehead; the framed
picture is 額縁), 灯 lamp / lámpara, 泊 alojarse (the intransitive 泊まる;
"hospedar" is transitive), 版 edición (出版, 初版; "impresión" is the printing),
営 negocio (営業, 経営; the camp sense is rare), 貨 dinero (貨幣, 貨物) and 訓
lección (the long 訓読み sense goes second). The rest of the N2 flags are
defensible; 枚's 41-character counter gloss, 宇 "cielo" and 預 "dejar al
cuidado de" are deliberately left. The report now changes 523 English and 702
Spanish first meanings (N5: 14 and 14), with 21 English and 27 Spanish
overrides. N1 remains unchecked. The committed-table test's cap moved from 40
to 60 lines, still for clear errors only.

## 2026-11-18 – The quiz prompt's kanji fades in

Phase 5's kanji fade-in (`docs/ux-refresh.md` §2.6) is built for the quiz
prompt only. A new question's kanji comes in three frames 50 ms apart, its ink
blended from the black prompt at 5/15, 10/15 and 15/15 (`promptFadeInk()` in
`ui/QuizUi.h`, tested in `test_quizui`). Only the prompt box is cleared,
redrawn and pushed, so the header and tiles are untouched. The first frame is
already step 1 (no full-ink flash), the reveal goes straight to full ink, and
any press ends the fade at once before it is handled. The intro and the detail
card keep the stroke-order animation; a fade on top of it would fight it. No
"Animations" setting: the fade is 100 ms and never blocks input. The slides
behind an optional setting remain unbuilt.

## 2026-11-18 – A reader for the quiz trace and a Hard-after recommendation

The "Hard after" default (3 s) has never been calibrated; the roadmap asked
for it from `TGC_QUIZ_LOG` logs, and there were no logs in the repository. A
small stdlib tool, `tools/quiz-log/`, now reads a capture:

- It pairs each `A ... rt=...ms grade=...` line with the preceding `Q ...` line,
  so answers carry their mode (meaning, reading, meaning-to-kanji) and kanji.
- It reports the correct answers' response-time percentiles, the logged
  Good/Hard split, the threshold the device was using (inferred from the
  grades; "unclear" when the capture mixes settings), and what each of the
  device's choices (1.5 s, 3 s, 5 s, off) would have done.
- It recommends the smallest choice at or above the `1 - --target-hard`
  quantile (default 15 % Hard), so the recommendation keeps the Hard share at
  or below the target. `--max-rt` drops interruptions; `--tsv` writes the
  parsed answers.
- Nine stdlib tests cover parsing, percentiles, the threshold inference and
  the report; CI runs them next to the release tools. The tool only
  recommends: the setting stays Settings › Study › Hard after, and a capture
  needs the `sticks3-dev` build and a few days of normal use.

## 2026-11-18 – N1 meanings hand-checked

The 121 N1 entries flagged by the Spanish "to double-check" report were
reviewed. Fifteen overrides were added, all with KANJIDIC2's own meanings:
霞 neblina (the noun; 霞む is the verb), 施 distribuir (not only "dar
limosnas"), 趣 significado ("proceder" is a related form), 慎 prudencia,
坪 unidad de superficie (the two-tatami gloss overflows), 豆 legumbres, 概
aproximadamente (概ね), 脚 pie ("pata" is an animal leg), 甚 tremendamente,
隊 grupo ("partido" is a political party), 椎 roble (the mallet is 槌), 洞
cavidad, 篤 sincero, 票 voto and 繁 exuberante. The rest are defensible and
left as they are (e.g. 堕 "cometer un desliz", 聡 "que aprende rápido", 惨
"desastroso", 密 "en secreto", 廉 "sincero"). The English N1 changes were
reviewed too; the eleven that also moved the English first meaning are all
fine (隔, 驚, 厳, 慎, 酔, 騒, 跳, 劣, 訴, 飽, 履). The report now changes 523
English and 687 Spanish first meanings, with 21 English and 42 Spanish
overrides in 63 lines; the committed-table test's cap moved to 80.

## 2026-11-18 – French and Portuguese decks, and their meaning order

KANJIDIC2 carries 7,643 French and 6,963 Portuguese meanings, so both can join
the published deck set without a new base dictionary. `decks.yml` now defaults
to `es en fr pt` (24 packs from N5 to N1 plus Jōyō). The on-device UI still
falls back to English for a `fr`/`pt` pack (the language picker stays
English/Español), and the intro card's example words have no French/Portuguese
gloss: the pack builder writes no gloss for those languages, and the card
shows the word and reading alone.

- **Meaning order.** The first usage of the GPL FreeDict eng-fra/eng-por
  dictionaries was stopped: their TEI headers and `COPYING` are GPL-2+, which
  cannot be mixed into the CC BY-SA packs. WikDict publishes en-fr/en-pt SQLite
  exports under CC BY-SA 4.0 (release `2_2026-06`); those are pinned in
  `fetch.py` and read from `simple_translation` by
  `load_wikdict_sqlite()`. `load_dictionary()` still reads the Spanish FreeDict
  TEI. The dictionaries are smaller than eng-spa (168,195 and 67,413 rows), so
  fewer glosses match; in the N5-N4-N3 builds the first meaning changes for
  9, 47 and 140 French cards and 11, 46 and 154 Portuguese ones.
- **Overrides.** Eight fr/pt lines cover the same clear errors as Spanish:
  安 pas cher, 計 mesure / medida, 帰 retour à la maison / Retôrno a casa, 私
  je / Eu and 失 perda. All are KANJIDIC2's own meanings; the table stays at
  71 lines.
- **German and Italian** remain unsupported: KANJIDIC2 has no meanings in
  those languages and WikDict only translates English, so there is no base
  list to reorder. They would need a licensed, reviewed meaning table.
- **Checks.** N5, N4 and N3 French/Portuguese packs build and validate; the
  N4 pack is 277,832 B (fr) / 278,012 B (pt), with 297 example words and no
  gloss. The full four-language deck run is a manual `decks.yml` dispatch.

## 2026-11-18 – French and Portuguese on-device UI

The device UI now has French and Portuguese tables (`UiStringsFrPt.cpp`),
alongside English and Spanish. The Language setting offers Auto, English,
Español, Français and Português; Auto follows the pack (`es`/`fr`/`pt`, else
English). The first-boot picker has the same four explicit rows (English
preselected), so a French or Portuguese speaker can choose without a deck.
`uiLangCodeFor()` maps the preference and pack code; NVS values 0-2 keep their
meaning, 3/4 are new. `langRows` grew to five entries and `Choice`'s value
array to five; the first-boot screen asks `uiTableForPref()` for the hint bar
of the highlighted row and titles itself "LANGUAGE / LANGUE".

- The tables keep every format placeholder in the same order, use the
  Portuguese decimal comma and French "j" for days, and avoid characters
  outside the UI font's Latin-1 coverage.
- Four long row values were shortened after a StickS3 screenshot: French
  `Télécharger` -> `Obtenir` (Get decks), `Mettre à jour` -> `Actualiser`
  (Updates) and `désactivé` -> `éteint` (Wi-Fi off), and Portuguese
  `desligado` -> `off` (Wi-Fi off). The rest fits or ellipsises by design.
- The **portal page** is still English/Spanish; a French/Portuguese device
  sees the English page for now (`PortalText` is the next translation).

## 2026-11-18 – French and Portuguese N5 example glosses

The builder now chooses the example-gloss table by deck language
(`paths.EXAMPLE_GLOSSES`: es/fr/pt) and `--glosses` overrides it; the old
`--es-glosses` stays as an alias. `example_words()` reads a table for any of
the three languages (the column keeps its historical name `es`).
`sync-glosses` gained `--lang es|fr|pt`: Spanish drafts still come from
FreeDict eng-spa; French/Portuguese drafts come from WikDict's en-fr/en-pt
SQLite `simple_translation` (`translate_wikdict()`).

The N5 French and Portuguese tables were reviewed from the reviewed Spanish N5
senses, so the three languages teach the same sense: 138 `ok` and 13 `skip`
each, with the same skipped words. The N5 French/Portuguese packs now carry
146 example words, all 146 with a gloss (the Spanish N5 review's 5 readings
with no usable word included). N4-N1 are not in the French/Portuguese tables
yet; their words show the reading alone. The tables are
`data/example_glosses_fr.tsv` and `data/example_glosses_pt.tsv`.

## 2026-11-18 – French and Portuguese N4 example glosses

The N4 French and Portuguese tables follow the reviewed Spanish N4 senses:
267 `ok` and 7 `skip` each, the same seven skipped words (上田, 稲田, 字 あざ,
一朝一夕, 千秋, 半田, 大字). The pack builder picks the N4 tables for the N4
decks, so the N4 French and Portuguese packs now gloss all 297 example words
(the N5 tables' shared words included). N3-N1 and Jōyō remain reading-only:
the Spanish tables for those levels have not been reviewed yet, and the
French/Portuguese tables are derived from the Spanish review.

## 2026-11-18 – v0.8.0

A minor release for the two new UI languages: French and Portuguese on-device
strings and language picker, 24 prebuilt decks, and the reviewed N5/N4
French/Portuguese example glosses. `docs/releases/v0.8.0.md` is the "What's
new"; the decks release is `decks-v3` (rebuilt in place). The flash layout is
unchanged from v0.7.x, so a device on v0.7.2 takes it over the air. M5Burner
still needs the manual v0.8.0 submission with `tamagotcho-latest.bin`
(docs/m5burner.md). N3-N1/Jōyō example glosses are not in this release; the
Spanish tables for those levels must be reviewed first.

## 2026-11-18 – Two release images: `latest` and `<version>-ota`

Every release carries two kinds of image, and only one of each is needed for
the StickS3/Cardputer ADV build:

- **`tamagotcho-latest.bin`** — the merged `m5stack` image at `0x0`. It is
  what M5Burner, M5Launcher and esptool write, and it always has the same
  name, so an entry or a launcher favourite keeps working across versions.
- **`tamagotcho-<version>-ota.bin`** — the app-only `m5stack` image, the row
  `tamagotcho-firmware.txt` names for updates over the air (and the file for
  an app-only USB update with `boot_app0.bin`).

The T-Display-S3 keeps `tamagotcho-tdisplay-s3.bin` and
`tamagotcho-tdisplay-s3-merged.bin`; the StickS3/Cardputer per-board files
went away the same day (next section). The separate M5Burner package
(`Tamagotcho-<version>.bin` plus `tamagotcho-m5burner-<version>.zip`) is gone:
both were copies of the merged image, and the M5Stack-Firmware route was
never used. `paperdiy-reader` follows the same scheme and the reference for
the workflow is its `release-paperdiy.yml`. Rebuilds delete the old assets
before uploading so a release does not keep both schemes.

## 2026-11-18 – Two release builds, with OTA aliases for the old M5 envs

The release now builds only `m5stack` and `tdisplay-s3`. The StickS3 and
Cardputer ADV share the combined image (the one M5Burner already served), so
their six per-board assets (app-only, merged and ESP Web Tools manifest each)
are gone: **9 assets** instead of 15, and two firmware builds instead of four.
`tamagotcho-firmware.txt` keeps a `sticks3` and a `cardputer-adv` row that
name the `m5stack` `*-ota.bin`, with the same size and SHA-256. A device still
on either old build installs the combined image once and then follows the
`m5stack` row, so no one needs a USB reflash. The Cardputer gets the combined
image's octal-PSRAM framework (the PSRAM init fails and the boot goes on, as
with M5Burner) instead of the dedicated no-PSRAM build; the tested heap
margin is in the 2026-10-21 decision above. The local `sticks3-shots` and
`cardputer-adv` environments stay for development and screenshots.

## 2026-11-19 – Upstream dependencies to the latest (Arduino 3)

All components were moved to their current upstream releases in one pass:

- **Firmware.** `espressif32` 6.12.0 -> **8.0.0** (Arduino-ESP32 **3.3.12**,
  IDF 5.5.5, replacing 2.0.17 / IDF 4.4); M5Unified 0.2.26 -> **0.3.0**
  (commit `96576a1`), which brings M5GFX **0.3.0**; LovyanGFX 1.2.33 ->
  **1.3.0**, now pinned exactly instead of `^1.1.16` so a build cannot drift
  into an untested minor; M5PM1 stays 1.0.7 (still the latest).
- **Tooling and data.** PlatformIO Core **6.2.0**, now the CI minimum
  (`>=6.2,<7`): 6.1.19 mis-installs platform 8's new
  `toolchain-xtensa-esp-elf` package; certifi's store **2026.10.23** (the
  eleven embedded roots are byte-identical to 2026.07.22); JmdictFurigana
  **2.3.1+2026-10-25**;
  pack-builder **Pillow 13.0**, **pypdf 7.1**, **fonttools 4.68**,
  **pytest 9.2** (`uv lock --upgrade`); GitHub Actions to `checkout@v7`,
  `setup-python@v7`, `cache@v6`, `setup-uv@v10.3.3`, `upload-artifact@v7`,
  `download-artifact@v8` and the pages actions at v5/v6; the release CLI is
  **esptool 5.6** (the workflow now uses its `merge-bin` / `--flash-*`
  spelling).

Code changes forced by the new APIs:

- **mbedTLS 3** removed the `mbedtls_sha256_*_ret` functions: use
  `mbedtls_sha256_starts/update/finish`, which return `int` as before.
- **SNTP.** `<esp_sntp.h>` and lwIP's `<lwip/apps/sntp.h>` now declare
  `sntp_getoperatingmode()` with different types; include only `esp_sntp.h`
  and use `esp_sntp_enabled()` / `esp_sntp_stop()`.
- **LEDC is addressed by pin in Arduino 3.** `ledcChangeFrequency(7, ...)`
  looked up GPIO7 and silently did nothing; the StickS3 backlight is now
  changed through GPIO38, the pin M5GFX attaches.
- **M5GFX 0.3.0 makes rotation 0 upright on every board.** The Cardputer ADV
  starts in landscape at 0 (it used to be 1); a new
  `board::landscapeRotation()` says which value is landscape on each board
  (1 on StickS3/T-Display-S3, 0 on the Cardputer).
- **PSRAM sprites are pushed asynchronously through DMA.** `Display::present()`
  and `widgets::presentRegion()` call `display.waitDMA()` after `pushSprite()`,
  because the canvas is drawn again on the next frame.
- **`M5.Power.isCharging()` returns `bool`**, not the deprecated
  `is_charging_t`; the two board files use it directly.
- **The TLS `close(0)` workaround is still needed.** Arduino 3.3.12's
  `stop_ssl_socket()` still ends with `memset()`, so `TlsClient` keeps
  guarding the zeroed socket.

Builds pass for `sticks3`, `tdisplay-s3`, `m5stack` and `cardputer-adv`;
native tests pass (304 cases, 1 skipped) and the pack builder passes 259 tests
(Pillow 13 / pypdf 7 included). **Not verified on hardware yet:** rotation and
autodetection on the Cardputer ADV, the 25 kHz backlight change, PSRAM DMA
frames, charging state, Wi-Fi/TLS and OTA rollback under 3.3.12. The combined
image is 1,763,904 bytes (96.1 % of the 1.75 MiB slot, 71,104 B free), up from
1,597,440 bytes (87 %) in v0.8.0; the T-Display-S3 is 1,569,904 bytes (74.9 %,
527,248 B free). The combined slot is now tight: the next features need either
size work (`-flto`, trimming M5GFX) or a partition rethink.

## 2026-11-19 – Hardware checks after the Arduino 3 move

The pre-release builds were tried on three boards with the `-shots` remote
(`tools/screenshots/remote.py`), so the screens below are the app's back
buffer, not a camera:

- **StickS3, combined `m5stack-shots` image** (the same image the release
  uses): detected as `board: StickS3 (M5 image)`, PM1 initialised and its
  button configured. Joined "Shimokitazawa" through the strongest AP in 11 s
  (-32 dBm), synced NTP, anchored the day (2026-11-19, UTC+1), read the
  catalog over TLS (HTTP 200, 24 decks) and downloaded `n5-en.tgc` (124,456 B
  in 5.9 s) with a good SHA into LittleFS. Quiz, grading, detail card,
  next-card, settings, portal QR, Get decks and manual portrait/landscape
  switching all render correctly; the SRS survived a reboot (`records 4, due
  3, new 75`).
- **Cardputer ADV, `cardputer-adv-shots`**: detected as the ADV (TCA8418
  ready, no board warning), landscape 240x135 with M5GFX 0.3.0's rotation 0,
  keyboard arrows / Enter / Tab / Esc working, and the microSD mounted
  (29.7 GB FAT32) with an existing N2-Spanish pack loaded streamed from it.
- **T-Display-S3, `tdisplay-s3-shots`**: LovyanGFX 1.3.0 rendered both
  320x170 and 170x320 after a settings rotation; joined the same AP (8.5 s,
  -47 dBm), synced NTP, read the catalog over TLS (24 decks) and ran an OTA
  from the local HTTP manifest: v0.9.0 was downloaded, installed in app1,
  booted, marked valid and kept settings, decks and SRS. (The test device was
  restored from its full-flash backup afterwards.)

The **old Arduino 2 bootloader** was tested on all three boards with a local
manifest and a real v0.9.0 image:

- **StickS3 and Cardputer ADV**: flashed the v0.8.0 release (IDF 4.4.7,
  bootloader `load:0x3fce3808`), OTA to v0.9.0 into the free slot, boot and
  mark-valid, with NVS, deck and SRS preserved. The Cardputer's v0.8.0 app
  drew 135x240 portrait (old M5GFX); the v0.9.0 image that replaced it is
  240x135 landscape, confirming the rotation fix on the real panel.
- **T-Display-S3**: its original v9.9.12 was also built on IDF 4.4.7; OTA to
  v0.9.0 booted and marked valid.

Each device was restored from its full-flash backup afterwards and the
digest was checked. Still to check: a physical look at the panels (the remote
reads the back buffer, so it cannot prove the DMA push), the PM1
click-to-sleep/wake and the charging state. The Cardputer had no Tamagotcho
Wi-Fi credentials when first tested, but the v0.8.0 image joined the copied
home network and completed the OTA.

## 2026-11-30 – Upstream dependencies: the November refresh

The 2026-11-19 list was checked again against every upstream; what moved:

- **Firmware.** M5Unified 0.3.0 -> **0.3.1** (commit `fb20bf9`) and M5GFX
  0.3.0 -> **0.3.1** (commit `504242a`); LovyanGFX 1.3.0 -> **1.3.1**. M5GFX
  is now pinned in `platformio.ini` as well: M5Unified only asks for
  `M5GFX >= <its version>`, so the registry chose the M5GFX a build got. The
  registry still serves 0.3.0, so M5Unified 0.3.1 could not resolve without
  the git pin, and a clean build of the old pins would get whatever the
  registry publishes next. 0.3.1 splits one StickS3 fix across both libraries
  (M5GFX #449 + M5Unified #453), so the two must move together. What matters
  here:
  - StickS3: the start-up cleared half of gpio1's function in the M5PM1 GPIO
    function register (`0x16`) instead of gpio2's (LCD power) and gpio3's
    (speaker amplifier). The app only writes the PM1 button registers, so it
    is not affected either way.
  - ESP32-S3 I2C: the input filter now has a threshold (1/16 of the bit
    period; 400 kHz runs at about 418 kHz instead of 435 kHz). This is the
    bus of the PM1, the BMI270 and the Cardputer's TCA8418.
  - ESP32-S3 SPI without DMA: 32-bit register stores and loads (24-bit colour
    writes, `readPixels()`). The app pushes 16-bit sprites through DMA.
  - Cardputer ADV: GPIO46 (microphone data) is released after detection. The
    app does not use the microphone.
- **Tooling.** `setup-uv` **v10.4.0**; the release job's esptool floor is
  **5.7** (stub flasher 2.0.0; `merge-bin` unchanged); ESP Web Tools
  **10.5.2** on the install page (the WebUSB code and the dialogs are now
  lazy-loaded chunks; unpkg's `?module` URL serves the entry and its chunks);
  pack builder **pypdf 7.2**, **fonttools 4.69** (`uv lock --upgrade`; Pillow
  13.0 and pytest 9.2 are still the latest).
- **Data.** certifi **2026.11.20**: it drops Buypass Class 2/3, QuoVadis Root
  CA 1 G3/3 G3 and Certigna Root CA, none of them among the eleven; the eleven
  blocks are byte-identical, so `RootCerts.h` only changes its comment.
  JmdictFurigana **2.3.1+2026-11-25** (237,062 lines, from 236,694). WikDict
  **2_2026-11** (en-fr 171,847 `simple_translation` rows, from 168,195; en-pt
  68,427, from 67,413).

**WikDict's effect on the fr/pt decks.** Against `2_2026-06`, the first
French meaning changes for 0/0/5/3/12 kanji (N5/N4/N3/N2/N1) and the first
Portuguese one for 0/0/2/4/7. One was a clear N5 error: 行 put "voyage"
before "aller" (it matched "journey" first). It gets an override, and so does
行 in Portuguese, which already put "viagem" first with `2_2026-06`. Both
restore KANJIDIC2's own first meaning (aller, ir). The others are
defensible and stay (fr 参 visiter, 迷 être perplexe, 株 souche; pt 遊 jogar,
婆 avó). The published `decks-v3` packs are unchanged until `decks.yml`
runs again.

**Already the latest, not moved:** platform `espressif32` 8.0.0
(Arduino-ESP32 3.3.12, IDF 5.5.5), M5PM1 1.0.7, M5Cardputer (the keyboard
remap in `ui/KeyInput.h`: no change since `f1392858`), PlatformIO Core
6.2.0, KanjiVG r20260714, Noto Sans CJK 2.004, FreeDict eng-spa 2025.11.23,
wordfreq v3.2, and the GitHub Actions majors. Arduino-ESP32 **3.3.13**
(2026-11-17) and **4.0.0** (2026-11-19) are out, but no platform release
carries them. The platform's `master` already has Arduino 4.0 and IDF 6.1.1,
so the next refresh is a major move like 2026-11-19's, once platform 9 is
published. OMW v2.0 (February) is also left out: only the research script
`example_words_alternatives.py` reads OMW, SHA-pinned at v1.4, and no pack
contains it.

Builds pass for `sticks3`, `m5stack`, `cardputer-adv`, `tdisplay-s3` and
the `-shots`/`-batt` variants CI builds. Native tests pass (304 cases, 1
skipped), the pack builder passes 259 tests and `tools/release` 30. The
combined image is 1,767,040 bytes (96.3 % of the 1.75 MiB slot, 67,968 B
free), up 3,136 B; the T-Display-S3 image is 1,569,872 bytes. **Not
verified on hardware yet.**

## 2026-12-10 – Upstream dependencies: Arduino 4 and the December refresh

The 2026-11-30 refresh was not merged yet when the list was checked again,
and platform `espressif32` **9.0.0** had come out the same day. This pass
builds on it (both go to `main` together) and moves:

- **Firmware.** `espressif32` 8.0.0 -> **9.0.0**: Arduino-ESP32 **4.0.0**
  on IDF **6.1.1** (from 3.3.12 / IDF 5.5.5), GCC **15.2**. M5Unified/M5GFX
  0.3.1, LovyanGFX 1.3.1 and M5PM1 1.0.7 are still the latest releases and
  build unchanged (their `develop` branches only add DSI and picolibc work
  since). Code changes forced by the new core:
  - **mbedTLS 4 makes PSA the public crypto API** and drops
    `mbedtls_sha256_*`. `platform/Sha256.h` is a small class over
    `psa_hash_*` (still on the S3's SHA accelerator) and serves the
    download check (`NetFetch`), the installed-deck digest (`PackHash`) and
    the card copy (`Storage::copyFile`). IDF initialises PSA at boot; the
    class calls the idempotent `psa_crypto_init()` anyway. A failed step
    makes `finish()` fail, so a download is never compared against an
    unwritten digest.
  - `esp_rtc_get_time_us()` moved to `<esp_rtc_time.h>` (the Cardputer file
    included the old private `soc/esp32s3/rtc.h`).
  - Checked and unchanged: `initArduino()`'s `verifyRollbackLater()` hook,
    LEDC addressed by pin, FatFs without exFAT (`FF_FS_EXFAT 0`, LFN 255),
    the bootloader's `APP_ROLLBACK_ENABLE` and
    `SKIP_VALIDATE_IN_DEEP_SLEEP`, `boot_app0.bin`'s path, and newlib as the
    C library. **The TLS `close(0)` workaround is still needed**: 4.0's
    `stop_ssl_socket()` still ends with `memset()`. TLS stays 1.2-only in
    the precompiled libs; mbedTLS 4 drops the finite-field DHE and RSA key
    exchanges, which GitHub's servers do not need (ECDHE).
- **`-DCORE_DEBUG_LEVEL=1` is gone from `platformio.ini`.** The framework's
  builder always defines `CORE_DEBUG_LEVEL=0` after the env's flags, so ours
  never took effect (platform 8 did the same) and only printed a
  "redefined" warning per file, 1,250 in a CI run. The image is the same
  size without it.
- **Tooling.** `setup-uv` **v10.4.2** (v10.4.1 refreshes uv checksums,
  v10.4.2 fixes the Astral-mirror opt-out we do not use); pack builder
  **pypdf 7.3.1** (the Jōyō table parses identically: 2,136 kanji, 4,388
  readings); `uv lock --upgrade` moved nothing else.
- **Data.** FreeDict eng-spa **2026.12.07** (from 2025.11.23): 63,012
  English keys and 138,983 translations after normalisation (from 58,867 and
  125,846). Its TEI header now says **CC BY-SA 4.0** (the release before
  said 3.0); packs were CC BY-SA 4.0 already, and `Credits.h` still says
  "3.0/4.0", which covers both.

**FreeDict's effect on the Spanish decks.** Against 2025.11.23, the first
Spanish meaning changes for 2/5/21/16/68 kanji (N5-N1, 110 of the Jōyō). The
new release adds translations, so ties break differently, and it drops some
for common glosses ("frontera" for boundary, "norma" for standard, "celebrar"
for hold, "detener" for apprehend, "guiar" for conduct, "anochecer" for
evening). Ten overrides keep the published first meaning where the new one
is a narrow or wrong sense or a typo: 界 frontera (not borde), 居 existir
(not vivir con), 暮 anochecer (not finalizar), 規 norma (not compás), 児
recién nacido (not cría), 導 guiar (not conductor), 催 celebrar, 累 apilar
(not compromiso), 逮 detener (not perseguir) and 妥 amable (KANJIDIC2's
"pacifico" lacks its accent). The rest are defensible and stay (天 cielo, 話
charla, 問 pregunta, 帰 regreso, 株 acciones de bolsa...); docs/meaning-order.md
lists them. The override table has 83 lines (the test's cap went from 80 to
100). The reviewed example-gloss tables do not change (`sync-glosses` would
append no row for N5/N4). The published `decks-v3` packs keep the old order
until `decks.yml` runs again.

**Already the latest, not moved:** M5Unified/M5GFX 0.3.1, LovyanGFX 1.3.1,
M5PM1 1.0.7, M5Cardputer 1.2.0, PlatformIO Core 6.2.0, esptool 5.7.0, ESP
Web Tools 10.5.2, certifi 2026.11.20, JmdictFurigana 2.3.1+2026-11-25,
WikDict 2_2026-11, KanjiVG r20260714, Noto Sans CJK 2.004, wordfreq v3.2,
Pillow 13.0, fonttools 4.69.1, pytest 9.2 and the GitHub Actions majors.

**The m5stack image no longer fit its slot.** Arduino 4 makes the app image
about 69 KB larger (the m5stack image 1,767,104 -> 1,835,808 B, 800 B over the
1,835,008 B slot): the code in flash grows by 74 KB, mostly the new crypto
library (TF-PSA, about 24 KB more than mbedcrypto) and the Wi-Fi stack
(net80211 and wpa_supplicant, about 27 KB), all precompiled. PlatformIO's
"Flash used" line stopped matching the image with platform 9 (it printed
1,777,875 B, 96.9 %, for the 1,835,808 B image), so only the release's slot
check (`tools/release/firmware_manifest.py`, also run by `build_dist.py`)
caught it; CI builds do not run it. Two fixes were tried:

- **LTO** does not link as the build stands: PlatformIO archives with plain
  `ar` (the linker then needs the LTO plugin for the framework's own
  archive) and the core's `--wrap` symbols go missing. Dropped.
- **`-fno-exceptions` for `src/`** (in each board env's `build_src_flags`,
  so the framework and the libraries keep `-fexceptions`). The app never
  catches: an exception could only reach `terminate()` and a reset, the
  same end a failed throwing allocation still has, and the allocations
  that matter use `new (std::nothrow)`. Without the unwind tables and
  landing pads the m5stack image is **1,787,200 B (97.4 %, 47,808 B
  free)**.

All ten environments build (the nine CI/release ones plus `sticks3-dev`);
native tests pass (304 cases, 1 skipped), the pack builder passes 259 tests,
`tools/release` 30 and `tools/quiz-log` 9, and `build_dist.py --version
v0.10.0` produces the full release set. App image sizes (the `.bin`, as the
slot check measures it):

| Image | 2026-11-30 | Arduino 4 | + `-fno-exceptions` | Slot use |
|---|---:|---:|---:|---|
| `m5stack` (StickS3 + Cardputer ADV) | 1,767,104 | 1,835,808 | 1,787,200 | 97.4 % of 1.75 MiB, 47,808 B free |
| `tdisplay-s3` | 1,569,872 | 1,637,712 | 1,590,816 | 75.9 % of 2 MiB |

The combined slot has less room than before (67,968 B free on 2026-11-30):
the next features still need size work (the portal's HTML is the largest
block of our own) or a partition rethink.

**Hardware checks (StickS3, 2026-12-10).** The `m5stack-shots` build of
this branch boots (PM1, board detection, the LittleFS deck, the SRS; 274 KB
of internal heap free, 5 KB more than before), runs the quiz and the menus,
scans and opens the setup AP, joins the home network, reads the catalog over
TLS (24 decks), downloads `n4-es` (279,756 B) through the PSA SHA-256 check
and answers on `tamagotcho.local`. OTA was run from a manifest served by the
computer (the portal's `fwurl` override), installing a v0.10.1 test image
into app1 in about 15 s each time:

- from the new image, under the IDF 6.1.1 bootloader;
- from a `v0.9.0` build under v0.9.0's bootloader (IDF 5.5, byte-identical
  to the release's);
- from a `v0.8.0` build under v0.8.0's bootloader (IDF 4.4).

Each booted, was marked valid after its 10 s and kept settings, decks and
progress across a reset. A reset two seconds after one first boot, before
the mark, sent the device back to the previous slot and the image was
remembered as rolled back, as designed.

**Cardputer ADV, the same day**, with the combined `m5stack-shots` image after
a full-flash backup (it ran Meshtastic; restored afterwards): the PSRAM
probe fails and the boot goes on, as before; TCA8418 ready, the 29.7 GB card
mounted and the N2-Spanish deck streamed from it with 200 KB of internal
heap free. Without PSRAM, mbedTLS 4 still reads the catalog over TLS and
downloads `n1-es` (2,088,096 B, about 23 s) and `n2-es` (the loaded deck,
replaced and reopened) onto the card through the PSA hash. OTA v0.10.1 ->
v0.10.2 took 20 s and was marked valid. Deep sleep and a key wake worked
("woke after 931 s", the time it slept, so `esp_rtc_get_time_us()` holds
across it). Still to check by hand: the StickS3's PM1 click, backlight and
panel, and real Cardputer keypresses; the T-Display-S3 was not connected,
so its Arduino 4 image is released untested on a board (it has the same
rollback protection).

## 2026-12-11 – Adversarial review: the first fixes

An adversarial review of the whole repository (firmware, pack builder,
workflows) listed 54 findings. These fixes come from it, one branch each,
merged on `integration/review-2026-12-11`; the ones waiting for a product
decision are listed at the end.

- **Progress never loads empty while a good copy exists.**
  `SrsStore::begin()` loads `srs.bak` when `srs.bin` is missing *or fails
  its checks* (CRC, size, order), not only when it cannot be read. A save
  after a backup load removes the damaged `srs.bin` instead of renaming it
  over the good backup, and the boot writes the loaded state back at once,
  so `GET /progress` and the card's copy serve a good file (docs/srs.md §4).
- **Saves are refused, never faked.** Every flush point goes through
  `app/SrsSave`'s `saveProgress()`: a failed write keeps the answers
  pending and the loop retries after 120 s. A flush point writes only when
  an answer is pending or the file on disk is the store's own (it loaded,
  or a save succeeded since), so a setting changed on a damaged or
  newer-version file stays in memory. The microSD card's
  `/tamagotcho/progress.bin` follows the same trust rule. A persistent
  failure is only logged (an on-screen notice would need four new strings).
- **Deleting a deck forgets nothing when another deck cannot be read** (or
  the card is Removed or Unreadable): the file is still deleted. **A second
  restore in one boot keeps the first safety copy**
  (`srs.before-restore.bin`); what it displaces waits in
  `srs.undo-restore.bin` until the new state has loaded.
- **The session.** When the 200-item queue runs out with cards still due,
  the queue is rebuilt once (no extra new cards); Done shows only if it is
  empty too. "Hard after: Off" (`slow_ms` 0xFFFF, `kSlowMsOff`) really
  turns Hard off. One answer adds at most 60 s to the time on questions. A
  card that cannot be asked in any mode gets no intro. The queue remembers
  its build day and is rebuilt when the day rolls over while the device is
  awake.
- **Device.** The idle timer restarts when a blocking network step ends and
  when the boot hands over its first screen. `powerTick()` takes the loop
  turn's start time, which such a step leaves behind its own timestamp:
  a timestamp later than "now" counts as no idle time. (Without that, on
  the StickS3 the Get decks list went dark and dropped the radio right after
  every catalog read: `now - gLastInputAt` wrapped.) The erase-filesystem prompt
  needs the button seen up before a hold counts. An NVS brightness outside
  the picker's levels falls back to the default. The critical-battery wake
  keeps the UI language (a `UiLang` index in RTC memory). The Cardputer's
  key queue always delivers its all-keys-up marker on overflow. The intro
  guard uses signed time differences.
- **Deck names compare without regard to ASCII case** everywhere
  (`storage::deckNameEquals()`): FAT ignores case, so `N5-en.tgc` and
  `n5-en.tgc` are one file on the card; a catalog listing both keeps the
  first. A deck that fails to open while none is open returns to the deck
  list with "Cannot open the deck" instead of a stale quiz.
- **Firmware versions have no leading zeros** (`v0.08.0` refuses the
  manifest), and the rolled-back version is compared as a version, so no
  spelling of it is offered again.
- **Packs: limits for hostile input** (docs/pack-format.md, spec first,
  builder fails loudly on each): glyphs at most twice their set's px; a
  glyph with pixels has `data_off >= glyph_data_off` in both encodings;
  `stroke_count <= 255`; stroke blocks in card order and not overlapping
  (each is read once at open); pool strings at most 1024 bytes (a streamed
  reader cuts longer ones on a UTF-8 boundary); overlong UTF-8 decodes to
  U+FFFD. All 24 `decks-v3` packs open under the new rules. With PSRAM the
  glyph table keeps every glyph up to 2 MB (a whole Jōyō deck is 1.5 MB),
  then empties and fills again; the 96-slot LRU stays for boards without
  PSRAM, whose quiz screen it already fits.
- **Pack builder.** Example-word `skip` rows apply to every deck language,
  English included. `build_time` comes from `SOURCE_DATE_EPOCH`; `decks.yml`
  sets it to the last commit touching `tools/pack-builder`, so a rerun after
  unrelated commits gives byte-identical decks and devices are not offered
  every deck as an update (the first run after this change still changes
  them all). A `jlpt_new` outside 1..5 fails the build. `--option-px 0`
  builds a pack without set 3. `--meaning-order --lang en` no longer fails
  on a kanji without an English meaning.
- **Release workflow.** A manual run is a dry run unless its `publish`
  input is on; the manifest and app slot check run either way (their own
  job). An existing tag is built from `refs/tags/<tag>`, a new one is
  created at the run's commit (`--target`), and runs are serialised per
  tag. The install-page workflow accepts only `vX.Y.Z`, passes it to shell
  steps through `env:`, and `render.py` HTML-escapes it.
- **NetFetch reads the response head itself.** HTTPClient restarted its
  timeout on every header line, read lines without a bound and followed
  redirects inside `GET()`, so no deadline could reach them. Now connect,
  redirects and head share one 30 s budget, the head is capped at 16 KB and
  the lines the client reads (status, Content-Length, Location,
  Transfer-Encoding) at 4 KB each; any other header is skipped whatever its
  length. (The first version capped every line at 1 KB and the head at 8 KB:
  on the StickS3 every GitHub request failed, since GitHub's redirect carries
  a 4,204-byte Content-Security-Policy line and a 920-byte signed Location,
  5,738 bytes in all; a native test keeps that shape.) At most five
  same-scheme redirects are followed
  (relative `Location` paths are refused; GitHub's are absolute), chunked
  bodies are refused (`BadResponse`), and the caller's cancel is polled
  during the head too. The pure parts (URL, redirects, head, request text)
  are `src/net/HttpHead`, with native tests. An unsized catalog or manifest
  counts as complete only when it ends with LF: on this client a clean close
  cannot be told from a dropped link. A text body is only grown after the
  largest free block allows it (`NoMemory`, not an abort). The boot-time
  update check records its day before reading, so a hang cannot repeat on
  every boot.
- **One replace operation, `storage::replaceFile()`**, for downloads, the
  card's progress copy and deck moves. LittleFS renames over the
  destination; on the card (FAT) the destination first moves to a hidden
  `.<name>.old`, which the next mount restores (destination missing) or
  deletes. `copyFile()` and downloads check the written size after close,
  so a flush that failed on a full card is not taken for a copy. The portal's
  upload uses it too.
- **The portal answers only its own names, and only its own page may
  post.** A request whose Host is not `192.168.4.1` (setup) or the station
  IP or `tamagotcho.local` (home) gets 403, so DNS rebinding cannot read
  `/progress` or `/api/stats`. A POST's `Origin` (else its `Referer`) must
  be the page's own; `null` is refused; a request with neither (curl) is
  allowed. No token: the page has no login to bind one to. The rules are
  `portal/PortalGuard`, with native tests; the guard runs as WebServer
  middleware and again inside the upload callbacks, because the core parses
  a body before the middleware runs.
- **A refused upload ends its connection, and a body has a wall-clock
  budget**: 120 s, and at least 8 KB/s after a 10 s grace (a 5 MB pack needs
  about 40 KB/s). An `esp_timer` shuts the socket down when it runs out,
  since a trickled body never reaches a callback; it holds a mutex across
  `shutdown()` and is disarmed after every `handleClient()`, so it can never
  touch a descriptor lwIP has reused. Trickled bodies on the other POST
  routes are still bounded only per read (the core parses them before any
  hook).
- **One safe deck file name for every writer**
  (`storage::deckFileNameIsSafe()`, no leading dot): an upload named
  `.a.tgc` used to be stored, reported, and listed or deleted nowhere. The
  URL download's URL is parsed in pure code (`parsePortalUrl`: no byte at
  or below 0x20, no userinfo, plain `http://`), so a decoded CR/LF cannot
  reach the request line. `POST /upload` with no file part answers "no file
  was sent" instead of the previous upload's result.
- **Home Wi-Fi credentials are checked as a pair before either key is
  written** (SSID 1..32 bytes, no control byte or NUL), and a failed
  password write restores the saved SSID: NVS stores a string up to its
  first NUL, so `ssid=Evil%00x` used to save "Evil" with the old password.

Waiting for a decision (not changed): how far a clock sync may move the SRS
day; a password on the setup AP; the `/fwurl` manifest override; pinning
actions and data sources by hash; certificate validity dates; sleep time
across a reset during deep sleep (the RTC counter survives a USB-JTAG
reset).
