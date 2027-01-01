# DOUBLE AGENT RADIO

Music in the style of 1960s spy film scores for the M-VAVE FM-1, on fm1-base. Built from HIGH NOON RADIO's tree (Charles
Vestal's AMB-1, MPL-2.0). Own engine, tunes and screen; AMB-1's platform glue, knob strip, help cards and screen reader
kept. Flashing goes through `../flasher` (its own safety rules); releases are copied to
`flasher/firmware/double-agent-radio/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/double-agent-radio && export PATH="$HOME/.venvs/fm1/bin:$PATH" PYTHON=~/.venvs/fm1/bin/python && <cmd>' | tr -d '\0'`
(put loops in a script file: the line passes through two shells. WSL's `/tmp` is emptied when its VM stops.)

- `./build.sh` dev package `app/build/doubleagent.fwsc` (identity FM-1_15700)
- `./build.sh --release X.Y` release `app/build/doubleagent-X.Y.fwsc` (FM-1_157XXYYZZ); needs `docs/img/screen-wide.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `mkdir -p /tmp/double-agent-radio && cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/double-agent-radio/nt tests/host/agent_test.c app/dsp/agent.c -lm`,
  then `nt`. `nt songs` checks the written music, `nt dump PRESET SEED [1]` what a tune plays (1: the drums too),
  `nt notes PRESET SEED` the same as raw notes, `nt plan PRESET SEED` its parts, `nt lengths`, `nt levels [SEC]`,
  `nt parts` how loud each mix part is, `nt bench`, `nt demos DIR`. The rest (`role`, `song`, `lead`, `pad`, `bass`,
  `key`, `hit`) play one thing alone into a WAV: see the top of `agent_test.c`. Compare `bench` with AMB-1 Drift's Low
  Tide in the same run: the host is noisy.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division. A six-digit colour starting
0x04 in `ui.c` fails the build's register check.

## Where things are

- `app/dsp/agent_tunes.c`: everything written by hand. Groove, riff and drum figures; 16 themes, each with its chords
  and its lines: the tune, the middle part, a second line, answers, a riff, and the tune told again in another way. Then
  the plans: a tune's parts and what each player does in them. The notation is described at the top.
- `app/dsp/agent_presets.c`: the presets: knobs, themes, plans, who plays first, second and last, the keyboards behind
  them, colours, level trim (tenths of a dB).
- `app/dsp/agent_band.c`: the arranger. Picks a theme, plan and key, fits the plan to Length, sets up each phrase and
  writes the players' parts a bar at a time. `give_way` moves a chord's note when it would rub a semitone against the
  tune.
- `app/dsp/agent.c`: the voices, the effects, the bus. Everything but the drums runs at half the sample rate (22050 Hz).
  - Guitar: a string picked near the bridge, a small amp, tremolo, then the spring reverb.
  - Cimbalom and harpsichord: metal strings (`wire` is what they lose each second), struck or plucked; the cimbalom's
    long notes are a fast tremolo. Vibraphone: modes, with its motor.
  - `render_edge` lifts the top of the band a little, after the hall.
  - Trumpet and brass: wavetables that get brighter as they blow, through a mute; the brass falls and swells.
- Mix: `P_LEAD`, `P_KEYB`, `P_BAND`, `P_RHYTHM`, MIX_OFF (-30) to +6 dB; off silences the part and its sends. Lead is
  whoever has the tune; Keys the cimbalom, vibraphone and harpsichord behind it; Band the brass and strings; Rhythm the
  bass, drums, bongos and the low guitar's riffs. Global, saved.
- Presets' slots are saved, so adding presets or parameters changes the project format.
- UI: `app/ui.c`. Pages Tune/Sound/Setup/Mix. `picture` draws one of eleven flat shots (`F_TITLE`...), cut on each new
  phrase (`en_phrase`): the tune's name at the start, a keyhole closing at the end, and between them the ones that suit
  the kind of tune (`SHOTS`). `LOOK` holds a palette for each preset. `arrive()` seeds each power-on from the jitter of
  MASTER and the battery reading over the first frames and a saved count of starts.
- Project: `app/project.c` (format 1, magic "DAR1"); anything else in the store gives the defaults.
- Host checks and commands: `app/host.c` (`seed N`, `shotis N`, `storeamb`, `storejunk`); scenarios in
  `tests/scenarios/`.
- Words for the screen reader: `app/words.tsv`.
- USB name "DOUBLE AGENT FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.

## State

1.0 is built and in `flasher/firmware/double-agent-radio/1.0/`, with all tests passing except the browser build, which needs
emcc and was skipped. Nobody has listened to it or run it on an FM-1 yet.
