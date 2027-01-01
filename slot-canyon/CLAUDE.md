# SLOT CANYON

Wind through a narrow desert canyon, each bend a hollow with its own low note, for the M-VAVE FM-1, on fm1-base. Built
from WHEAT FIELD 1.0's tree (from WIND ORGAN, GLASS HARP, CAVE, FELT PIANO and AMB-1 Drift: Charles Vestal's AMB-1,
MPL-2.0). Own engine and screen; AMB-1's platform glue, knob strip, help cards and screen reader kept; the power-on seed
is NIGHT FLIGHT's. Flashing goes through `../flasher` (its own safety rules); releases are copied to
`flasher/firmware/slot-canyon/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/slot-canyon && export PATH="$HOME/.venvs/fm1/bin:$PATH" PYTHON=~/.venvs/fm1/bin/python && <cmd>' | tr -d '\0'`
(a `$name` of your own in `<cmd>` is lost on the way: put loops in a script file.)

- `./build.sh` dev package `app/build/slotcanyon.fwsc` (identity FM-1_1100)
- `./build.sh --release X.Y` release `app/build/slotcanyon-X.Y.fwsc` (FM-1_11XXYYZZ); needs `docs/img/screen-slotcanyon.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=gnu99 -DEN_HOST -Iapp/dsp -Ibase/include -o app/build/ct tests/host/canyon_test.c app/dsp/canyon.c -lm`,
  then `app/build/ct` (chords, rubs over whole days, the gust's order, power-ons, levels, keys, mix parts; four at a time,
  about 5 minutes), `ct dump PRESET MINUTES [HOUR|-1] [SEED] [FAST]` (every gust, chord and line note: read it as a
  musician), `ct openings PRESET`, `ct parts PRESET MINUTES [HOUR]`, `ct demos DIR` (one 20 s WAV per preset plus a
  3 min listen), `ct bench`
- Engine cost: time Low Tide (AMB-1 Drift's busiest piece) and `ct bench` in one run (the host is noisy: take the
  quickest of a few runs).

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/canyon.c` / `canyon.h`. Runs the world inside the render (audio interrupt).
  - Presets: `PRESETS[]` (thirteen): knob recipe, key, timbre (`TB[]`), starting hour, beat and echo time, `trim` (tenths
    of a dB, for equal loudness), and eight places for the light, each a hand-written chord of six bends low to high
    (small steps from place to place) with a call and an answer for the small hollows at the mouth. No two notes at a place
    may be a minor second or ninth apart. Names follow `.claude-briefs/naming-rule.md`.
  - World `en_world_t` (saved, a preset each): minutes, the clock, days, wind, the place the light is on, the pass, the key.
  - Music: `gust_next()` and `gust_go()`. Light gusts to a place (the Light knob), eight places to a pass, four kinds of
    pass (`W.form`: as written; answers only; answers an octave down; nearly no lines). Gust kinds: down the canyon, a slow
    draught from the deep end at midday, one low note at a time by night, and back up after the biggest.
  - `gust_at(g, p)` is a gust's air at depth p (0 the mouth .. 1 the deep end), `en_blow(p)` all of them. The notes, the
    hiss and the screen read it, so keep it the only description of where a gust is.
  - When the chord changes, the bends that change shut first (`bn[].want`), then retune; common tones go on.
  - Mix: `P_MCANYON`, `P_MDEEP`, `P_MWIND`, `P_MECHO`; off silences the part and its send; Echo off is dry.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; that changes the saved project, so bump
  `PROJ_FORMAT` in `app/app.h` and carry the old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Canyon/Stone/Setup/Mix. The scene: `WALL[]` (six walls, nearest first: wall k is bend 5-k),
  `wall_map()` (which wall and how lit, a byte a pixel in the pool, redrawn over three frames when the preset changes),
  `wall_pal()` (the frame's 256 colours: hour, stone, which bends sound), `SKY[]` (by quarter hour), `ROCK[]` (each
  preset's stone), the shaft of light (`spot_of`), dust, sand and stars.
- Project: `app/project.c` (format 1, magic "STLN"): settings per preset, the mix (global), the held hour, every
  preset's world, the count of power-ons; anything else in the store gives the defaults; a world that fails its check is
  found fresh.
- A power-on: `arrive()` in `app/ui.c` seeds from the jitter of the analogue readings; `en_visit()` picks the hour (never
  the night or midday; the held hour stays), the place, the pass and the key.
- Host checks and commands: listed at the top of `app/host.c`; scenarios in `tests/scenarios/`; engine tests in
  `tests/host/canyon_test.c`.
- Words for the screen reader: `app/words.tsv`.
- USB name "SLOT CANYON FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
