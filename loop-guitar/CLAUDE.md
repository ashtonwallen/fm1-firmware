# LOOP GUITAR

Generated ambient guitar in a two-deck tape echo loop for the M-VAVE FM-1, on fm1-base, built from FELT PIANO 1.2's
tree (itself from Charles Vestal's AMB-1, MPL-2.0). Own engine and screen; AMB-1's platform glue, knob strip, help
cards and screen reader kept. Flashing goes through `../flasher` (its own safety rules); releases are copied to
`flasher/firmware/loop-guitar/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/loop-guitar && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/loopguitar.fwsc` (identity FM-1_4200)
- `./build.sh --release X.Y` release `app/build/loopguitar-X.Y.fwsc` (FM-1_42XXYYZZ); needs `docs/img/screen-reels.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/lt tests/host/loop_test.c app/dsp/loop.c -lm`,
  then `/tmp/lt` (checks, levels, mix solos, cost per style), `/tmp/lt cost` (only the cost), `/tmp/lt dump STYLE SEED`
  (every note and field of a piece, pass by pass), `/tmp/lt arc STYLE SEED` (the loop's level and feedback over a
  piece), `/tmp/lt demos DIR` (one 20 s WAV per style plus a 3 min listen), `/tmp/lt stem STYLE PART SEC FILE` (one
  mix part alone), `/tmp/lt key NOTE FILE` (one guitar note, for tuning and tone)
- Engine cost: time `en_render` on the host against AMB-1 Drift's busiest piece (Low Tide, ~175 ns/frame on this
  machine, noisy when other builds run). Busiest LOOP GUITAR style ~120 ns/frame; six held keys ~135-170

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division. The pool is near its limit
(324 KB of 344): the loop buffer is most of it.

## Where things are

- Engine: `app/dsp/loop.c` / `loop.h`.
  - Guitar: Karplus-Strong strings (6), a triangle-plus-noise pluck, Thiran allpass tuning, a two-tap loss filter
    (tone), a pickup-position comb, per-string soft clip, volume swell (env squared), vibrato fading in. Then the amp:
    low cut, drive, speaker roll-off, presence.
  - Loop: 16-bit buffer at a quarter of the rate (DEC 4, 11 kHz, `LB` = 8 s plus margin), low pass before
    decimation, read head with wow and flutter, tape low/high cut and tanh saturation per pass, feedback
    `fb_base * ride`, a second head for the right channel, linear upsampling. Rec gain rides down for leads.
  - Drone (root and fifth, soft FM), hiss, 4-line room, leveller and an output cap (tanh, about -1.15 dBFS at most).
  - Composer: per pass (`compose`). Harmonic `FIELDS` and `JOURNEYS` per mode; gestures `GEST` on a half-slot grid
    placed where the loop has room (occupancy); build orders `BUILD`; call/answer lead phrases; shifts with the
    feedback ridden down; the decay; the ending erases the loop. Titles `en_title`.
  - Styles: `STYLES` (ten settings, modes, register, grid, flavour, lead, drone), output trims `TRIM_DB2`. Names
    follow `.claude-briefs/naming-rule.md` (no name used elsewhere in the repo). New styles go at the end
    (`EN_NSTYLES`); the slots are saved, so adding styles changes the project format.
  - Mix: `P_MGTR`, `P_MLOOP`, `P_MDRONE`, `P_MTAPE`, gain `(v/70)^2` (70 = 0 dB, 100 about +6 dB); off silences the
    part and its sends (the guitar's send into the loop belongs to LOOP).
  - Note log `EN_LOG` feeds the screen.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; that changes the saved project, so bump
  `PROJ_FORMAT` in `app/app.h` and carry the old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Loop/Guitar/Setup on HOME/ENV/GLO, Mix on FX. Screen: reels and tape (`draw_decks`,
  `draw_reel`, `draw_tape_notes`), header with the loop length, record light and REPEAT pill, help cards
  `help_lines`, autosave (knobs rested 10 s, settings at most every 5 min, piece position at most hourly, only while
  resting or at a piece's close or gap), screen reader `speak` (fields said in words: `sp_field`).
- Project: `app/project.c` (format 1, magic "LPG1"); anything else in the store gives the defaults.
- Host checks/commands: `app/host.c`; scenarios in `tests/scenarios/` (mix.amb: the mix page and each part off).
- Words for the screen reader: `app/words.tsv`.
- USB name "LOOP GUITAR FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
