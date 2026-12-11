# CELTIC HARP

Endless generated lever-harp music for the M-VAVE FM-1, on fm1-base, built from TINE ROOM's tree (itself from AMB-1
Drift's, Charles Vestal's AMB-1, MPL-2.0). Own engine and screen; AMB-1's platform glue, knob strip, help cards and
screen reader kept. Flashing goes through `../flasher` (its own safety rules); releases are copied to
`flasher/firmware/celtic-harp/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/celtic-harp && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`
(`$` variables in that string are expanded by Git Bash first: put anything with them in a script file).

- `./build.sh` dev package `app/build/celticharp.fwsc` (identity FM-1_3800)
- `./build.sh --release X.Y` release `app/build/celticharp-X.Y.fwsc` (FM-1_38XXYYZZ); needs `docs/img/screen-harp.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/ht tests/host/harp_test.c app/dsp/harp.c -lm`,
  then `/tmp/ht` (checks, levels, cost per style), `/tmp/ht dump STYLE SEED BARS` (what a piece plays, bar by bar,
  with notes out of the mode counted), `/tmp/ht demos DIR` (one 20 s WAV per style plus a 3 min listen),
  `/tmp/ht wav STYLE SEED SEC FILE [TUNE CHORD BASS ROOM]`
- Engine cost: `sh app/build/bench/run.sh` times `en_render` for every style against AMB-1 Drift's Low Tide built
  the same way (`app/build/bench/lowtide.c`). The worst case is twenty strings struck at once.
- Sound checks: `app/build/bench/spec.py` (band levels, level per second, 8 kHz+ per 46 ms: clicks show there) and
  `app/build/bench/one.c` (one string plucked to a WAV); run Python with `uv run --no-project --with numpy python -I`.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/harp.c` / `harp.h`.
  - String: Karplus-Strong, one delay a string (`NBUF` in the pool), one-zero loss filter and a first-order allpass
    for tuning, loop gain from T60 by register and Ring. Pluck: a triangle at the finger's point through a two-pole
    fingertip low-pass, read from its zero crossing and faded in over about a millisecond (no click), plus a short
    snap of noise; heard at the bridge (`BRIDGE`, the string's slope added) and the bass wires buzz a little.
    Re-plucking a ringing string keeps a little of it. Damping lowers the loop gain (`damp_change` at chord changes
    for the left hand, `damp_near` for tune strings a step away, gates for graces and glissandi). 20 voices.
  - Body and room: two soundbox resonances, a 4-line FDN room (Space), the fire (`Fire`: Poisson pops, snaps, a low
    rumble, scaled by the Room mix), leveller and soft clip.
  - Composer: bar by bar into an event queue, all events `LOOK` samples late so graces can come before the beat.
    Idioms ID_AIR, ID_PLANXTY, ID_LAMENT, ID_LULLABY, ID_STRATH, ID_HORNPIPE; 8-bar strain progressions per mode
    (`ION_A`...`DRONE_B`), rhythm tables (`R68`, `R34`, `R_AIR`, `R_STR`, `R_HP`); strains stored as themes so repeats
    replay the tune with fresh ornaments; left hand per idiom; ornaments in `tune_note`; opening and close rolled
    across the harp (`gliss` now and then).
  - Styles: `STYLES` (ten settings, idiom, variant, modes, pentatonic, room). Names follow
    `.claude-briefs/naming-rule.md` (no name used elsewhere in the repo). New styles go at the end (`EN_NSTYLES`);
    the slots are saved, so adding styles changes the project format too.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; that changes the saved project, so bump
  `PROJ_FORMAT` in `app/app.h` and carry the old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Piece/Touch/Setup/Mix, the harp (`draw_frame`, `draw_strings`: notes mapped to strings
  through the mode's levers `str_pc`/`note_str`), the corner (`draw_corner`: chord and fire), `draw_top`, header with
  DAMP and REPEAT pills, help cards `help_lines`, autosave (knobs rested 10 s, settings at most every 5 min, piece
  position at most hourly, only while resting or at a piece's close or gap), screen reader `speak`.
- Project: `app/project.c` (format 1, magic "HRP1"); anything else in the store gives the defaults.
- Host checks/commands: `app/host.c`; scenarios in `tests/scenarios/`; engine tests `tests/host/harp_test.c`.
- Words for the screen reader: `app/words.tsv`.
- USB name "CELTIC HARP FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
