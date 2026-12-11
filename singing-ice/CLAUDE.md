# SINGING ICE

A frozen lake at night whose ice sings in tuned phrases, for the M-VAVE FM-1, on fm1-base. Built from GLASS HARP
1.0's tree (itself from CAVE, FELT PIANO and AMB-1 Drift: Charles Vestal's AMB-1, MPL-2.0). Own engine and screen;
AMB-1's platform glue, knob strip, help cards and screen reader kept. Flashing goes through `../flasher` (its own
safety rules); releases are copied to `flasher/firmware/singing-ice/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/singing-ice && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/singingice.fwsc` (identity FM-1_2700)
- `./build.sh --release X.Y` release `app/build/singingice-X.Y.fwsc` (FM-1_27XXYYZZ); needs `docs/img/screen-singingice.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path;
  put `~/.venvs/fm1/bin` on PATH so the host build finds Pillow)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/singing-ice/it tests/host/ice_test.c app/dsp/ice.c -lm`,
  then `/tmp/singing-ice/it` (tunings, chords, every note in the set and the strong ones on the chord, worlds over a
  day, levels and their spread across presets, events, keys, mix parts, cost), `it dump PRESET MINUTES [SEED]`
  (every chord and ice note with the events: read it as a musician; `dump2` adds the drone, pad and glints),
  `it hours PRESET HOURS`, `it wav PRESET SEC FILE [MIX] [EVENT]`, `it levels [MIN]`, `it mix PRESET`,
  `it demos DIR` (one 20 s WAV per preset plus a 3 min listen)
- Engine cost: the test prints ns/frame per preset; compare with AMB-1 Drift's Low Tide built and run the same way
  (`app/build/bench/`, not tracked).

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/ice.c` / `ice.h`. Runs the world inside the render (audio interrupt).
  - Presets: `TABLES[]` (thirteen): knob recipe, tonic, tuning set in cents (no semitones), two chord paths (mild and
    cold, three tones each), the lowest pew, chord length, climate (cold), windiness, skaters, auroras, echo time,
    sky, level trim. Names follow `.claude-briefs/naming-rule.md` (no name used elsewhere in the repo).
  - World `en_world_t` (saved, under 64 bytes a preset): the cold and the wind and where they head, the chord's place
    and path, the events' clocks and counts. The cold drives how much the ice sings and which path the chords take.
  - Music: phrases (a boom perhaps, a call from `CALL[]` over the pews' notes starting on a chord tone, an answer from
    `ANSWER[]` ending on one, often from the far shore), solitary booms and groans on the root or fifth, tinkles in the
    hardest cold, star glints. The chord waits while the ice sings.
  - Sound: pews (a sine and its fading octave falling onto the note, then ringing), booms (a tuned drop with a low
    noise thud, panning across), groans (two-operator FM settling up onto the note), held tones for the drone and
    the pad (crossfading per note as the chord moves), the air (wind: low rush, breathy band, faint hiss; skater
    strokes), a mono echo with two taps (the far shore), a four-line FDN (the lake), leveller. Mix: `P_MICE`,
    `P_MAIR`, `P_MDRONE`, `P_MSKY`, gain `(v/80)^3`.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; that changes the saved project, so bump
  `PROJ_FORMAT` in `app/app.h` and carry the old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Ice/Space/Setup/Mix; the scene (sky turning about the pole with the preset's time, Milky
  Way, aurora curtains, the far shore's spruces, the ice with its cracks lighting in the note's colour as they sing,
  a skater, blown crystals), header with the chord, help cards, autosave (settings at a lull, each preset's world at
  most hourly), screen reader.
- Project: `app/project.c` (format 1, magic "SICE"): settings per preset, the mix (global), every preset's world;
  anything else in the store gives the defaults; a world that fails `en_world_valid` is found fresh.
- Host checks/commands: `app/host.c` (`ff MIN`, `aurora`, `snap`, `skater`, `storeamb`, `worldN`...); scenarios in
  `tests/scenarios/`; engine tests `tests/host/ice_test.c`.
- Words for the screen reader: `app/words.tsv`.
- USB name "SINGING ICE FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
