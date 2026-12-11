# WOODSTOVE

A cabin on a winter evening for the M-VAVE FM-1, on fm1-base: a wood stove, a snowstorm outside, someone playing
piano or nylon guitar in the next room. Built from GLASS HARP 1.0's tree (itself from AMB-1 Drift: Charles Vestal's
AMB-1, MPL-2.0). Own engine and screen; AMB-1's platform glue, knob strip, help cards and screen reader kept. Flashing
goes through `../flasher` (its own safety rules); releases are copied to `flasher/firmware/woodstove/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/woodstove && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`
(add `export PATH="$HOME/.venvs/fm1/bin:$PATH"` before the tests so the host build finds Pillow)

- `./build.sh` dev package `app/build/woodstove.fwsc` (identity FM-1_2800)
- `./build.sh --release X.Y` release `app/build/woodstove-X.Y.fwsc` (FM-1_28XXYYZZ); needs `docs/img/screen-woodstove.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- `bash app/build/mk.sh` builds the engine's host tools into `/tmp/woodstove/`: `st` (tests/host/stove_test.c), `prof`
  (cost with each mix part off), `lt` (AMB-1 Drift's Low Tide, the cost to stay under). Then `st` (all checks),
  `st dump EVENING MINUTES [SEED]` (every chord and note, the events: read it as a musician), `st hours EVENING HOURS`
  (storm and stove over hours), `st wav EVENING SEC FILE [MIX]`, `st stems EVENING MINUTES`, `st demos DIR` (one 20 s
  WAV per evening plus a 3 min listen).

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/stove.c` / `stove.h`. Runs the world inside the render (audio interrupt).
  - Tunes: `TUNES[]` (fourteen), written in a small text form parsed at `en_init` (degrees of the mode with octave
    marks and lengths in eighths; chords as roman numerals per bar). Each has phrases a (half close), e (the close
    home) and b; played intro, a a' b a' (sometimes twice, the last a' an octave up on piano), the close echoed, a
    rolled last chord. `en_tune_check` (host only) checks every bar and that strong-beat notes sit in their chord.
  - Accompaniment `PATS[]` per meter (Satie, waltz, broken chords, hymn, rocking, lilt); `voicing` keeps upper voices
    close to the last chord. Keys and registers differ for piano and guitar.
  - Evenings: `PRESETS[]` (thirteen): knob recipe, the tunes it reaches for, the storm's height and where its arc
    starts, the wood (crackle, pops, sap hiss, burn rate), how full the stove is, the sky. `TRIM_DB[]` evens out
    their levels (measured by `st`). Names follow `.claude-briefs/naming-rule.md`.
  - World `en_world_t` (saved, 64 bytes an evening): minutes, the storm arc (2-4 h) and calm, fuel and heat, kettle
    timer, counts, the last tune and key.
  - Sound: modal piano and guitar voices (12), the next room's FDN reverb and the doorway filter (MUSIC); roar,
    crackle grains, pops, embers, sap hiss, iron ticks, feeding and settling (FIRE); snow wash plus many quiet grains
    per side, outside whoosh, chimney moan on the piece's key (STORM); room tone and the kettle (ROOM); a small cabin
    FDN; leveller and tanh. Mix gains `(v/80)^3`; resting fades the ambience too.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; that changes the saved project, so bump
  `PROJ_FORMAT` in `app/app.h` and carry the old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Music/Cabin/Setup/Mix; the scene (log wall, lamplit doorway with the piano or guitar and its
  notes drifting out, the stove with flames, sparks, open door and kettle steam, the frosted window with snow by the
  storm and gusts), header with the chord, help cards, autosave (settings at a lull, each evening's world at most
  hourly), screen reader.
- Project: `app/project.c` (format 1, magic "WDST"): settings per evening, the mix (global), every evening's world;
  anything else in the store gives the defaults; a world that fails `en_world_valid` is found fresh.
- Host checks/commands: `app/host.c` (`ff MIN`, `feed`, `settle`, `kettle`, `gust`, `storm`, `storeamb`, `worldN`...);
  scenarios in `tests/scenarios/`; engine tests `tests/host/stove_test.c`.
- Words for the screen reader: `app/words.tsv`.
- USB name "WOODSTOVE FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
