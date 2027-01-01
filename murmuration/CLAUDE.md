# MURMURATION

A flock of starlings whose shape is the chord, for the M-VAVE FM-1, on fm1-base. Built from NIGHT FLIGHT's tree (from
KANKYO, FELT PIANO and AMB-1 Drift: Charles Vestal's AMB-1, MPL-2.0). Own engine, picture and presets; AMB-1's platform
glue, knob strip, help cards and screen reader kept. Flashing goes through `../flasher` (its own safety rules); releases
are copied to `flasher/firmware/murmuration/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/murmuration && export PATH="$HOME/.venvs/fm1/bin:$PATH" PYTHON=~/.venvs/fm1/bin/python && <cmd>' | tr -d '\0'`
(put loops in a script file: the line passes through two shells).

- `./build.sh` dev package `app/build/murmuration.fwsc` (identity FM-1_1300)
- `./build.sh --release X.Y` release `app/build/murmuration-X.Y.fwsc` (FM-1_13XXYYZZ); needs `docs/img/screen-murmuration.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `mkdir -p /tmp/murmuration && cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/murmuration/ft tests/host/flock_test.c app/dsp/flock.c -lm`,
  then `/tmp/murmuration/ft` (about two minutes), `ft dump PRESET SEED [N]` (an evening, a chord a line: its figure,
  ladder and glassy notes), `ft trace PRESET SEED SECS` (the flock's measures), `ft openings PRESET`, `ft parts PRESET`,
  `ft solo DIR`, `ft demos DIR`, `ft bench` (compare with AMB-1 Drift's Low Tide in the same run, the host is noisy)

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/flock.c` / `flock.h` (the header describes the parts).
  - The flock flies in the engine, in the audio interrupt. 140 birds in ten sections; each section carries a voice. `listen()`
    measures the sections and moves the voices along the chord's ladder; the screen draws the same birds (`EN_BIRD`).
  - Hand-written material: `CH` (137 chords: a ladder of 6 to 10 notes, which of them the flock gathers on, and the glassy
    notes' pentatonic), `SUITES` (ten sets of chord passes), `THEMES`, `RUNS`, `LONES`, `PULSES`.
  - `FIGS` are the flock's figures: four shapes a breath, from one gathering to the next. `FLY` says which follow which.
  - The chord changes in `turn()`, while the flock is gathered; the tests fail if it is ever stretched then.
  - Presets: `STYLES`. Presets' slots are saved, so adding presets or parameters changes the project format.
- Mix: `P_FLOCK`..`P_WINGS`, MIX_OFF (-30) to +6 dB; off gates the part and its sends. Global, saved.
- Picture: `app/scene.c` (part of ui.c's unit). The sky is kept in the pool (96000 bytes) and repainted a few rows a frame;
  `EVES` are the evenings' colours and `EVE_OF` says which preset has which. `birds_look()` takes the birds once a frame.
- UI: `app/ui.c`. Pages Flock/Sound/Setup/Mix, the header, the caption, help cards, autosave, screen reader. The picture
  fills the screen after `FULL_AFTER` without a touch. `arrive()` seeds each power-on from the jitter of MASTER and the
  battery reading over the first frames and a saved count of starts, then calls `en_visit(seed)`.
- Project: `app/project.c` (format 1, magic "MURM"); anything else in the store gives the defaults.
- Host checks/commands: `app/host.c` (`seed N`, `storeamb`, `storekankyo`, `storejunk`); scenarios in `tests/scenarios/`.
- Words for the screen reader: `app/words.tsv`.
- USB name "MURMURATION FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
- Memory: the pool has about 17 KB left, RAM about 30 KB.

## State

1.0 is built and its tests pass. It has not been listened to on an FM-1 yet.
