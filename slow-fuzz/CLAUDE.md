# SLOW FUZZ

Shoegaze and dream pop for the M-VAVE FM-1, on fm1-base. Built from JUKE JOINT's tree (Charles Vestal's AMB-1,
MPL-2.0), with the app layer as in LONG STRAIGHT ROAD. Own engine and screen; AMB-1's platform glue, knob strip, help
cards and screen reader kept. Flashing goes through `../flasher` (its own safety rules); releases are copied to
`flasher/firmware/slow-fuzz/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/slow-fuzz && export PATH="$HOME/.venvs/fm1/bin:$PATH" PYTHON=~/.venvs/fm1/bin/python && <cmd>' | tr -d '\0'`
(put loops in a script file: the line passes through two shells).

- `./build.sh` dev package `app/build/slowfuzz.fwsc` (identity FM-1_15400)
- `./build.sh --release X.Y` release `app/build/slowfuzz-X.Y.fwsc` (FM-1_154XXYYZZ); needs `docs/img/screen-wall.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `mkdir -p /tmp/slow-fuzz && cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/slow-fuzz/ft tests/host/fuzz_test.c app/dsp/fuzz.c -lm`,
  then `ft`. `ft songs` checks the written music, `ft dump PRESET SEED [1]` lists a song note by note (1: the drums
  too), `ft plan PRESET SEED` its parts, `ft lengths`, `ft levels [SEC]`, `ft parts` how loud each mix part is,
  `ft bench`, `ft role R PRESET SEED SEC FILE [SECTION]` one player alone, `ft key SOUND NOTE SEC FILE` one key,
  `ft hit KIT LETTER FILE` one drum, `ft demos DIR`. Compare `bench` with AMB-1 Drift's Low Tide in the same run: the
  host is noisy.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- `app/dsp/fuzz_songs.c`: everything written by hand. Picking, strumming and drum figures; 17 songs (chords for verse,
  chorus, break and outro, the tunes, the bass lines); ten plans (a song's parts and what each player does in them).
- `app/dsp/fuzz_presets.c`: the presets: knobs, kit, songs, plans, the screen's colours, a level trim (tenths of a dB).
- `app/dsp/fuzz_band.c`: the arranger. Picks a song, plan and key, stretches the plan to Length, plays it part by part.
- `app/dsp/fuzz.c`: the voices, the effects, the bus. The wall, voice, clean and slide guitars and all the effects run
  at half the sample rate (22050 Hz); the drums and the bass at the full one.
- The wall: twelve wavetable strings, six a side. Each side's low and high strings go through their own soft
  saturation, low-passed before and after, then a speaker filter and a slow chorus. `arm()` is the tremolo arm: the
  chord dips just before it is struck again. Saturating single strings or the whole chord at once sounds like buzz.
- Bloom is a reverse-like swell: each strum comes back growing over a beat, then stops.
- Presets' slots are saved, so adding presets or parameters changes the project format.
- Mix: `P_FUZZ`..`P_DRUMS`, MIX_OFF (-30) to +6 dB; off silences the part and its sends. Global, saved.
- UI: `app/ui.c`. Pages Song/Sound/Setup/Mix; `draw_wash` (soft blobs on a coarse net, spread between the points and
  dithered), `draw_parts`; help cards, autosave, screen reader. `LOOK` holds a palette for each preset. `arrive()` seeds
  each power-on from the jitter of MASTER and the battery reading over the first frames and a saved count of starts.
- Project: `app/project.c` (format 1, magic "SLF1"); anything else in the store gives the defaults.
- Host checks and commands: `app/host.c` (`seed N`, `storeamb`, `storejunk`); scenarios in `tests/scenarios/`.
- Words for the screen reader: `app/words.tsv`.
- USB name "SLOW FUZZ FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.

## State

1.0 is built and in `flasher/firmware/slow-fuzz/1.0/`, with all tests passing except the browser build, which needs emcc
and was skipped. Nobody has listened to it or run it on an FM-1 yet.
