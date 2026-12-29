# SLACK KEY PORCH

A solo Hawaiian slack-key guitar for the M-VAVE FM-1, on fm1-base, built from NYLON GUITAR 1.0's tree (itself from
FELT PIANO's, from Charles Vestal's AMB-1, MPL-2.0). Own engine, music and screen; AMB-1's platform glue, knob strip,
help cards and screen reader kept. Flashing goes through `../flasher` (its own safety rules); releases are copied to
`flasher/firmware/slack-key-porch/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/slack-key-porch && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/slackkey.fwsc` (identity FM-1_1700)
- `./build.sh --release X.Y` release `app/build/slackkey-X.Y.fwsc` (FM-1_17XXYYZZ); needs `docs/img/screen-porch.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/sk tests/host/slackkey_test.c app/dsp/slackkey.c -lm`,
  then `/tmp/sk` (all checks), `/tmp/sk dump PRESET SEED BARS` (role string/fret:note@tick; `!` outside the scale, `#`
  a string asked twice, `<>` a stretch wider than the hand), `/tmp/sk tunes` (every written tune in every tuning),
  `/tmp/sk theory | levels | bench`, `/tmp/sk demos DIR`, `/tmp/sk wav PRESET SEED SEC FILE`, `/tmp/sk note N FILE`
  (`tools/pitch.py FILE N` reads its tuning and decay)
- `app/build/bench/run.sh` (not tracked) times the busiest preset against AMB-1 Drift's Low Tide.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/slackkey.c` / `slackkey.h`.
  - Tables: `TUN` (tunings: open strings, family G or C shapes, the wahine string, the last chord), `CH` (chords, with
    the scale note each alters), `GRIP_G`/`GRIP_C` (the thumb's four beats, several per chord; string 9 is a rest),
    the tunes `SONG_*`, `WALTZ_*`, `HYMN_*`, `SWING_*` (A verse, B chorus) and vamps, as chord and scale-degree
    strings. `en_check_tunes` (EN_HOST) checks them all; run it after any edit.
  - Composer: `plan` (intro, verses, vamps, chorus, close), `read_tune`, `compose`, `play_bar`. Each bar is planned
    note by note on strings and frets (`fits`: one note a string, a hand's stretch): chimes, wahine figure, tune with
    harmony and ornaments, thumb (`grip_pick`, `thumb`), inner strings. `TX_*` is a verse's texture.
  - String (`pluck`, `render_strings`): two delay lines per voice (two planes of the string, the second duller and
    slower to fade), one with a stiffness allpass; six sympathetic open strings; four body modes and a high shelf.
  - `render_room` (FDN), `render_out` (surf, crickets, rain: no discrete drops), the bus.
  - Presets: `STYLES`. Names follow `.claude-briefs/naming-rule.md`. New ones go at the end (`EN_NSTYLES`); that
    changes the saved project.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; bump `PROJ_FORMAT` in `app/app.h` and carry the
  old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Song/Hands/Porch/Mix, `draw_sky`, `draw_strings`, `draw_top`, `help_lines`, `speak`.
- Project: `app/project.c` (format 1, magic "SLK1").
- Host checks: `app/host.c`; scenarios in `tests/scenarios/`. Screen reader words: `app/words.tsv`.
- USB name "SLACK KEY FM-1" in `app/fm1.toml` must keep "FM-1" so M-Flasher finds the unit.
- Tuning names vary between players: "drop C" here is CGDGBE and "double slack" is the F tuning CFCEAC.
