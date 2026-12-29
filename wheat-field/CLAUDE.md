# WHEAT FIELD

Wind over a field of wheat, each gust a front that crosses the stereo field and sounds a chord, for the M-VAVE FM-1, on
fm1-base. Built from WIND ORGAN 1.0's tree (from GLASS HARP, CAVE, FELT PIANO and AMB-1 Drift: Charles Vestal's AMB-1,
MPL-2.0). Own engine and screen; AMB-1's platform glue, knob strip, help cards and screen reader kept. Flashing goes
through `../flasher` (its own safety rules); releases are copied to `flasher/firmware/wheat-field/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/wheat-field && export PATH="$HOME/.venvs/fm1/bin:$PATH" PYTHON=~/.venvs/fm1/bin/python && <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/wheatfield.fwsc` (identity FM-1_2300)
- `./build.sh --release X.Y` release `app/build/wheatfield-X.Y.fwsc` (FM-1_23XXYYZZ); needs `docs/img/screen-wheatfield.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `gcc -O2 -ffp-contract=off -std=gnu99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/wheat-field/ft tests/host/field_test.c app/dsp/field.c -lm`,
  then `/tmp/wheat-field/ft` (chords, rubs, notes only where a front is, the sweep, levels, keys, mix parts; it forks,
  about 2 minutes), `ft dump PRESET MINUTES [HOUR|-1] [SEED]` (every gust, chord and line note: read it as a musician),
  `ft parts PRESET MINUTES [HOUR]`, `ft demos DIR` (one 20 s WAV per preset plus a 3 min listen), `ft bench`
- Engine cost: `sh app/build/bench/run.sh` times Low Tide (AMB-1 Drift's busiest piece) and `ft bench` in one run
  (the host is noisy: take the quickest of a few runs).

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/field.c` / `field.h`. Runs the world inside the render (audio interrupt).
  - Presets: `PRESETS[]` (thirteen): knob recipe, key, starting hour, two paths of four chords (five voice-led tones
    each, at most three semitones apart from chord to chord), a call and an answer over each chord, a line rhythm, a
    near key for the next night, `trim` (tenths of a dB, for equal loudness). Names follow `.claude-briefs/naming-rule.md`.
  - World `en_world_t` (saved, a preset each): minutes, the clock, days, wind, where the form is, the key, wind direction.
  - Music: a form is 32 gusts, two to a chord, over the two paths. A gust's size follows the wind and the place in the
    form; small ones touch the high tones, big ones the whole chord and the low swell. The wind may turn between passes.
  - `en_bend(x)` is the field's bend at x (-1 left .. 1 right). The notes, the hiss and the screen all read it, so
    keep it the only description of where a gust is.
  - Mix: `P_MFIELD`, `P_MGROUND`, `P_MWIND`, `P_MNIGHT`; off silences the part and its reverb send.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; that changes the saved project, so bump
  `PROJ_FORMAT` in `app/app.h` and carry the old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Field/Stalks/Setup/Mix. The scene: `SKY[]` (keyframes by quarter hour), `CROP[]` (each
  preset's wheat and its landmark on the horizon), nine rows of stalks. A sounding note lights the stalks at its place:
  high notes far off, low ones near.
- Project: `app/project.c` (format 1, magic "WHTF"): settings per preset, the mix (global), the held hour, every
  preset's world; anything else in the store gives the defaults; a world that fails its check is found fresh.
- Host checks and commands: listed at the top of `app/host.c`; scenarios in `tests/scenarios/`; engine tests in
  `tests/host/field_test.c`.
- Words for the screen reader: `app/words.tsv`.
- USB name "WHEAT FIELD FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
