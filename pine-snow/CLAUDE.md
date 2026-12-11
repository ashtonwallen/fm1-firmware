# PINE SNOW

A pine forest during snowfall, played as music, for the M-VAVE FM-1, on fm1-base. Built from GLASS HARP 1.0's tree
(from CAVE, FELT PIANO and AMB-1 Drift: Charles Vestal's AMB-1, MPL-2.0). Own engine and screen; AMB-1's platform
glue, knob strip, help cards and screen reader kept. Flashing goes through `../flasher` (its own safety rules);
releases are copied to `flasher/firmware/pine-snow/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/pine-snow && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/pinesnow.fwsc` (identity FM-1_3300)
- `./build.sh --release X.Y` release `app/build/pinesnow-X.Y.fwsc` (FM-1_33XXYYZZ); needs `docs/img/screen-pinesnow.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/pine-snow/st tests/host/snow_test.c app/dsp/snow.c -lm`,
  then `/tmp/pine-snow/st` (presets, chords, sets, the music, worlds over a day, levels, events, keys, mix, cost),
  `st dump STYLE MINUTES [SEED]` (every chord, melody note, bell and event: read it as a musician), `st hours STYLE N`
  (the weather over hours), `st wav STYLE SEC FILE [MIX]`, `st demos DIR`, `st stems` (each mix part's level alone)
- Engine cost: `app/build/bench/run.sh` (git-ignored) times `en_render` against AMB-1 Drift's Low Tide, both built and
  run the same way, best of three.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/snow.c` / `snow.h`. Runs the world inside the render (audio interrupt).
  - Presets: `PRE[]` (twelve): knob recipe, key, mode and pentatonic set (pitch-class bits), two chord paths of four
    hand-voiced, voice-led four-note chords (clear / snowing), chord length, melody presence and range, bell range
    and type, melody voice (bowed..breathy), pad detune, the hour it centres on and its swing, climate, wind, creek,
    who lives there (owl, raven, deer, creaks). Names follow `.claude-briefs/naming-rule.md`.
  - World `en_world_t` (saved, 40 bytes a place): snowfall and its heading, snow on the branches, flurry and
    clearing timers, the light's swing phase, counters.
  - Music: passages (the path walked twice, ending on its first chord, then a gap where the pad drifts out). Lines
    hold common tones and crossfade the rest. In the second round, maybe a melody (call over two chords, answer over
    two; chord tones on the changes). Bells: from the set, never a minor ninth over a chord tone (`fits`), mostly
    chord tones; a short cascade in gusts.
  - Sound: pad (two detuned sines, octave, twinkling twelfth), modal bells, the melody voice (harmonics + breath,
    slurred, vibrato), wind (two SVF band-passes on noise), creek (low gurgle + bubbles, muffled), owl (tuned to a
    chord tone), raven, creak (stick-slip into a resonance), deer steps, hush, slides (sift then whump), FDN room,
    leveller. Buses per mix part; `P_MPAD` (pad and melody), `P_MFLAKE`, `P_MFOREST`, `P_MSNOW`, gain `(v/80)^3`.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; that changes the saved project, so bump
  `PROJ_FORMAT` in `app/app.h` and carry the old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Pines/Air/Setup/Mix; the scene (sky by light and weather, stars, a horizon glow with the pad,
  far and near pines with snow by the branch load, ground, creek, falling snow, bell flakes, slides, owl eyes, raven,
  deer), header with the chord, info line (key, snow, time), help cards, autosave, screen reader.
- Project: `app/project.c` (format 1, magic "PNSN"): settings per place, the mix (global), every place's world.
- Host checks/commands: `app/host.c` (`ff MIN`, `flurry`, `clear`, `owl`, `raven`, `deer`, `slide`, `creak`,
  `storeamb`...); scenarios in `tests/scenarios/`.
- USB name "PINE SNOW FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
