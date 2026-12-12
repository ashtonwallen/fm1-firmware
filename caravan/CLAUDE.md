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
- Engine tests alone: `mkdir -p app/build/s && cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o app/build/s/ct tests/host/caravan_test.c app/dsp/caravan.c -lm`
  (WSL's /tmp may not survive between calls), then `ct` (the written music checked; every route at every stage:
  sound, in the maqam, peaks; who plays where; a fast hour of days; mix stems; cost), `ct dump STYLE MIN [HOUR [x]]`
  (every note and event, `x` adds the drums: read it as a musician; HOUR 100 is an oasis, 101 a storm), `ct long
  STYLE MIN [FILE]`, `ct wav STYLE SEC FILE [HOUR]`, `ct stages STYLE DIR`, `ct demos DIR`, `ct note KEY FILE` (one
  oud note), `ct solo STYLE STAGE PART FILE` (one mix part alone, 4 the desert), `ct prof` (with `-DEN_PROF
  -D_POSIX_C_SOURCE=199309L`: cost per part), `ct bench`
- `tests/host/analyze.py OUT.png a.wav ...` (uv, numpy, matplotlib): levels, band energies, centroid, a spectrogram
- Engine cost: `sh app/build/bench/run.sh` times AMB-1 Drift's Low Tide and CARAVAN's busiest stage the same way
  (app/build is gitignored: recreate it from this description if it is gone).

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/caravan.c` / `caravan.h`. Runs the world inside the render (audio interrupt).
  - Routes: `ROUTES[]` (twelve): knob recipe, two maqamat (day, evening), tonic, tempo, three iqa'at, climate (how
    stormy), sky. Maqamat in `MAQ[]` in cents (quarter tones), with a rest mask for phrase endings. Names follow
    `.claude-briefs/naming-rule.md`.
  - World `en_world_t` (64 bytes at most): the clock, days, the leg to the next oasis, oasis and storm timers,
    counts, the camels, which maqam. `en_stage_of` gives the stage: storm > night > first light > oasis > camp >
    heat > walking.
  - Music (1.1): written out, in a text notation parsed as it plays: degree (`-1` below the tonic, `7` the
    octave; a falling line takes the maqam's lower seventh), a duration letter (s e d q Q h H w: sixteenth to whole), `r` a
    rest, `|` a bar line (checked). `TUNES[]` (refrain R and two verses K1 K2, played R R K1 R K2 R, each with its
    iqa'), `FIG_*` walking figures (one bar of eight sixteenths), `GEST[family][kind]` taqasim gestures (open on
    the qarar, climb, rest on the ghammaz, a high reach, a qafla home). Maqam families: T (ghammaz on 3: Hijaz,
    Bayati, Kurd), P (on 4: Rast, Nahawand, Nikriz, Ajam, Hijazkar), S (Saba). `en_check_material()` checks bar
    lengths, endings and ranges. Ornaments are the player's (`line_add`): slides, turn graces, tremolo on long notes,
    heterophony between oud and ney. The conductor plays a plan of steps per scene (`plan_walk`, `plan_heat`,
    `plan_tune`, the storm) and free taqsim scenes at night (ney) and first light (oud). `LOOK[]` sets who plays and
    how loud at each stage. A scene change waits for a section to end, except a storm.
  - Drums: iqa'at as strings over sixteenths (`IQ_*`, sama'i thaqil 10/8 included), played with doum/tek/ka
    dynamics, ghost notes and fills at phrase ends; frame drum on the road, darbuka and riq at an oasis and camp.
  - Sound: oud (two Karplus-Strong strings a course, excited by a shaped quill push, a one-pole in the loop, the
    bridge's slope added, body filters), ney (breath through a bore comb, partials, a scoop and late vibrato), drums
    (modal resonators struck by short half-sine pulses plus noise bands, each voice decays over its longest mode),
    drone (tonic pair, fifth and octave sines that come and go), the desert (wind, sand in storms, steps, bells,
    fire with soft pops, water), an FDN room, leveller and tanh. Mix gain `(v/80)^3`.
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
