# RAINFOREST CANOPY

A rainforest under tropical showers, played as music, for the M-VAVE FM-1, on fm1-base. Built from GLASS HARP 1.0's
tree (itself from CAVE, FELT PIANO and AMB-1 Drift: Charles Vestal's AMB-1, MPL-2.0). Own engine and screen; AMB-1's
platform glue, knob strip, help cards and screen reader kept. Flashing goes through `../flasher` (its own safety
rules); releases are copied to `flasher/firmware/rainforest-canopy/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/rainforest-canopy && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/rainforest.fwsc` (identity FM-1_2900)
- `./build.sh --release X.Y` release `app/build/rainforest-X.Y.fwsc` (FM-1_29XXYYZZ); needs `docs/img/screen-rainforest.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/rainforest-canopy/ct tests/host/canopy_test.c app/dsp/canopy.c -lm`,
  then `/tmp/rainforest-canopy/ct` (sets, chords, a day of weather, the music, loudness, events, keys, mix stems,
  cost), `ct dump PLACE MINUTES [1]` (every chord, drip, frog call and event: read it as a musician), `ct levels PLACE
  MINUTES` (30 s loudness over a long run), `ct stems PLACE` (each part's level, steaming and in a downpour),
  `ct wav PLACE SEC FILE [MIX]`, `ct demos DIR` (one 20 s WAV per place plus a 3 min listen)
- Engine cost: `app/build/bench/run.sh` times `en_render` on the host against AMB-1 Drift's busiest piece (Low Tide),
  both built and run the same way, three rounds.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/canopy.c` / `canopy.h`. Runs the world inside the render (audio interrupt).
  - Places: `TABLES[]` (thirteen): knob recipe, tonic, pentatonic set (major, minor, suspended, slendro, just major:
    no semitones, so every note fits every chord), chord path, time of day, climate (how wet), cycle length, frog
    pulse and chorus, marimba voice, river, trim. Names follow `.claude-briefs/naming-rule.md`.
  - Weather: phases STEAM, GATHER, POUR, EASE; rain in waves with sheets sweeping across; wetness soaks fast and
    dries slowly; the river follows the wet. World `en_world_t` (saved, under 60 bytes a place).
  - Rain (the Tin Roof approach): a filtered-noise wash carries the energy, plus hundreds of quiet drops a second when
    heavy, each a short noise envelope into shared two-pole leaf resonators. Noise is made once per block.
  - Frogs: a shared pulse grid; each frog has a rhythm (length, bitmask), a call type (peep, two-note, trill, tok,
    chuck) on a chord or set tone, bouts and rests; how many call follows the wet and the time of day.
  - Drips: eight leaves, each with a degree and its own period (they phase); a run down stacked leaves now and then;
    a marimba voice (three modes and a soft mallet). Pad: eight voices, common tones held across chord changes.
  - Forest: bird whistles answered further off, cicadas by day, crickets at night, the river, a far howler.
  - Mix: `P_MRAIN`, `P_MFROG`, `P_MDRIP` (drips and pad), `P_MFOREST`; off silences the part and its sends.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; that changes the saved project, so bump
  `PROJ_FORMAT` in `app/app.h` and carry the old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Canopy/Air/Setup/Mix; the scene (sky by time of day, far crowns and trunks, rain streaks in
  sheets, middle leaves swaying, red-eyed tree frogs whose throats glow in the note's colour as they call, near
  leaves, drops gathering and falling from the tips as they ring, steam after rain), header with the pad's chord,
  help cards, autosave (settings at a lull: no drip for 1.5 s and no frog calling; each place's world at most hourly),
  screen reader.
- Project: `app/project.c` (format 1, magic "RNFP"): settings per place, the mix (global), every place's world;
  anything else in the store gives the defaults; a world that fails `en_world_valid` is found fresh.
- Host checks/commands: `app/host.c` (`ff MIN`, `shower`, `clear`, `howl`, `bird`, `storeamb`, `worldN`...);
  scenarios in `tests/scenarios/`; engine tests `tests/host/canopy_test.c`.
- Words for the screen reader: `app/words.tsv`, `app/words.allow`.
- USB name "RAINFOREST FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
