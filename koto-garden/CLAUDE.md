# KOTO GARDEN

A solo 13-string koto for the M-VAVE FM-1, on fm1-base, built from NYLON GUITAR 1.0's tree (itself from FELT PIANO's,
from Charles Vestal's AMB-1, MPL-2.0). Own engine, music and screen; the outdoor sounds come from KANKYO; AMB-1's
platform glue, knob strip, help cards and screen reader kept. Flashing goes through `../flasher` (its own safety
rules); releases are copied to `flasher/firmware/koto-garden/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/koto-garden && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/kotogarden.fwsc` (identity FM-1_2000)
- `./build.sh --release X.Y` release `app/build/kotogarden-X.Y.fwsc` (FM-1_20XXYYZZ); needs `docs/img/screen-koto.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/kt tests/host/koto_test.c app/dsp/koto.c -lm`,
  then `/tmp/kt` (all checks), `/tmp/kt dump PRESET SEED BARS` (one line a bar: section, mode, length, tempo, ma in
  seconds, notes@tick; `L` low, `F` flourish, `+` a pressed note, `#` a string asked twice), `/tmp/kt tunes` (every
  written bar adds up), `/tmp/kt playing | openings | levels | bench`, `/tmp/kt demos DIR`,
  `/tmp/kt wav PRESET SEED SEC FILE` (more numbers set the mix levels), `/tmp/kt note N FILE` (`tools/pitch.py FILE N`
  reads its tuning and decay)
- `app/build/bench/run.sh` (not tracked) times the busiest preset against AMB-1 Drift's Low Tide.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/koto.c` / `koto.h`.
  - Tables: `TUN` (the thirteen strings per tuning, on D; a piece moves them all), `SEASON_TUN` (which tunings a season
    leans to), `TUNES` (songs, variation themes and flowing tunes: A and B of eight bars with their low strings,
    as string number, length letter and marks), `GEST` (free gestures), `LINKS`, `STYLES` (presets).
    `en_check_tunes` (EN_HOST) checks every bar; run it after any edit.
  - Composer: `plan` lays out a piece's segments (`S_*`) toward Length, `compose` turns one bar at a time into events.
    `tune_bar` (modes `M_*`: plain, ornamented, syncopated, filled, pedal), `low_bar`, `arp_bar`, `gest_bar`,
    `fin_bar`, `flourish`, `ma_s` (the silences). `acc_ok` and `occ` keep accompaniment off strings already in use and
    away from semitone clashes; `under` keeps the low answer below the tune.
  - Strings: Karplus-Strong, one voice a string plus the keys; bends shorten the string's length.
  - Outdoors: brook, birds, bell crickets, wind, by season (`SEASON_LV`), at the Garden mix level.
  - Presets: new ones go at the end (`EN_NSTYLES`); that changes the saved project. Names follow
    `.claude-briefs/naming-rule.md`.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; bump `PROJ_FORMAT` in `app/app.h` and carry the
  old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Piece/Hands/Garden/Mix, `draw_garden`, `draw_koto`, `draw_top`, `help_lines`, `speak`.
- Project: `app/project.c` (format 1, magic "KOT1").
- Host checks: `app/host.c`; scenarios in `tests/scenarios/`. Screen reader words: `app/words.tsv`.
- USB name "KOTO GARDEN FM-1" in `app/fm1.toml` must keep "FM-1" so M-Flasher finds the unit.
