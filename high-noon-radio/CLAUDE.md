# HIGH NOON RADIO

Music in the style of 1960s Italian western scores for the M-VAVE FM-1, on fm1-base. Built from JUKE JOINT's tree
(Charles Vestal's AMB-1, MPL-2.0), with the app layer as in SLOW FUZZ. Own engine and screen; AMB-1's platform glue,
knob strip, help cards and screen reader kept. Flashing goes through `../flasher` (its own safety rules); releases are
copied to `flasher/firmware/high-noon-radio/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/high-noon-radio && export PATH="$HOME/.venvs/fm1/bin:$PATH" PYTHON=~/.venvs/fm1/bin/python && <cmd>' | tr -d '\0'`
(put loops in a script file: the line passes through two shells. WSL's `/tmp` is emptied when its VM stops.)

- `./build.sh` dev package `app/build/highnoon.fwsc` (identity FM-1_15500)
- `./build.sh --release X.Y` release `app/build/highnoon-X.Y.fwsc` (FM-1_155XXYYZZ); needs `docs/img/screen-wide.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `mkdir -p /tmp/high-noon-radio && cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/high-noon-radio/nt tests/host/noon_test.c app/dsp/noon.c -lm`,
  then `nt`. `nt songs` checks the written music, `nt dump PRESET SEED [1]` what a tune plays (1: the drums too),
  `nt notes PRESET SEED` the same as raw notes, `nt plan PRESET SEED` its parts, `nt lengths`, `nt levels [SEC]`,
  `nt parts` how loud each mix part is, `nt bench`, `nt demos DIR`. The rest (`role`, `lead`, `pad`, `key`, `hit`) play
  one thing alone into a WAV: see the top of `noon_test.c`. Compare `bench` with AMB-1 Drift's Low Tide in the same
  run: the host is noisy.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- `app/dsp/noon_tunes.c`: everything written by hand. Strumming, riff and drum figures; 20 themes, each with its
  chords (`H_A` the theme's, `H_B` the middle part's, `H_R` the riff's) and six lines: the tune, the middle part, a
  string line, an answer, a riff, and the tune told again in another way (`T_AGAIN`). Then the plans: a tune's parts
  and what each player does in them. The notation is described at the top.
- `app/dsp/noon_presets.c`: the presets: knobs, themes, plans, who plays first, second and last, colours, level trim
  (tenths of a dB).
- `app/dsp/noon_band.c`: the arranger. Picks a theme, plan and key, fits the plan to Length (`fit`), sets up each eight
  bars (`part_plan`) and writes the players' parts a bar at a time. Each lead is put in the octave it sounds best in.
- `app/dsp/noon.c`: the voices, the effects, the bus. Strings, leads, sections and effects run at half the sample rate
  (22050 Hz); the drums at the full one.
  - Guitar: a string picked near the bridge, a small amp, tremolo, then the spring reverb (`render_spring`).
  - Whistle: a near-sine with breath noise round it, scoops, late vibrato. Trumpet: four wavetables that get brighter
    as it blows, two formants, late vibrato. Voice and choir: a glottal wave through vowel formants.
  - Strings and choir share their buses: two players to a held note, three to a tune.
- Mix: `P_LEAD`..`P_DRUMS`, MIX_OFF (-30) to +6 dB; off silences the part and its sends. Lead is whoever has the tune;
  Guitars the low guitar, the strumming and the bass; Band the choir, strings and bells. Global, saved.
- Presets' slots are saved, so adding presets or parameters changes the project format.
- UI: `app/ui.c`. Pages Tune/Sound/Setup/Mix. `landscape` draws one of seven framings (`F_WIDE`...), cut on each new
  phrase (`en_phrase`), wide at the start and the end. The sun goes down as the tune goes on, notes run along the wires
  as lights, the choir widens the ring round the sun, drums raise dust. `LOOK` holds a palette for each preset.
  `arrive()` seeds each power-on from the jitter of MASTER and the battery reading over the first frames and a saved
  count of starts.
- Project: `app/project.c` (format 1, magic "HNR1"); anything else in the store gives the defaults.
- Host checks and commands: `app/host.c` (`seed N`, `shotis N`, `storeamb`, `storejunk`); scenarios in
  `tests/scenarios/`.
- Words for the screen reader: `app/words.tsv`.
- USB name "HIGH NOON FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.

## State

1.0 is built and in `flasher/firmware/high-noon-radio/1.0/`, with all tests passing except the browser build, which needs
emcc and was skipped. Nobody has listened to it or run it on an FM-1 yet.
