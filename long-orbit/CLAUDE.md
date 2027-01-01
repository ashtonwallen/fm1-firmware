# LONG ORBIT

An ambient generator shaped by a comet's orbit, for the M-VAVE FM-1, on fm1-base. Built from NIGHT FLIGHT's tree (from
KANKYO, FELT PIANO and AMB-1 Drift: Charles Vestal's AMB-1, MPL-2.0), with MURMURATION's version of the UI. Own engine,
music, picture and presets; AMB-1's platform glue, knob strip, help cards and screen reader kept. Flashing goes through
`../flasher` (its own safety rules); releases are copied to `flasher/firmware/long-orbit/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/long-orbit && export PATH="$HOME/.venvs/fm1/bin:$PATH" PYTHON=~/.venvs/fm1/bin/python && <cmd>' | tr -d '\0'`
(put loops in a script file: the line passes through two shells).

- `./build.sh` dev package `app/build/longorbit.fwsc` (identity FM-1_15200)
- `./build.sh --release X.Y` release `app/build/longorbit-X.Y.fwsc` (FM-1_152XXYYZZ); needs `docs/img/screen-longorbit.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests, four at a time, one to five minutes
  depending on the machine (run `./build.sh` first for the update path)
- The music alone: `cc -O1 -std=c99 -Iapp/dsp -o app/build/sc tests/host/score_test.c && app/build/sc [print]`
- The engine alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o app/build/t tests/host/orbit_test.c app/dsp/orbit.c -lm`,
  then `app/build/t [pure|harmony|openings|long [A B]|mix|play]`, `dump PRESET SEED [MIN [FROM N]]` (a lap, a block a
  line: what it is made of, its chords, every note but the tail's), `openings PRESET`, `parts PRESET` (each part's level
  at each stage), `solo INST FILE [PRESET]`, `wav PRESET SEED PLACE SEC FILE [PART]`, `demos DIR`, `bench [PRESET]`

`/tmp` in WSL is emptied whenever WSL restarts, so keep test programs in `app/build/` (git-ignored). CPU timings there
are noisy: alternate runs on one core and take the quickest.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Music: `app/dsp/score.h`, all hand-written. `SUITES` are ten sets of chords (two open notes far out, four chords for
  the middle distance, eight near the star) with four fragments for far out, the line that leads to the theme, and the
  theme. Also the tail's patterns (six kinds, four levels, two of each) and the planets' eight phrases. `score_test`
  holds every line against the chord under it. Times are in half beats (eighth notes).
- Engine: `app/dsp/orbit.c` / `orbit.h` (the header describes the parts and the five stages).
  - `en_kepler()` solves the orbit; `en_near_of()` turns a place on the lap into nearness, 0 to 1, which sets everything.
  - `write_block()` writes four bars at a time into the event list. `FALL_*`, `BRIGHT_*`, `CLOSE_*` and `FAR_*` say what
    each passage is made of (the key is above them). The key goes up in the passage that crosses the closest point.
  - `new_lap()` picks the next suite, a key near the last, and where the planets are. `en_visit()` is the power-on.
  - Presets: `STYLES`. Presets' slots are saved, so adding presets or parameters changes the project format.
- Mix: `P_PAD`..`P_DEEP`, MIX_OFF (-30) to +6 dB; off gates the part and its sends. Global, saved, as Lap and Keys are.
- Picture: `app/scene.c` (part of ui.c's unit): light added to black with a small dither. `look()` works out the view
  once a frame, `planets_hear()` lights the planets, `scene()` draws. The full-screen picture is drawn in two halves.
- UI: `app/ui.c`. Pages Orbit/Sound/Setup/Mix, the header, the caption, help cards, autosave, screen reader. ALGORITHM
  moves `ui.wind_u`, and `wind()` sends the comet there once the knob has rested. The picture fills the screen after
  `FULL_AFTER` without a touch. `arrive()` seeds each power-on from the jitter of MASTER and the battery reading over the
  first frames and a saved count of starts, then calls `en_visit(seed)`.
- Project: `app/project.c` (format 1, magic "LORB"); anything else in the store gives the defaults.
- Host checks/commands: `app/host.c` (`seed N`, `place N` in thousandths of a lap, `storeamb`, `storekankyo`,
  `storejunk`); scenarios in `tests/scenarios/`.
- Words for the screen reader: `app/words.tsv`.
- USB name "LONG ORBIT FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
- Memory: the pool has about 12 KB left, RAM about 45 KB.

## State

1.0 is built and its tests pass. The release is in `flasher/firmware/long-orbit/1.0/`, the demo clips in
`demos/long-orbit/`. It has not been listened to on an FM-1 yet, and the browser build was not tested (no emcc here).

Whole-simulator CPU, drawing included, against NIGHT FLIGHT's in the same run: about a fifth less for most of the lap,
about a fifth more in the few minutes round the closest point. The engine alone is under AMB-1 Drift's Low Tide with
every preset.
