# NIGHT FLIGHT

A window seat after midnight (pads, an electric piano, city lights that play as they pass), for the M-VAVE FM-1, on
fm1-base. Built from KANKYO's tree (from FELT PIANO and AMB-1 Drift: Charles Vestal's AMB-1, MPL-2.0). Own engine and
screen; AMB-1's platform glue, knob strip, help cards and screen reader kept. Flashing goes through `../flasher` (its own
safety rules); releases are copied to `flasher/firmware/night-flight/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/night-flight && export PATH="$HOME/.venvs/fm1/bin:$PATH" PYTHON=~/.venvs/fm1/bin/python && <cmd>' | tr -d '\0'`
(put loops in a script file: the line passes through two shells).

- `./build.sh` dev package `app/build/nightflight.fwsc` (identity FM-1_2100)
- `./build.sh --release X.Y` release `app/build/nightflight-X.Y.fwsc` (FM-1_21XXYYZZ); needs `docs/img/screen-nightflight.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `mkdir -p /tmp/night-flight && cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/night-flight/ft tests/host/flight_test.c app/dsp/flight.c -lm`,
  then `/tmp/night-flight/ft` (about five minutes), `ft dump PRESET SEED [N]` (a flight a line a block; `~` marks the
  grid; given N, everything in the first N blocks), `ft openings PRESET`, `ft parts PRESET`, `ft demos DIR`, `ft bench`
  (compare with AMB-1 Drift's Low Tide in the same run, the host is noisy)

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/flight.c` / `flight.h` (the header describes the parts).
  - A flight is a route of legs; its plan is a string of letters, one a four-bar block (`write_block`): `.` nothing, `h`
    hamlet, `v` lone lights, `t` `u` towns, `s` coast road, `l` a long lead line, `AaBC` a city, `L M` the lead sings,
    `g G` grid, `c` a rolled chord, `f` a free figure, `Z` the arrival. Blocks are written one ahead.
  - Hand-written material: `THEMES`, `LONG`, `GRIDS`, `FIELDS` (chord sets, each with one pentatonic that sits on all of
    its chords; the test checks every note against its chord).
  - `EN_LIGHT` and `EN_TOWN` carry what is coming to the screen: a light sounds when it reaches the wing.
  - Presets: `STYLES`. Presets' slots are saved, so adding presets or parameters changes the project format.
- Mix: `P_PAD`..`P_CABIN`, MIX_OFF (-30) to +6 dB; off gates the part and its sends. Global, saved.
- UI: `app/ui.c`. Pages Flight/Sound/Setup/Mix; `draw_window` (sky, sea, peaks, cloud, lights, wing), `draw_route`, help
  cards, autosave, screen reader. `arrive()` seeds each power-on from the jitter of MASTER and the battery reading over
  the first frames and a saved count of starts, then calls `en_visit(seed)`, which joins a flight along its way.
- Project: `app/project.c` (format 1, magic "FLGT"); anything else in the store gives the defaults.
- Host checks/commands: `app/host.c` (`seed N`, `storeamb`, `storekankyo`, `storejunk`); scenarios in `tests/scenarios/`.
- Words for the screen reader: `app/words.tsv`.
- USB name "NIGHT FLIGHT FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
