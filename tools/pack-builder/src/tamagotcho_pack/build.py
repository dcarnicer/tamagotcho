"""Orchestration: cards + font -> pack bytes."""

from __future__ import annotations

import sys
from pathlib import Path

from .distractors import meaning_distractors, reading_distractors, square_vector
from .glyphs import SET_LARGE, SET_OPTION, SET_SMALL, SET_TEXT, FontRenderer, Glyph
from .kanjidic import Card
from .kanjivg import KanjiVGDir, KanjiVGZip, default_source, masks_for
from .pack import card_strings, on_hiragana, write_pack
from .words import ExampleWord


def default_deck_name(jlpt: set[int], grades: set[int], joyo: bool = False) -> str:
    """The deck name for the pack header. Always ASCII: the device draws the
    header in its built-in GLCD font, which has no "ō" (so "Joyo", not "Jōyō")."""
    parts = []
    if jlpt:
        parts.append("JLPT " + "+".join(f"N{n}" for n in sorted(jlpt, reverse=True)))
    if joyo:
        parts.append("Joyo" if jlpt else "Joyo kanji")
    elif grades:
        parts.append("Grade " + "+".join(str(g) for g in sorted(grades)))
    return " ".join(parts) or "Kanji"


def default_deck_name_from_file(path: str | Path) -> str:
    """The `--kanji-file` deck name: its stem, safe for the header and catalog.

    The device draws the name in its ASCII font and the catalog refuses control
    characters (and titles over 64 bytes), so other characters become spaces,
    whitespace is collapsed, the result is capped at 64 bytes and an empty stem
    falls back to "Kanji"."""
    stem = Path(path).stem
    ascii_stem = "".join(ch if 0x20 <= ord(ch) <= 0x7E else " " for ch in stem)
    name = " ".join(ascii_stem.split())[:64].strip()
    return name or "Kanji"


def build_pack(
    cards: list[Card],
    font_path: str | Path,
    lang: str,
    deck_name: str,
    large_px: int = 96,
    small_px: int = 40,
    text_px: int = 18,
    option_px: int = 20,
    build_time: int | None = None,
    strokes: bool = False,
    strokes_px: int | None = None,
    kanjivg: KanjiVGDir | KanjiVGZip | None = None,
    words: list[list[ExampleWord]] | None = None,
) -> bytes:
    """The pack: v2, or v3 with `words` (aligned with `cards`: each card's
    example words, words.example_words). A word the font cannot draw is left
    out, a gloss it cannot draw is left empty (each with a warning)."""
    # The stroke masks store per-stroke placement as i8, so they only work up to
    # a 128 px em square (docs/pack-format.md "Limits"). Fail before rendering the
    # font or downloading KanjiVG.
    if strokes and large_px > 128:
        raise ValueError(f"large_px ({large_px}) > 128 cannot be used with --strokes: "
                         "stroke x_off/y_off are signed bytes (max 127)")
    font = FontRenderer(font_path)
    if words is not None and len(words) != len(cards):
        raise ValueError("words must be index-aligned with cards")
    kept = []
    kept_words = []
    for i, c in enumerate(cards):
        if font.has(c.codepoint):
            kept.append(c)
            if words is not None:
                kept_words.append(words[i])
        else:
            print(f"warning: font lacks U+{c.codepoint:04X} {c.char}; card dropped", file=sys.stderr)
    cards = kept
    if words is not None:
        words = _drawable_words(kept_words, font)

    # Kanji glyphs first: the meaning distractors are picked from how similar
    # the glyphs look, so we need the bitmaps before choosing them.
    large = [font.kanji_glyph(c.codepoint, large_px, SET_LARGE) for c in cards]
    small = [font.kanji_glyph(c.codepoint, small_px, SET_SMALL) for c in cards]
    visual = [square_vector(g, small_px) for g in small]
    for c, d in zip(cards, meaning_distractors(cards, visual)):
        c.distractors = d
    for c, d in zip(cards, reading_distractors(cards)):
        c.distractors_reading = d

    glyphs: list[Glyph] = large + small

    # Sets 2 and 3 hold every on'yomi in hiragana as well: the device can
    # write on'yomi that way (docs/pack-format.md).
    text_cps = set(range(0x20, 0x7F))
    for s in [deck_name] + [x for c in cards for x in card_strings(c)]:
        text_cps.update(ord(ch) for ch in s)
    for c in cards:
        text_cps.update(ord(ch) for ch in on_hiragana(card_strings(c)[1]))
    # v3: the example words' kanji, kana and gloss letters too (docs/pack-format.md).
    for ws in words or []:
        for w in ws:
            text_cps.update(ord(ch) for ch in w.text + w.reading + w.gloss)
    for cp in sorted(text_cps):
        if not font.has(cp):
            raise ValueError(f"font lacks text glyph U+{cp:04X} {chr(cp)!r}")
        glyphs.append(font.text_glyph(cp, text_px, SET_TEXT))
    line_h, ascent = font.text_metrics(text_px)

    # Set 3: the same readings rendered larger, for legible kana in answers.
    # option_px 0 omits the set (docs/pack-format.md): no glyphs, and the
    # set-3 line metrics stay 0.
    option_line_h, option_ascent = 0, 0
    if option_px:
        option_cps: set[int] = set()
        for c in cards:
            _, o, k = card_strings(c)
            option_cps.update(ord(ch) for ch in o + on_hiragana(o) + k)
        for cp in sorted(option_cps):
            if not font.has(cp):
                raise ValueError(f"font lacks option glyph U+{cp:04X} {chr(cp)!r}")
            glyphs.append(font.text_glyph(cp, option_px, SET_OPTION))
        option_line_h, option_ascent = font.text_metrics(option_px)

    # Optional stroke order from KanjiVG. Masks are drawn in the same em square
    # as the set-0 glyphs, so strokes_px must equal large_px (docs/pack-format.md).
    px = strokes_px or large_px
    if strokes and px != large_px:
        raise ValueError(f"strokes_px ({px}) must equal large_px ({large_px}): "
                         "the masks share the em square the glyphs use")
    card_strokes = None
    if strokes:
        src = kanjivg
        own = kanjivg is None
        if src is None:
            src = default_source()
        try:
            card_strokes = [masks_for(c.codepoint, px, src) for c in cards]
        finally:
            if own:
                src.close()
        no_strokes = sum(1 for s in card_strokes if not s)
        if no_strokes:
            print(f"warning: no KanjiVG strokes for {no_strokes}/{len(cards)} cards",
                  file=sys.stderr)

    return write_pack(
        cards, glyphs, deck_name, lang, large_px, small_px, text_px, line_h, ascent,
        option_px, option_line_h, option_ascent, build_time,
        strokes=card_strokes, strokes_px=px, words=words,
    )


def _drawable_words(words: list[list[ExampleWord]], font: FontRenderer
                    ) -> list[list[ExampleWord]]:
    """The words the font can draw: a word or reading with a character the font
    lacks is left out, a gloss with one is emptied (warnings, not errors: the
    words are an extra, and a card stays usable without them)."""
    out = []
    dropped: list[str] = []
    emptied: list[str] = []
    for ws in words:
        row = []
        for w in ws:
            if not all(font.has(ord(ch)) for ch in w.text + w.reading):
                dropped.append(w.text)
                continue
            if w.gloss and not all(font.has(ord(ch)) for ch in w.gloss):
                emptied.append(w.text)
                w = ExampleWord(w.kind, w.text, w.reading, "", w.span)
            row.append(w)
        out.append(row)
    if dropped:
        print(f"warning: font cannot draw {len(dropped)} example word(s), left out: "
              + " ".join(dropped[:20]), file=sys.stderr)
    if emptied:
        print(f"warning: font cannot draw the gloss of {len(emptied)} example word(s), left "
              "without one: " + " ".join(emptied[:20]), file=sys.stderr)
    return out
