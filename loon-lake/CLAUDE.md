# LOON LAKE

A northern lake from dusk to dawn, for the M-VAVE FM-1, on fm1-base: water, peepers and bullfrogs, loons calling on
the tones of the chord and a far loon answering with the lake's echo, over a slow warm drone. Built from GLASS HARP's
tree (from CAVE, FELT PIANO and AMB-1 Drift: Charles Vestal's AMB-1, MPL-2.0). Own engine and screen; AMB-1's
platform glue, knob strip, help cards and screen reader kept. Flashing goes through `../flasher` (its own safety
rules); releases are copied to `flasher/firmware/loon-lake/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/loon-lake && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/loonlake.fwsc` (identity FM-1_3100)
- `./build.sh --release X.Y` release `app/build/loonlake-X.Y.fwsc` (FM-1_31XXYYZZ); needs `docs/img/screen-loonlake.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/loon-lake/lt tests/host/loon_test.c app/dsp/loon.c -lm`,
  then `/tmp/loon-lake/lt` (tunings, chords, an hour per lake with every note checked against the chord, nights over
  a day, levels, events, keys, mix parts, cost). Also `lt dump LAKE MINUTES [N] [peeps]` (every chord, call and
  event: read it as a musician), `lt mix LAKE` (each part alone), `lt night LAKE`, `lt wav LAKE SEC FILE [MIX]`,
  `lt demos DIR` (one 20 s WAV per lake plus a 3 min listen)
- Engine cost: `app/build/bench/run.sh` times `en_render` on the host against AMB-1 Drift's busiest piece (Low
  Tide), both built and run the same way.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/loon.c` / `loon.h`. Runs the world inside the render (audio interrupt).
  - Lakes: `LAKES[]` (twelve): knob recipe, tonic, a pentatonic or just set in cents (no semitones), two chord
    paths of four (dusk/dawn and night, as set degrees), loon register, breeze, peeper and bullfrog strength, moon
    chance, echo time, chord length, answer and hull odds, screen look (`F_*`). Names follow
    `.claude-briefs/naming-rule.md`.
  - World `en_world_t` (saved, 64 bytes a lake): the night's clock (`EN_CYCLE` units; dusk, first stars, moonrise,
    deep night, before light, dawn), moonrise, breeze and its target, chord and path, event timers and counts.
  - Music: the drone holds the chord (bass root plus upper chord tones, common tones held across changes). Loon
    calls are curated shapes (wails, tremolos, a yodel, hoots) whose steps land on chord tones in the loon register;
    an exchange (call, far answer, sometimes a reply that cadences on the root or third) is planned whole on one
    chord, and the chord waits until the loons are quiet. Peepers sing chord tones high up, ten of them on slightly
    different periods so they phase; bullfrogs take the root or fifth.
  - Sound: loon voice (scoop, glide, vibrato, tremolo, a break between notes, breath), far loon low-passed and
    wetter; frogs (pulsed sines, saw into a resonator); water as two noise bands over a continuous bed swelled by
    laps, hull knocks as noise-excited resonators, bubbles, wind; a beaver slap (thump and splash, the frogs hush);
    an int16 echo line in the pool, a four-line FDN reverb, leveller. Mix: `P_MWATER`, `P_MLOONS`, `P_MFROGS`,
    `P_MDRONE`, gain `(v/80)^3`.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; that changes the saved project, so bump
  `PROJ_FORMAT` in `app/app.h` and carry the old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Lake/Air/Setup/Mix; the scene (sky by phase with stars and moon, treeline and reflection,
  moon path, the near and far loon, rings, reeds with peeper glows, each lake's extras), header with the chord, help
  cards, autosave (settings at a lull, each lake's world at most hourly), screen reader.
- Project: `app/project.c` (format 1, magic "LLAK"): settings per lake, the mix (global), every lake's world;
  anything else in the store gives the defaults; a world that fails `en_world_valid` is found fresh.
- Host checks/commands: `app/host.c` (`ff MIN`, `beaver`, `chorus`, `chord`, `storeamb`, `worldN`...); scenarios in
  `tests/scenarios/`; engine tests `tests/host/loon_test.c`.
- Words for the screen reader: `app/words.tsv`.
- USB name "LOON LAKE FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
