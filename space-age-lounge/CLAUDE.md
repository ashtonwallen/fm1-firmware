# SPACE-AGE LOUNGE

Late 1950s exotica and hi-fi pop for the M-VAVE FM-1, on fm1-base, built from JUKE JOINT's tree (itself from FELT
PIANO's, from Charles Vestal's AMB-1, MPL-2.0). Own engine, music and screen; AMB-1's platform glue, knob strip, help
cards and screen reader kept. Flashing goes through `../flasher` (its own safety rules); releases are copied to
`flasher/firmware/space-age-lounge/X.Y/`.

## State

1.0 is built and its tests pass (the browser build is skipped without emcc). Not yet played on a real FM-1. The
busiest preset costs a little less than AMB-1 Drift's Low Tide, and the whole app less than JUKE JOINT. Nothing is left
to do for 1.0.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/space-age-lounge && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/spaceage.fwsc` (identity FM-1_15300)
- `./build.sh --release X.Y` release `app/build/spaceage-X.Y.fwsc` (FM-1_153XXYYZZ); needs `docs/img/screen-sleeve.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o ~/st tests/host/space_test.c app/dsp/space.c -lm`,
  then `st` (all checks), `st tunes` (every written bar adds up, no clash between tune and answer on a strong beat),
  `st dump PRESET SEED [1 for the drums too]`, `st levels | bench`, `st demos DIR`,
  `st wav PRESET SEED SEC FILE [PART]` (PART 0-3 alone: lead, strings, rhythm, percussion),
  `st voice INST NOTE VEL SEC FILE` (one sound alone)

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/space.c` / `space.h`, which includes `space_tunes.c` (all the written music) and `space_band.c` (the
  arranger).
  - `space_tunes.c`: the tunes (intro, A with two endings, B, solo, tag: melody, answers, chords), and the rhythms with
    their percussion rows, fills, bass and comping patterns. Everything is written in C, twelve ticks to the beat. Run
    `st tunes` after any edit.
  - `space_band.c`: `PLANS` (orders of sections), `plan_sections` (who has the tune, who answers, what comes in when),
    `harmonize` (octaves, thirds, sixths, full chords), `voice4` (the pads' voicings; it moves a note that would sit a
    semitone from what the tune holds), `compose` (one bar at a time into events), `finish` (the endings).
  - `space.c`: `STYLES` (presets: knob settings, tunes, chairs, band, sleeve colours), then the voices: struck bars and
    piano (`mallet_on`), plucked strings (`pluck`), string and choir desks at half rate (`seat_on`), theremin, skins,
    pings and hisses, the room and the bus (`render_bus`).
  - Presets: new ones go at the end (`EN_NSTYLES`); that changes the saved project. Names follow
    `.claude-briefs/naming-rule.md`. No "tribal" words, calls or pictures anywhere.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; bump `PROJ_FORMAT` in `app/app.h` and carry the
  old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Play/Sound/Setup/Mix, the sleeve (`draw_scene`, colours in `PAL`, one per `look`),
  `help_lines`, `speak`, `arrive` (each power-on starts somewhere new).
- Project: `app/project.c` (format 1, magic "SAL1").
- Host checks: `app/host.c`; scenarios in `tests/scenarios/`. Screen reader words: `app/words.tsv`.
- USB name "SPACE AGE FM-1" in `app/fm1.toml` must keep "FM-1" so M-Flasher finds the unit.
