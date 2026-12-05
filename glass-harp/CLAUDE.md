# GLASS HARP

Wine glasses by a rainy window, played as music, for the M-VAVE FM-1, on fm1-base. Built from CAVE 1.0's tree
(itself from FELT PIANO, from AMB-1 Drift: Charles Vestal's AMB-1, MPL-2.0). Own engine and screen; AMB-1's platform
glue, knob strip, help cards and screen reader kept. Flashing goes through `../flasher` (its own safety rules);
releases are copied to `flasher/firmware/glass-harp/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/glass-harp && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/glassharp.fwsc` (identity FM-1_4800)
- `./build.sh --release X.Y` release `app/build/glassharp-X.Y.fwsc` (FM-1_48XXYYZZ); needs `docs/img/screen-glassharp.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/glass-harp/gt tests/host/glass_test.c app/dsp/glass.c -lm`,
  then `/tmp/glass-harp/gt` (tunings, voicings, worlds over a day, levels, events, keys, mix stems, cost),
  `gt dump TABLE MINUTES` (every chord and note, events: read it as a musician), `gt hours TABLE HOURS` (the water
  over hours), `gt wav TABLE SEC FILE [MIX]`, `gt demos DIR` (one 20 s WAV per table plus a 3 min listen)
- Engine cost: `app/build/bench/` times `en_render` on the host against AMB-1 Drift's busiest piece (Low Tide), both
  built and run the same way.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/glass.c` / `glass.h`. Runs the world inside the render (audio interrupt).
  - Tables: `TABLES[]` (twelve): knob recipe, tonic, tuning set in cents (no semitones), two chord paths (three
    tones each, as degrees), glass count and degree range, chord length, cycles, melody density, climate (how wet),
    leak count, sky colour. Names follow `.claude-briefs/naming-rule.md` (no name used elsewhere in the repo).
  - World `en_world_t` (saved, under 140 bytes a table): glasses (place, degree range, size, water 0..30000), leaks
    (target glass, rain threshold, drip period), rain and its target, squall/sun timers. Water sets the degree:
    fuller is lower. Leaks fill when it rains; dry weather evaporates.
  - Music: passages (intro chord, body of A then B sections, home chord, a gap). `voice` picks glasses for a chord
    (bass on a low root, uppers spaced, common tones held, staggered entries); the melody comes from call and answer
    motifs over higher glasses not in the chord, snapped to chord tones on strong beats.
  - Sound: rubbed voice per glass (fundamental and a beating twin, upper partials, rotation, a short rasp at the
    start), shimmer (a separate bus), plinks (modal resonator when a drop lands), rain (patter, drum, pane ticks),
    a four-line FDN room, leveller. Mix: `P_MGLASS`, `P_MRING`, `P_MSHIM`, `P_MRAIN`, gain `(v/80)^3`.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; that changes the saved project, so bump
  `PROJ_FORMAT` in `app/app.h` and carry the old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Glasses/Room/Setup/Mix; the scene (window with the table's sky, rain on the pane, leak
  stains, sill, glasses with water and the finger on the rim, drops, shimmer, sunbeams), header with the chord, help
  cards, autosave (settings at a lull, each table's world at most hourly), screen reader.
- Project: `app/project.c` (format 1, magic "GLHP"): settings per table, the mix (global), every table's world;
  anything else in the store gives the defaults; a world that fails `en_world_valid` is found fresh.
- Host checks/commands: `app/host.c` (`ff MIN`, `squall`, `sun`, `leak`, `storeamb`, `worldN`...); scenarios in
  `tests/scenarios/`; engine tests `tests/host/glass_test.c`.
- Words for the screen reader: `app/words.tsv` (the url line is a placeholder; nothing is published yet).
- USB name "GLASS HARP FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
