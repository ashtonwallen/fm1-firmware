# CARAVAN

An endless desert crossing, played as music, for the M-VAVE FM-1, on fm1-base. A "world" firmware like NIGHT TRAIN
(a journey with its own clock and events), but slower. Built from GLASS HARP's tree (itself from CAVE, FELT PIANO and
AMB-1 Drift: Charles Vestal's AMB-1, MPL-2.0). Own engine and screen; AMB-1's platform glue, knob strip, help cards
and screen reader kept. Flashing goes through `../flasher` (its own safety rules); releases are copied to
`flasher/firmware/caravan/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/caravan && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/caravan.fwsc` (identity FM-1_2600)
- `./build.sh --release X.Y` release `app/build/caravan-X.Y.fwsc` (FM-1_26XXYYZZ); needs `docs/img/screen-caravan.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `mkdir -p /tmp/caravan && cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/caravan/ct tests/host/caravan_test.c app/dsp/caravan.c -lm`,
  then `/tmp/caravan/ct` (every route at every stage: sound, in the maqam, peaks; who plays where; a fast hour of
  days; mix stems; cost), `ct dump STYLE MIN [HOUR]` (every note and event: read it as a musician), `ct long STYLE MIN
  FILE`, `ct wav STYLE SEC FILE [HOUR]`, `ct stages STYLE DIR` (one WAV per stage), `ct demos DIR`
- `tests/host/analyze.py OUT.png a.wav ...` (uv, numpy, matplotlib): levels, band energies, centroid, a spectrogram
- Engine cost: `app/build/bench/` times AMB-1 Drift's Low Tide the same way, for comparison.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/caravan.c` / `caravan.h`. Runs the world inside the render (audio interrupt).
  - Routes: `ROUTES[]` (twelve): knob recipe, two maqamat (day, evening), tonic, tempo, three iqa'at, climate (how
    stormy), sky. Maqamat in `MAQ[]` in cents (quarter tones), with a rest mask for phrase endings. Names follow
    `.claude-briefs/naming-rule.md`.
  - World `en_world_t` (64 bytes at most): the clock, days, the leg to the next oasis, oasis and storm timers,
    counts, the camels, which maqam. `en_stage_of` gives the stage: storm > night > first light > oasis > camp >
    heat > walking.
  - Music: `BOOK[]` two-bar phrases in scale degrees (open, middle, high, cadence, descent), `OST[]` walking
    figures. The conductor plans per scene: walking (figure, call, answer), tunes (A A' B A, ney joins on the second
    A), taqsim (a free sayr that climbs and comes home). Lines (`line_t`) carry notes with ornaments (turns, tremolo,
    slides). A scene change waits for a phrase to end, except a storm.
  - Sound: oud (two Karplus-Strong strings a course, a one-pole in the loop, body filters), ney (breath, partials,
    delayed vibrato), drums (modal resonators on shared noise buses: thump, slap, buzz, jingles), drone (four saws),
    the desert (wind, sand steps, bells, fire, water), an FDN room, leveller and tanh. Mix gain `(v/80)^3`.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; that changes the saved project, so bump
  `PROJ_FORMAT` in `app/app.h` and carry the old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Caravan/Room/Setup/Mix (the Hour knob sets the clock in half hours); the scene (sky by hour,
  sun or moon, stars, far and near dunes scrolling at the pace, the camel string stepping with `en_walk` or kneeling,
  oasis palms and pool, tent and fire, storm haze); header with the maqam; help cards, autosave, screen reader.
- Project: `app/project.c` (format 1, magic "CRVN"): settings per route, Desert/Touch/mix (global), every route's
  journey.
- Host checks/commands: `app/host.c` (`ff MIN`, `storm`, `oasis`, `hour HHMM`, `storeamb`, `worldN`, `stage`,
  `clock`...); scenarios in `tests/scenarios/`.
- USB name "CARAVAN FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
