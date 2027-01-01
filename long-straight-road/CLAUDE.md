# LONG STRAIGHT ROAD

Long motorik pieces (one steady beat, guitars, organ, sequencer) for the M-VAVE FM-1, on fm1-base. Built from JUKE
JOINT's tree (Charles Vestal's AMB-1, MPL-2.0). Own engine and screen; AMB-1's platform glue, knob strip, help cards and
screen reader kept. Flashing goes through `../flasher` (its own safety rules); releases are copied to
`flasher/firmware/long-straight-road/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/long-straight-road && export PATH="$HOME/.venvs/fm1/bin:$PATH" PYTHON=~/.venvs/fm1/bin/python && <cmd>' | tr -d '\0'`
(put loops in a script file: the line passes through two shells).

- `./build.sh` dev package `app/build/longroad.fwsc` (identity FM-1_1400)
- `./build.sh --release X.Y` release `app/build/longroad-X.Y.fwsc` (FM-1_14XXYYZZ); needs `docs/img/screen-road.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `mkdir -p /tmp/long-straight-road && cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/long-straight-road/rt tests/host/road_test.c app/dsp/road.c -lm`,
  then `rt` (about two minutes). `rt songs` checks the written music, `rt dump PRESET SEED [1]` lists a piece note by
  note (1: the drums too), `rt plan PRESET SEED` its parts, `rt lengths` how long pieces run, `rt levels [SEC]`,
  `rt bench`, `rt role R PRESET SEED SEC FILE [SKIP]` one player alone, `rt demos DIR`. Compare `bench` with AMB-1
  Drift's Low Tide in the same run: the host is noisy.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- `app/dsp/road_songs.c`: everything written by hand. Figures for guitar, bass, sequencer and organ; 21 pieces (chords,
  three eight-bar harmonies, three lead lines, two tunes); nine plans (a piece's parts and what each player does in
  them). `rt songs` checks that bars add up and notes fit their chords.
- `app/dsp/road_band.c`: the arranger. `new_piece` picks a piece, plan and key, and stretches the plan to Length;
  `unit_plan` decides each eight bars; `moves` makes one small change inside long parts.
- `app/dsp/road.c`: voices (strings, lead, tune, organ, sequencer, bass, three drum kits), echo, room, bus, presets
  (`STYLES`). Filter settings are cached in `co` and worked out again only when a knob or the piece changes.
- Presets' slots are saved, so adding presets or parameters changes the project format.
- Mix: `P_GUITAR`..`P_DRUMS`, MIX_OFF (-30) to +6 dB; off silences the part and its sends. Global, saved.
- UI: `app/ui.c`. Pages Road/Sound/Setup/Mix; `draw_sky`, `draw_land`, `draw_roadside`, `draw_parts`; help cards,
  autosave, screen reader. `LOOK` holds the six palettes. `arrive()` seeds each power-on from the jitter of MASTER and
  the battery reading over the first frames and a saved count of starts.
- Project: `app/project.c` (format 1, magic "LSR1"); anything else in the store gives the defaults.
- Host checks and commands: `app/host.c` (`seed N`, `storeamb`, `storejunk`); scenarios in `tests/scenarios/`.
- Words for the screen reader: `app/words.tsv`.
- USB name "LONG ROAD FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
