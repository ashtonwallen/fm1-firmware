# HIGHLIFE VERANDA

Ghanaian palm-wine and dance-band highlife for the M-VAVE FM-1, on fm1-base. Built from SLACK KEY PORCH's tree (from
Charles Vestal's AMB-1, MPL-2.0). Own engine, music and screen; AMB-1's platform glue, knob strip, help cards and
screen reader kept. Flashing goes through `../flasher` (its own safety rules); releases are copied to
`flasher/firmware/highlife-veranda/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/highlife-veranda && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/highlife.fwsc` (identity FM-1_15100)
- `./build.sh --release X.Y` release `app/build/highlife-X.Y.fwsc` (FM-1_151XXYYZZ); needs `docs/img/screen-cloth.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/hl tests/host/highlife_test.c app/dsp/highlife.c -lm`, then:
  - `/tmp/hl` all checks
  - `/tmp/hl dump PRESET SEED BARS [FIRST]` every part on one grid, bar by bar: this is how to read the interlock
  - `/tmp/hl lines PRESET SEED SECTIONS` the lead, horns and bass of the sections named (letters of IABGKHE), a line a bar
  - `/tmp/hl tunes` the written tunes against their chords; `theory` every part against its chords; `levels`; `bench`
  - `/tmp/hl demos DIR`; `wav PRESET SEED SEC FILE [START]` (SOLO=g, b, p or h in the environment for one part)
  - `/tmp/hl voice WHAT GUITAR NOTE VEL SEC FILE` one sound alone (`tools/pitch.py FILE NOTE` reads its tuning and decay)
- `app/build/bench/` (not tracked) holds the timing scripts: `run.sh` against AMB-1 Drift's Low Tide, `total.sh` the
  whole app against SLACK KEY PORCH.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## The music

- `app/dsp/hl_tunes.c`: all the written music. 24 `TUNES` (A tune and B chorus, eight bars each, as scale degrees and
  chords), solo phrases `MOT*`, `TOP*`, closes `CAD*` (`CADB*` where the last bar holds two chords), answers `ANS*`, horn
  riffs `RIFF*`, and 11 `GROOVES`. A groove is two bars of strips, sixteen steps a bar (twelve in twelve-eight): thumb,
  fingers, mute chop, bass, bell, shaker, congas, kit, organ. The strips were written together so that each part falls
  in the others' gaps. Read a dump after changing any of them.
- `app/dsp/hl_band.c`: parsing, `new_piece`, `plan` (I A A B, then groups of guitar chorus G, break K, horns or two
  guitars H and the tune A B, then A and the ending E), `compose` one bar at a time, and each player. `layers` says who
  plays when: that is what Fullness changes. `fresh` stops a piece repeating a phrase before it has used them all.
- Palm-wine presets are guitar, bottle or claves and bass. Shaker and congas only join with Fullness at 65 and 80.
- `en_check_tunes` checks every written line; `tunes` and `theory` read them against the chords.

## The rest

- `app/dsp/highlife.c` / `highlife.h`: presets `STYLES` (`trim` evens their loudness), strings (`pluck`, two electric
  guitars and a steel-string), bass, horns, organ, percussion, room and echo, the bus with its leveller.
- Presets: names follow `.claude-briefs/naming-rule.md`. New ones go at the end (`EN_NSTYLES`); that changes the saved
  project. New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; bump `PROJ_FORMAT` in `app/app.h` and
  carry the old format over in `app/project.c`.
- `app/ui.c`: pages Tune, Players, Room, Mix; `draw_cloth` (`CLOTH` colours, `LOOM` columns for each kind of group),
  `draw_top`, `help_lines`, the screen reader, `arrive` (the power-on seed).
- `app/project.c`: saving (format 1, magic "LHV1"). `app/host.c` with `tests/scenarios/`: simulator checks.
- USB name "HIGHLIFE FM-1" in `app/fm1.toml` must keep "FM-1" so M-Flasher finds the unit.

## State

1.0 is done and released: 14 presets, 24 tunes. Nothing is half-finished. It hasn't been played on the FM-1 or heard by
the owner yet. Ideas for later: more twelve-eight tunes (five now) and more twelve-eight solo phrases (seven now).
