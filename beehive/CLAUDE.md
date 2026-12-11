# BEEHIVE

A beehive and its garden over the days and seasons, played as music, for the M-VAVE FM-1, on fm1-base. Built from
GLASS HARP 1.0's tree (itself from CAVE, FELT PIANO and AMB-1 Drift: Charles Vestal's AMB-1, MPL-2.0). Own engine and
screen; AMB-1's platform glue, knob strip, help cards and screen reader kept. Flashing goes through `../flasher` (its
own safety rules); releases are copied to `flasher/firmware/beehive/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/beehive && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/beehive.fwsc` (identity FM-1_4000)
- `./build.sh --release X.Y` release `app/build/beehive-X.Y.fwsc` (FM-1_40XXYYZZ); needs `docs/img/screen-beehive.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/beehive/ht tests/host/hive_test.c app/dsp/hive.c -lm`,
  then `/tmp/beehive/ht` (chord voicings and melody sets, every note in its set, worlds over a real day, levels,
  night, events, keys, mix stems, cost), `ht dump HIVE MINUTES [HOURS]` (every chord and note with its role, the
  events, the world every 5 minutes: read it as a musician; HOURS runs the world on first), `ht hours HIVE HOURS`
  (the world fast), `ht wav HIVE SEC FILE [MIX] [HOURS]`, `ht demos DIR` (one 20 s WAV per hive plus a 3 min listen)
- Engine cost: `app/build/bench/run.sh` times `en_render` on the host against AMB-1 Drift's busiest piece (Low Tide),
  both built and run the same way (the host is shared and noisy: run it a few times, compare the ratio).

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/hive.c` / `hive.h`. Runs the world inside the render (audio interrupt).
  - Hives: `HIVES[]` (twelve): knob recipe, key, mode, tempo, five hand-voiced chords (six hum notes, bass first, and
    a melody set as a pitch-class mask: no semitone inside it, none a semitone above a hum note; the test checks),
    the flower that brings each chord (species, bloom peak, half width, in 256ths of the year), where its year and
    day begin, the colony at first, climate, wind, place (the screen's palette). Names follow
    `.claude-briefs/naming-rule.md` (no name used elsewhere in the repo).
  - World `en_world_t` (saved, under 140 bytes a hive): hive time (a day is 86400 hive seconds, a year 8 days; the
    Day knob sets how long a day takes), colony and honey, rain and cold spells, event timer, counts, planted flowers.
  - Music: modes INSIDE (the hum alone, the comb singing now and then), FORAGE (flight phrases out and home on the
    chord's set), DANCE (a scout's motif from `MOTIF[]`, repeated with the waggle, alternating sides, ending on a
    stable note; the chord moves to her flower's), RECRUIT (the colony takes the figure up: in augmentation as
    glides, then quoted in phrases), SWARM (the hum rises and lifts away, piping, then a smaller colony). The chord
    is picked by bloom (squared), a pull toward home and planted flowers. Everything runs on a half-beat scheduler at
    the hive's tempo times Pace; `later()` queues notes.
  - Sound: the hum (six voices of PolyBLEP saws, the low three with a beating twin, through a state-variable low-pass
    whose cutoff follows how busy the hive is, flutter and breath), flights (sine and octave with a wing flutter on
    the pitch, gliding), the dance (a modal mallet with a 13 Hz waggle tremolo), the garden (breeze, birds by day,
    rain, crickets on warm nights), a four-line FDN room, leveller and a soft clip. Mix: `P_MHUM`, `P_MFLIGHT`,
    `P_MDANCE`, `P_MGARDEN`, gain `(v/80)^3`.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; that changes the saved project, so bump
  `PROJ_FORMAT` in `app/app.h` and carry the old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Hive/Air/Season/Mix; the scene (the hive cut away: comb with honey, pollen and brood, bees at
  work, the dancer and her run, queen cells; the garden outside with the sky by the hive's time of day, sun or moon,
  hedge and grass by season and place, the five flowers by bloom, planted ones in front, foragers on their curves,
  rain, a swarm cloud), header with the chord, the strip (season, flower, time), help cards, autosave (settings at a
  lull, each hive's world at most hourly), screen reader (chord names spelled out by `sp_chord`).
- Project: `app/project.c` (format 1, magic "BHIV"): settings per hive, the mix (global), every hive's world;
  anything else in the store gives the defaults; a world that fails `en_world_valid` is found fresh.
- Host checks/commands: `app/host.c` (`ff MIN`, `swarm`, `pipe`, `shower`, `cold`, `storeamb`, `worldN`, `mode`,
  `planted`...); scenarios in `tests/scenarios/`; engine tests `tests/host/hive_test.c`.
- Words for the screen reader: `app/words.tsv` (the url line is a placeholder; nothing is published yet).
- USB name "BEEHIVE FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
