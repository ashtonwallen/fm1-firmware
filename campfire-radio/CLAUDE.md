# CAMPFIRE RADIO

Saharan desert blues for the M-VAVE FM-1, on fm1-base. Built from HIGHLIFE VERANDA's tree (from Charles Vestal's AMB-1,
MPL-2.0). Own engine, music and screen; AMB-1's platform glue, knob strip, help cards and screen reader kept. Flashing
goes through `../flasher` (its own safety rules); releases are copied to `flasher/firmware/campfire-radio/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/campfire-radio && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/campfire.fwsc` (identity FM-1_15900)
- `./build.sh --release X.Y` release `app/build/campfire-X.Y.fwsc` (FM-1_159XXYYZZ); needs `docs/img/screen-fire.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/cf tests/host/campfire_test.c app/dsp/campfire.c -lm`, then:
  - `/tmp/cf` all checks
  - `/tmp/cf dump PRESET SEED BARS [FIRST]` every part on one grid, bar by bar: this is how to read the band together
  - `/tmp/cf lines PRESET SEED SECTIONS` the lead and the answers of the sections named (letters of IABRGHKE), a line a bar
  - `/tmp/cf tunes` the written tunes against their chords; `theory` every part against its chords; `levels`; `bench`
  - `/tmp/cf demos DIR`; `wav PRESET SEED SEC FILE [START]` (SOLO=l, r, b or p in the environment for one part)
  - `/tmp/cf voice WHAT GUITAR NOTE VEL SEC FILE` one sound alone (`tools/pitch.py FILE NOTE` reads its tuning and decay)
- `app/build/bench/` (not tracked) holds the timing scripts: `run.sh` against AMB-1 Drift's Low Tide, `total.sh` the
  whole app against HIGHLIFE VERANDA.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## The music

- `app/dsp/cf_songs.c`: all the written music. 18 `SONGS`: a two-bar riff with its turn and its form on the neighbour
  chord, a thumb part, a bass line, a chop, then the verse, the verse told again and the answering tune, eight bars each.
  Each tune goes question, rest, answer, rest. Solo phrases `LOW_*`, `HIGH_*`, `SLOW_MIN`, answers `ANS_*`, and seven
  grooves. The notation is explained at the top of the file. A bar is four beats of three.
- Lope moves the second and third notes of each beat, from even triplets toward the lilt between 6/8 and 4/4.
- Keep the endings of the tunes different from each other: most of them once closed on 4 3 1 7 1, and it wore thin.
- `app/dsp/cf_band.c`: parsing, `new_piece`, `plan` (I A R A B, then groups of low solo G, high solo H, break K and riff R
  with the tune, then the last verse and the ending E), `compose` one bar at a time, and each player. `layers` says who
  plays when. Players takes the first so many letters of the preset's `who`. Without `l` in them, the riff guitar
  plays the tune as well. `reach` keeps high solos on the fretboard (nothing over D6 or so).
- `en_check_tunes` checks every written line; `tunes` and `theory` read them against the chords.

## The rest

- `app/dsp/campfire.c` / `campfire.h`: presets `STYLES` (`trim` evens their loudness), strings (`pluck`, slurs, bends),
  the amps (`guitar_tone`), the acoustic body (Edge above 0 puts a small amp after it), bass, drums, spring, room, the fire's sound, the bus with its leveller.
- The fire's sound is filtered noise with slow movement. It has no crackle on purpose: single pops sound like a fault.
- Presets: names follow `.claude-briefs/naming-rule.md`. New ones go at the end (`EN_NSTYLES`); that changes the saved
  project. New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; bump `PROJ_FORMAT` in `app/app.h` and
  carry the old format over in `app/project.c`. The first nine parameters are each preset's own.
- `app/ui.c`: pages Tune, Guitars, Camp, Mix; `scene_make` draws the sky, dunes and objects once per preset (`SKY`,
  `DUNES`, `THING`), `draw_scene` adds the stars, firelight, flames and sparks from the note log; `draw_top`,
  `help_lines`, the screen reader, `arrive` (the power-on seed).
- `app/project.c`: saving (format 1, magic "CFR1"). `app/host.c` with `tests/scenarios/`: simulator checks.
- USB name "CAMPFIRE FM-1" in `app/fm1.toml` must keep "FM-1" so M-Flasher finds the unit.

## State

1.0 is done: 14 presets, 18 songs. Nothing is half-finished. Nobody has listened to it yet, and it hasn't been on the
FM-1. The voices to listen to first are the acoustic guitar (Generator Off, Wire Strings) and the handclaps.
