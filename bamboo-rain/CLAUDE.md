# BAMBOO RAIN

A Japanese garden in steady rain, with music that grows out of it, for the M-VAVE FM-1, on fm1-base. Built from GLASS
HARP 1.0's tree (from CAVE, FELT PIANO and AMB-1 Drift: Charles Vestal's AMB-1, MPL-2.0). Own engine and screen;
AMB-1's platform glue, knob strip, help cards and screen reader kept. Flashing goes through `../flasher` (its own
safety rules); releases are copied to `flasher/firmware/bamboo-rain/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/bamboo-rain && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/bamboorain.fwsc` (identity FM-1_3000)
- `./build.sh --release X.Y` release `app/build/bamboorain-X.Y.fwsc` (FM-1_30XXYYZZ); needs `docs/img/screen-bamboorain.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/bamboo-rain/bt tests/host/bamboo_test.c app/dsp/bamboo.c -lm`,
  then `/tmp/bamboo-rain/bt` (tunings, every tuned sound in the set, drips and strong melody notes on the chord, a
  day of weather, levels and their spread, peaks, rest, keys, mix parts, cost). Also `bt dump GARDEN MINUTES [SEED]`
  (every chord, phrase, note and event: read it as a musician), `bt hours GARDEN HOURS`, `bt levels` (each garden and
  each part's RMS), `bt rain` (wash against drops, how spiky the drops are), `bt wav GARDEN SEC FILE [MIX]`,
  `bt demos DIR`.
- Engine cost: `app/build/bench/run.sh` (local, git-ignored) times `en_render` against AMB-1 Drift's Low Tide, both
  built and run the same way.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/bamboo.c` / `bamboo.h`. Runs the world inside the render (audio interrupt).
  - Gardens: `TABLES[]` (twelve): knob recipe, tonic, a five-note set in cents (no semitones), two chord paths of four
    (dry and wet weather), melody instrument and a second one now and then, climate, the knock's degree, how often
    birds, frogs and carp, the screen's light and lantern, a level trim. Names follow `.claude-briefs/naming-rule.md`.
  - World `en_world_t` (saved): rain, its heading, the eaves' wetness, shower/lull/bell timers, the chord on its path,
    the spout's water, four drip spots (period, chord tone, octave).
  - Sound: struck two-pole resonators for every tuned strike (drips in the jar, koto, bowl bells, the knock, stalks,
    the temple bell); short sine chirps (plips on the pond, bubbles, a carp); one breathy flute voice; the warbler
    (segments of gliding sine); two tree frogs (buzzy pulse trains); `render_air`: the rain (a band-passed wash
    carrying most of the energy, many soft drops each a swell of noise through a short resonance of its own pitch and
    length, taps on the stones, a heavier drop now and then), the pipe's trickle and pour, the wind in the bamboo. A
    four-line FDN for the air, a leveller.
  - Mix: `P_MRAIN`, `P_MWATER`, `P_MBELLS`, `P_MGARDEN`, gain `(v/80)^3`; off silences the part and its sends.
  - Music: the chord moves every 40-80 s (never under a phrase). Phrases: a call kept for three phrases (stated,
    answered again, lifted), each answered; strong notes on chord tones, answers end on a stable one. Drips, the
    warbler's long note, the frogs and the stalks take chord tones; the knock and the bell the garden's tonic or fifth.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; that changes the saved project, so bump
  `PROJ_FORMAT` in `app/app.h` and carry the old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Garden/Space/Setup/Mix; the scene (sky with the garden's light, far hills and a temple hall
  with rings when the bell tolls, bamboo swaying with the wind, the eave dripping into the stone basin, the lantern,
  the spout filling, tipping and knocking, the pond with rain rings and the melody's notes rippling in their colours,
  the warbler, a frog, rain streaks), header with the chord, help cards, autosave (settings at a lull, each garden's
  world at most hourly), screen reader.
- Project: `app/project.c` (format 1, magic "BMBR"): settings per garden, the mix (global), every garden's world;
  anything else in the store gives the defaults; a world that fails `en_world_valid` is found fresh.
- Host checks/commands: `app/host.c` (`ff MIN`, `shower`, `lull`, `bell`, `bird`, `frogs`, `knock`, `storeamb`,
  `worldN`...); scenarios in `tests/scenarios/`.
- Words for the screen reader: `app/words.tsv`.
- USB name "BAMBOO RAIN FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
