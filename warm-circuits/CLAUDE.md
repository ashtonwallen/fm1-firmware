# WARM CIRCUITS

1990s bedroom electronica for the M-VAVE FM-1, on fm1-base, built from JUKE JOINT's tree (itself from FELT PIANO's,
from Charles Vestal's AMB-1, MPL-2.0). Own engine, music and screen; AMB-1's platform glue, knob strip, help cards and
screen reader kept. Flashing goes through `../flasher` (its own safety rules); releases are copied to
`flasher/firmware/warm-circuits/X.Y/`.

## State

1.0 is built and its tests pass (the browser build is skipped without emcc). Not yet played on a real FM-1. The
busiest preset costs about as much as AMB-1 Drift's Low Tide, so there is little room for more voices.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/warm-circuits && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/warmcircuits.fwsc` (identity FM-1_1200)
- `./build.sh --release X.Y` release `app/build/warmcircuits-X.Y.fwsc` (FM-1_12XXYYZZ); needs `docs/img/screen-desk.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/wt tests/host/warm_test.c app/dsp/warm.c -lm`,
  then `/tmp/wt` (all checks), `/tmp/wt tunes` (every written bar adds up, and no clash between tune and second line on
  a strong beat), `/tmp/wt dump PRESET SEED [1 for the drums too]`, `/tmp/wt levels | bench`, `/tmp/wt demos DIR`,
  `/tmp/wt wav PRESET SEED SEC FILE [PART]` (PART 0-3 alone: melody, pads, bass, drums)

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/warm.c` / `warm.h`, which includes `warm_tunes.c` (all the written music) and `warm_band.c` (the
  arranger).
  - `warm_tunes.c`: the tunes (A and B, eight bars each: melody, second line, chords), beats with their fills, bass
    patterns and arpeggios. Run `wt tunes` after any edit.
  - `warm_band.c`: `FORMS` (each section's name and who plays in it), `plan_sections` (fits a form to Length),
    `new_piece` (tune, key, sounds, beat), `compose` (one bar at a time into events). `make_room` moves a pad note
    that would sit a semitone under a long note of the tune or the second line.
  - `warm.c`: `PATCH` (the synth sounds), pads, basses, kits, `STYLES` (presets), echo, room, leveller. Pads, echo and
    room run at half the sample rate. `NV` is the number of melody voices.
  - Presets: new ones go at the end (`EN_NSTYLES`); that changes the saved project. Names follow
    `.claude-briefs/naming-rule.md`.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; bump `PROJ_FORMAT` in `app/app.h` and carry the
  old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Play/Sound/Setup/Mix, the desk scene, `help_lines`, `speak`, `arrive` (each power-on starts
  somewhere new).
- Project: `app/project.c` (format 1, magic "WRC1").
- Host checks: `app/host.c`; scenarios in `tests/scenarios/`. Screen reader words: `app/words.tsv`.
- USB name "WARM CIRCUITS FM-1" in `app/fm1.toml` must keep "FM-1" so M-Flasher finds the unit.
