# TIN ROOF

A cabin porch in a long summer storm, for the M-VAVE FM-1, on fm1-base: rain on a tin roof, gutters, wind, distant
thunder, a fire and a kettle, and porch wind chimes as the music. Built from GLASS HARP 1.0's tree (from CAVE, FELT
PIANO and AMB-1 Drift: Charles Vestal's AMB-1, MPL-2.0). Own engine and screen; AMB-1's platform glue, knob strip,
help cards and screen reader kept. Flashing goes through `../flasher` (its own safety rules); releases are copied to
`flasher/firmware/tin-roof/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/tin-roof && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/tinroof.fwsc` (identity FM-1_3400)
- `./build.sh --release X.Y` release `app/build/tinroof-X.Y.fwsc` (FM-1_34XXYYZZ); needs `docs/img/screen-tinroof.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/tin-roof/rt tests/host/roof_test.c app/dsp/roof.c -lm`,
  then `/tmp/tin-roof/rt` (chime sets, worlds over a day, strikes per storm phase, levels, events, keys, mix parts,
  cost), `rt dump STYLE MINUTES [SEED]` (every strike and event, strikes a minute: read it), `rt parts STYLE MINUTES`
  (each mix part's level a minute), `rt wav STYLE SEC FILE [MIX] [FF]`, `rt demos DIR`
- Engine cost: `app/build/bench/run.sh` times the presets at a storm's height against AMB-1 Drift's Low Tide, in the
  same run.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/roof.c` / `roof.h`. Runs the world inside the render (audio interrupt).
  - Presets: `PRESETS[]` (thirteen): knob recipe, tonic, chime set in cents (no semitones), rods (degrees, low to
    high round the ring), material (tube, bell, glass, deep tube), the drone's two roots, climate, fire, sky, the
    scale's and time's words. Names follow `.claude-briefs/naming-rule.md`.
  - World `en_world_t` (saved, 40 bytes): the storm's phase (lull, build, peak, pass) and minutes left, this storm's
    strength, rain, wind, gutters, kettle countdown, fire, counters. Pace sets a storm's whole round (25-100 min).
  - Wind and clapper (`wind_block`, every 64 samples): base wind from the storm, gusts (rise, hold, fall), turbulence;
    the clapper is a damped 2-D pendulum pushed by the wind; reaching the ring it strikes the rod there as hard as
    it moved. Strikes per phase are printed by the tests (lull a few a minute, height 30-70).
  - Sound: rods (two-pole modal resonators, 3-4 modes, swing wobble, clapper knock), drone (three slow sine voices
    under heavy rain only), rain (a swelling noise bed in a moving band, plus drops at random times: soft noise bursts of 1-2 ms attack
    ringing four drifting sheet resonances per side, 60-760 a second, panned; big eave drops apart; check with
    a rain-only clip, `rt wav STYLE SEC FILE 80,0,0,0 FF`, for onset rate and spectrum),
    bubbles (gutters, downspout, eave drips) and a pour, wind (two swept state-variable band-passes, leaves), thunder
    (low noise, a few rolling swells, after a flash), cabin (fire crackle and roar, kettle simmer and whistle, through
    a door low-pass), a four-line FDN room, leveller. Mix: `P_MRAIN`, `P_MCHIME`, `P_MSTORM`, `P_MCABIN`, gain
    `(v/80)^3`; off silences the part and its room send. `TRIM_DB[]` evens the presets' long-run levels (within 4 dB,
    checked by the engine test).
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; that changes the saved project, so bump
  `PROJ_FORMAT` in `app/app.h` and carry the old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Porch/Chimes/Setup/Mix; the scene (sky with treeline and lightning, rain streaks, eave and
  drips, posts, rail, boards with the fire's light, lantern, kettle steam, the chimes swinging with glowing rods),
  header with the storm's phase, help cards, autosave (settings at a quiet moment, each preset's world at most
  hourly), screen reader.
- Project: `app/project.c` (format 1, magic "TROF"): settings per preset, the mix (global), every preset's world;
  anything else in the store gives the defaults; a world that fails `en_world_valid` is found fresh.
- Host checks/commands: `app/host.c` (`ff MIN`, `gust`, `thunder`, `kettle`, `storm`, `storeamb`, `worldN`...);
  scenarios in `tests/scenarios/`; engine tests `tests/host/roof_test.c`.
- Words for the screen reader: `app/words.tsv` (the url line is a placeholder; nothing is published yet).
- USB name "TIN ROOF FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
