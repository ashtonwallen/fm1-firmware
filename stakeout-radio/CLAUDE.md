# STAKEOUT RADIO

Funk in the style of 1970s cop shows and crime films for the M-VAVE FM-1, on fm1-base. Built from HIGH NOON RADIO's tree
(Charles Vestal's AMB-1, MPL-2.0). Own engine and screen; AMB-1's platform glue, knob strip, help cards and screen
reader kept. Flashing goes through `../flasher` (its own safety rules); releases are copied to
`flasher/firmware/stakeout-radio/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/stakeout-radio && export PATH="$HOME/.venvs/fm1/bin:$PATH" PYTHON=~/.venvs/fm1/bin/python && <cmd>' | tr -d '\0'`
(put loops in a script file: the line passes through two shells. WSL's `/tmp` is emptied when its VM stops.)

- `./build.sh` dev package `app/build/stakeout.fwsc` (identity FM-1_15600)
- `./build.sh --release X.Y` release `app/build/stakeout-X.Y.fwsc` (FM-1_156XXYYZZ); needs `docs/img/screen-wide.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `mkdir -p /tmp/stakeout-radio && cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/stakeout-radio/st tests/host/stake_test.c app/dsp/stake.c -lm`,
  then `st`. `st songs` checks the written music, `st dump PRESET SEED [1]` what a tune plays (1: the drums too),
  `st notes PRESET SEED` the same as raw notes, `st plan PRESET SEED` its parts, `st lengths`, `st levels [SEC]`,
  `st parts` how loud each mix part is, `st bench`, `st demos DIR`. The rest (`role`, `lead`, `voice`, `key`, `hit`)
  play one thing alone into a WAV: see the top of `stake_test.c`. Compare `bench` with AMB-1 Drift's Low Tide in the
  same run: the host is noisy.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division. The build's register
check takes colours that start 0x04 or 0x05 for addresses: pick another shade.

## Where things are

- `app/dsp/stake_tunes.c`: everything written by hand. `QUAL` is the chords and how each player holds them. 14 tunes,
  each with its chords (`H_A` the theme's, `H_B` the bridge's, `H_R` the riff's), nine lines (theme, bridge, two
  written solos, a string line, answers, a riff, two bass lines), the brass hits and one groove of 2 or 4 bars for the
  drums, congas, guitar with its pedal, clavinet and electric piano. Then the plans: a tune's parts and what each
  player does in them. The notation is described above the tunes.
- `app/dsp/stake_presets.c`: the presets: knobs, tunes, plans, who plays first, second and the solo, colours, level trim
  (tenths of a dB).
- `app/dsp/stake_band.c`: the arranger. Picks a tune, plan and key, fits the plan to Length (`fit`), sets up each eight
  bars (`part_plan`) and writes the players' parts a bar at a time. Held chords move out of the tune's way
  (`give_way`). Solos take turns and never go to the strings or the brass (`soloist`).
- `app/dsp/stake.c`: the voices, the effects, the bus. Most voices run at half the sample rate (22050 Hz); the drums at
  the full one.
  - Guitar: plucked strings into a wah filter that follows the groove's pedal line, one sweep to a stroke. `x` is only
    the scratch of stopped strings.
  - Clavinet and electric piano go through the phaser. Flute: wavetables with breath noise. Strings: a section lane for
    each chord note and two for a line. Brass: trumpet with a tenor an octave below.
- Mix: `P_GROOVE`..`P_RHYTHM`, MIX_OFF (-30) to +6 dB; off silences the part and its sends. Groove is the guitar, the
  clavinet and the electric piano behind the tune; Lead whoever has the tune or the answers; Band the strings and brass
  behind it; Rhythm the bass, drums and congas. Global, saved.
- Presets' slots are saved, so adding presets or parameters changes the project format.
- UI: `app/ui.c`. Pages Tune/Sound/Setup/Mix. `picture` draws one of seven views (`F_CITY`...) seen from the driver's
  seat (`inside`), cut on each new phrase (`en_phrase`), the city at the start and the end. `windows_now` lights the
  windows: how many by how full the band is, flickers from the guitar, clavinet, electric piano and brass, a floor for
  the tune's note. The bass sends cars past, the snare lights the brake
  lights and swings the dice, the strings light the sky. The traffic light is
  green, amber in a part's last bar, and red in a breakdown, at the end, on hold and when paused. `LOOK` holds a palette
  for each preset. `arrive()` seeds each power-on from the jitter of MASTER and the battery reading over the first
  frames and a saved count of starts.
- Project: `app/project.c` (format 1, magic "STK1"); anything else in the store gives the defaults.
- Host checks and commands: `app/host.c` (`seed N`, `shotis N`, `storeamb`, `storejunk`); scenarios in
  `tests/scenarios/`.
- Words for the screen reader: `app/words.tsv`.
- USB name "STAKEOUT FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.

## State

1.0 is built and in `flasher/firmware/stakeout-radio/1.0/`, with all tests passing except the browser build, which needs
emcc and was skipped. Nobody has listened to it or run it on an FM-1 yet.
