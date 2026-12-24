#!/usr/bin/env python3
"""Generate main/mbox_songs.c from the compact score text below.

The score text uses one token per melody note: ``<midi>:<ticks>`` (``R:<ticks>``
for a rest), optionally followed by ``+b1.b2.b3`` for simultaneous bass/chord
MIDI notes (e.g. ``67:24+60.67``).  Melody notes are written in their familiar
low octave and transposed up one octave (MELODY_TRANSPOSE = 12) so the whole
library sits in a music-box register; chord notes are written at sounding pitch.
The tick unit is 1/64 of a whole note, so a quarter note is 16 ticks and every
duration in these public-domain tunes (including dotted notes) is an exact
integer.

Silent Night is aligned to window-of-winter-snow:
  * melody pitches/durations and the final rest match its track exactly,
  * tempo 120 bpm gives 8 ticks = 0.25 s, matching its 0.25 s step unit,
  * chords (3 bass notes max) are copied from its accompaniment,
  * bass timbre/decay and the natural-tail pause behaviour are mirrored in
    mbox_synth.c / mbox_player.c.

Run from the repository root::

    python3 tools/gen_mbox_songs.py

Sources:
  * Silent Night - melody G-A-G-E, 3/4 dotted rhythms, aligned with
    window-of-winter-snow's score and chord accompaniment; crosschecked with
    abcnotation (thesession.org setting 52663) and Trebly's public-domain sheet.
  * Deck the Halls - traditional Welsh melody; full 16-bar AABA form, in C,
    checked against Paul Hardy's D-major ABC setting (A3 G F2 E2 / E3 F G2 E2)
    transposed down 2.
  * O Christmas Tree (O Tannenbaum) - traditional; complete AABA setting,
    checked against John Chambers' abc setting (OTannenbaum_G) transposed
    down a fifth to C.  The A section repeats, and the B section begins with
    the written eighth-rest + D pickup.
  * We Wish You a Merry Christmas - English traditional; complete 16-bar
    3/4 setting checked against the Milwaukee Irish Fest ABC setting
    transposed down a fifth to C (single opening D pickup, no extra repeat of
    the first four bars, and the written closing G-half + D-quarter bar).
  * Ode to Joy - note/duration table from
    github.com/robsoncouto/arduino-songs (public-domain melodies).
  * Twinkle Twinkle Little Star - traditional (Ah! vous dirai-je, maman).
"""

from pathlib import Path

MBOX_TICKS_PER_BEAT = 16

SONGS = [
    (
        "Silent Night",
        120,
        """
        67:24+60.67 69:8 67:16+64 64:48+60.67 67:24+60.67 69:8 67:16+64 64:48+60.67
        74:32+59.67 74:16+65 71:48+55.62.65 72:32+60.67 72:16+64 67:48+60.64 69:32+57.65 69:16+60
        72:24+57.65 71:8 69:16+60 67:24+60.67 69:8 67:16+64 64:48+60.67 69:32+57.65
        69:16+60 72:24+57.65 71:8 69:16+60 67:24+60.67 69:8 67:16+64 64:48+60.67
        74:32+59.67 74:16+65 77:24+55.62.65 74:8 71:16+65 72:48+60.64.67 76:48+60.67 72:16+60.67
        67:16+64 64:16+60 67:24+59.62.65 65:8 62:16+55.65 60:48+60.64.67 R:32+60.67
        """,
    ),
    (
        # 4/4, key C. 16 bars, 64 beats.
        "Deck the Halls",
        120,
        """
        67:24 65:8 64:16 62:16 60:16 62:16 64:16 60:16
        62:8 64:8 65:8 62:8 64:24 62:8 60:16 59:16 60:32
        67:24 65:8 64:16 62:16 60:16 62:16 64:16 60:16
        62:8 64:8 65:8 62:8 64:24 62:8 60:16 59:16 60:32
        62:24 64:8 65:16 62:16 64:24 65:8 67:16 62:16
        64:8 65:8 67:16 69:8 71:8 72:16 71:16 69:16 67:32
        67:24 65:8 64:16 62:16 60:16 62:16 64:16 60:16
        69:8 69:8 69:8 69:8 67:24 65:8 64:16 62:16 60:32
        """,
    ),
    (
        # 3/4 with pickup, key C.  John Chambers "OTannenbaum_G" form:
        # A (with repeat) B A, 16 bars total; B starts with an eighth-rest/D
        # pickup and each A phrase starts on the pickup D.
        "O Christmas Tree",
        108,
        """
        55:16
        60:12 60:4 60:16 62:16
        64:12 64:4 64:24 64:8
        62:8 64:8 65:16 59:16
        62:16 60:16
        55:16
        60:12 60:4 60:16 62:16
        64:12 64:4 64:24 64:8
        62:8 64:8 65:16 59:16
        62:16 60:16
        R:8 67:8
        67:8 64:8 69:24 67:8
        67:8 65:8 65:24 65:8
        65:8 62:8 67:24 65:8
        65:8 64:8 64:16 55:16
        60:12 60:4 60:16 62:16
        64:12 64:4 64:24 64:8
        62:8 64:8 65:16 59:16
        62:16 60:16
        """,
    ),
    (
        # 3/4 with one pickup D; 16-bar Milwaukee Irish Fest setting, key C.
        "We Wish You a Merry Christmas",
        140,
        """
        55:16
        60:16 60:8 62:8 60:8 59:8
        57:16 57:16 57:16
        62:16 62:8 64:8 62:8 60:8
        59:16 55:16 55:16
        64:16 64:8 65:8 64:8 62:8
        60:16 57:16 55:8 55:8
        57:16 62:16 59:16
        60:32 55:16
        60:16 60:16 60:16
        59:32 59:16
        60:16 59:16 57:16
        55:32 62:16
        64:16 62:16 60:8 60:8
        67:16 55:16 55:8 55:8
        57:16 62:16 59:16
        60:32 55:16
        """,
    ),
    (
        # 6 phrases x (6 quarters + half) = 48 beats.
        "Twinkle Twinkle",
        108,
        """
        60:16 60:16 67:16 67:16 69:16 69:16 67:32
        65:16 65:16 64:16 64:16 62:16 62:16 60:32
        67:16 67:16 65:16 65:16 64:16 64:16 62:32
        67:16 67:16 65:16 65:16 64:16 64:16 62:32
        60:16 60:16 67:16 67:16 69:16 69:16 67:32
        65:16 65:16 64:16 64:16 62:16 62:16 60:32
        """,
    ),
    (
        "Ode to Joy",
        104,
        """
        64:16 64:16 65:16 67:16 67:16 65:16 64:16 62:16 60:16 60:16 62:16 64:16 64:24 62:8 62:32 64:16
        64:16 65:16 67:16 67:16 65:16 64:16 62:16 60:16 60:16 62:16 64:16 62:24 60:8 60:32 62:16 62:16
        64:16 60:16 62:16 64:8 65:8 64:16 60:16 62:16 64:8 65:8 64:16 62:16 60:16 62:16 55:32 64:16
        64:16 65:16 67:16 67:16 65:16 64:16 62:16 60:16 60:16 62:16 64:16 62:24 60:8 60:32
        """,
    ),
]

# 开机默认曲目为 Silent Night,其余顺序保持原样。


MELODY_TRANSPOSE = 12  # 把全曲库旋律移到八音盒的高八度音区;和弦写实际音高
MAX_CHORD_NOTES = 3


def parse_score(text: str) -> list[tuple[int, int, tuple[int, ...]]]:
    notes: list[tuple[int, int, tuple[int, ...]]] = []
    for token in text.split():
        main, _, chord_text = token.partition("+")
        note, ticks = main.split(":")
        ticks_i = int(ticks)
        assert 1 <= ticks_i <= 255, token
        chord: list[int] = []
        if chord_text:
            chord = [int(x) for x in chord_text.split(".")]
            assert 1 <= len(chord) <= MAX_CHORD_NOTES, token
            for bass in chord:
                assert 0 <= bass <= 127, token
        if note == "R":
            notes.append((0xFF, ticks_i, tuple(chord)))
        else:
            midi = int(note) + MELODY_TRANSPOSE
            assert 0 <= midi <= 127, token
            notes.append((midi, ticks_i, tuple(chord)))
    return notes


def c_string(text: str) -> str:
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def main() -> None:
    root = Path(__file__).resolve().parent.parent
    out = root / "main" / "mbox_songs.c"
    lines = [
        "// Generated by tools/gen_mbox_songs.py. Do not edit by hand.",
        "// All melodies are public domain; see the generator for sources.",
        '#include "mbox_songs.h"',
        "",
    ]
    counts = []
    totals = []
    for index, (name, bpm, score) in enumerate(SONGS):
        notes = parse_score(score)
        total = sum(ticks for _, ticks, _ in notes)
        assert total <= 0xFFFF, name
        counts.append(len(notes))
        totals.append(total)
        lines.append(f"// {name}: {len(notes)} notes, {total} ticks, {bpm} bpm")
        lines.append(f"static const mbox_note_t s_song_{index}[] = {{")
        row = []
        for midi, ticks, chord in notes:
            padded = tuple(chord) + (0xFF,) * (MAX_CHORD_NOTES - len(chord))
            chord_list = ", ".join(str(c) for c in padded)
            row.append(f"{{{midi}, {ticks}, {{{chord_list}}}}}")
            if len(row) == 4:
                lines.append("    " + ", ".join(row) + ",")
                row = []
        if row:
            lines.append("    " + ", ".join(row) + ",")
        lines.append("};")
        lines.append("")
    lines.append("const mbox_song_t mbox_songs[MBOX_SONG_COUNT] = {")
    for index, (name, bpm, _) in enumerate(SONGS):
        lines.append(
            f"    {{ .name = {c_string(name)}, .bpm = {bpm}, "
            f".notes = s_song_{index}, .count = {counts[index]}, "
            f".total_ticks = {totals[index]} }},"
        )
    lines.append("};")
    lines.append("")
    out.write_text("\n".join(lines), encoding="utf-8")
    for (name, bpm, _), count, total in zip(SONGS, counts, totals):
        print(f"{name}: notes={count} ticks={total} bpm={bpm} seconds={total / MBOX_TICKS_PER_BEAT * 60 / bpm:.1f}")
    print(f"wrote {out}")


if __name__ == "__main__":
    main()
