# ONE LONG NOTE

One deep note that never stops, with slow tunes made of its own overtones, for the M-VAVE FM-1, on fm1-base. Built from
NIGHT FLIGHT's tree (from KANKYO, FELT PIANO and AMB-1 Drift: Charles Vestal's AMB-1, MPL-2.0). Own engine and screen;
AMB-1's platform glue, knob strip, help cards and screen reader kept. Flashing goes through `../flasher` (its own safety
rules); releases are copied to `flasher/firmware/one-long-note/X.Y/`.

1.0 is built, tested and copied to `flasher/` and `demos/`. It has only been checked by analysis and in the simulator:
nobody has listened to it yet, and it hasn't run on an FM-1. The browser build isn't tested (no emcc on the build machine).

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/one-long-note && export PATH="$HOME/.venvs/fm1/bin:$PATH" PYTHON=~/.venvs/fm1/bin/python && <cmd>' | tr -d '\0'`
(put loops in a script file: the line passes through two shells).

- `./build.sh` dev package `app/build/onelongnote.fwsc` (identity FM-1_1500)
- `./build.sh --release X.Y` release `app/build/onelongnote-X.Y.fwsc` (FM-1_15XXYYZZ); needs `docs/img/screen-onelongnote.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `mkdir -p /tmp/one-long-note && cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/one-long-note/nt tests/host/note_test.c app/dsp/longnote.c -lm`,
  then `/tmp/one-long-note/nt` (about a minute and a half), `nt dump PRESET SEED [MIN]` (a scene a line: harmonic
  numbers, `:` a length in seconds, `&` a pair, `=` a chord, `*` shimmer, `_` held under, `/` second voice),
  `nt openings PRESET`, `nt parts PRESET`, `nt solo PRESET PART SECS FILE`, `nt turn PRESET FILE`, `nt demos DIR`,
  `nt bench` (compare with AMB-1 Drift's Low Tide in the same run, the host is noisy)

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/longnote.c` / `longnote.h` (the header describes the parts and the form).
  - A preset's arc is twelve scene letters spread over one ground: `g` still, `l` lights, `p` pairs, `h` half a tune, `s`
    a tune, `S` a tune with a second voice, `w` a chord, `c` a cascade. `arc_next` keeps tunes from following tunes and
    the ground from being alone more than twice running.
  - `turn_step` is the move to the next ground: hold the shared overtone, thin out, slide or hand over, open up.
  - `bank_render` draws every overtone: quiet ones are one sine, louder ones a slowly beating pair.
- Hand-written material: `app/dsp/material.h` (tunes, lights, pairs, chords, cascades, shimmer cells, rounds of grounds), all
  as harmonic numbers. The test checks each against its colour. 11 is only passed through; 7 belongs to Seventh Stranger.
- Presets: `STYLES`. Presets' slots are saved, so adding presets or parameters changes the project format.
- Mix: `P_GROUND`..`P_ROOM`, MIX_OFF (-30) to +6 dB; off gates the part and its send. Global, saved.
- UI: `app/ui.c`. Pages Note/Sound/Setup/Mix; `string_tick` and `draw_string` (the string, its loops and its glow),
  `draw_full` (the string alone after 30 s), `PAL` (each preset's light), help cards, autosave, screen reader. `arrive()`
  seeds each power-on from the jitter of MASTER and the battery reading over the first frames and a saved count of starts,
  then calls `en_start(seed, 1)`, which joins a ground along its way.
- Project: `app/project.c` (format 1, magic "LNG1"); anything else in the store gives the defaults.
- Host checks/commands: `app/host.c` (`seed N`, `storeamb`, `storeflight`, `storejunk`); scenarios in `tests/scenarios/`.
- Words for the screen reader: `app/words.tsv`.
- USB name "ONE LONG NOTE FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
