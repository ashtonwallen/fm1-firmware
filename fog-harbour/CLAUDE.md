# FOG HARBOUR

A harbour mouth in fog (tuned bell buoys, foghorns, a pad, water), played as music, for the M-VAVE FM-1, on fm1-base.
Built from WIND ORGAN 1.0's tree (from GLASS HARP, CAVE, FELT PIANO and AMB-1 Drift: Charles Vestal's AMB-1, MPL-2.0).
Own engine and screen; AMB-1's platform glue, knob strip, help cards and screen reader kept. Flashing goes through
`../flasher` (its own safety rules); releases are copied to `flasher/firmware/fog-harbour/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/fog-harbour && export PATH="$HOME/.venvs/fm1/bin:$PATH" PYTHON=~/.venvs/fm1/bin/python && <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/fogharbour.fwsc` (identity FM-1_2200)
- `./build.sh --release X.Y` release `app/build/fogharbour-X.Y.fwsc` (FM-1_22XXYYZZ); needs `docs/img/screen-fogharbour.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `mkdir -p /tmp/fog-harbour && cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/fog-harbour/ht tests/host/harbour_test.c app/dsp/harbour.c -lm`,
  then `/tmp/fog-harbour/ht` (several minutes), `ht dump PRESET MINUTES [SEED [FOG]]` (every chord, horn, bell and
  chime: read it as a musician), `ht openings PRESET`, `ht parts PRESET SECONDS`, `ht wav PRESET SEC FILE [SEED [MIX]]`,
  `ht demos DIR` (a 3 min listen and one 20 s WAV per preset), `ht bench` (cost at the busiest moments; compare with
  AMB-1 Drift's Low Tide in the same run, the host is noisy)

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/harbour.c` / `harbour.h` (the header describes the parts). Runs the world inside the render (audio
  interrupt). Presets: tonic, near key, mode, eight hand-voiced chords, six buoy bells, written chime phrases, recipe.
- World `en_world_t` (saved, at most 64 bytes a preset): minutes, the fog and where it heads, the place in the form, key.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; that changes the saved project, so bump
  `PROJ_FORMAT` in `app/app.h` and carry the old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Harbour/Sound/Setup/Mix; the scene (light by preset, buoys, horns, fog banks as thick as the
  engine's fog), help cards, autosave, screen reader. `arrive()` seeds each power-on from the jitter of MASTER and the
  battery reading over the first frames, the minutes played and a saved count of starts, then calls `en_visit(seed)`.
- Project: `app/project.c` (format 1, magic "FOGH"); anything else in the store gives the defaults.
- Host checks/commands: `app/host.c` (`seed N`, `ff MIN`, `thick`, `clear`, `boat`, `gull`, `slack`, `storeamb`...);
  scenarios in `tests/scenarios/`.
- Words for the screen reader: `app/words.tsv`.
- USB name "FOG HARBOUR FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
