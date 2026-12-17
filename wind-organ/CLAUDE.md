# WIND ORGAN

A sea organ (tuned pipes in stone steps, blown by the waves and the wind), played as music, for the M-VAVE FM-1, on
fm1-base. Built from GLASS HARP 1.0's tree (from CAVE, FELT PIANO and AMB-1 Drift: Charles Vestal's AMB-1, MPL-2.0).
Own engine and screen; AMB-1's platform glue, knob strip, help cards and screen reader kept. Flashing goes through
`../flasher` (its own safety rules); releases are copied to `flasher/firmware/wind-organ/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/wind-organ && export PATH="$HOME/.venvs/fm1/bin:$PATH" PYTHON=~/.venvs/fm1/bin/python && <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/windorgan.fwsc` (identity FM-1_2500)
- `./build.sh --release X.Y` release `app/build/windorgan-X.Y.fwsc` (FM-1_25XXYYZZ); needs `docs/img/screen-windorgan.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/wind-organ/ot tests/host/organ_test.c app/dsp/organ.c -lm`,
  then `/tmp/wind-organ/ot` (presets, chords, no rubs, worlds over a day, levels, keys, mix parts; about 3 minutes),
  `ot dump PRESET MINUTES [FF_HOURS]` (every wave, chord, pipe and phrase: read it as a musician),
  `ot parts PRESET MINUTES`, `ot wav PRESET SEC FILE [MIX]`, `ot demos DIR` (one 20 s WAV per preset plus a 3 min
  listen), `ot bench` (cost per preset at its busiest)
- Engine cost: `sh app/build/bench/run.sh` times Low Tide (AMB-1 Drift's busiest piece) and `ot bench` in one run.
  1.0: busiest preset 104-128 ns/frame against Low Tide's 151-175 (the host is noisy: take the quickest of a few runs).

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/organ.c` / `organ.h`. Runs the world inside the render (audio interrupt).
  - Presets: `PRESETS[]` (thirteen): knob recipe, tonic, the lowest chord pipe, a five-note set in cents (no
    semitones), two chord paths (calm water and a big swell, four chords each), a near key the tide brings, wave
    period, climate, melody share, sky. Names follow `.claude-briefs/naming-rule.md`.
  - World `en_world_t` (saved, 64 bytes a preset): minutes, sea and wind and where they are heading, the tide, blows
    and calms, chord, path, key.
  - Music: waves come in sets (the last few big). Each wave sounds a block of chord-tone mouths ending on a top line
    that walks by step, more pipes the bigger the wave (Reach caps it), the deep pipe under big ones, entries
    staggered along the row. The chord moves on per set; the key follows the tide. The wind plays call and answer
    phrases on the small pipes after crests, starting on a chord tone.
  - Sound: breathy pipe voice (fundamental, a detuned twin, two partials, noise through a resonator at the pitch),
    waves (far wash, surge, foam, drain gurgle), wind (rush and hiss, gusts), gulls, a four-line FDN room, leveller.
    Mix: `P_MPIPES`, `P_MWAVES`, `P_MWIND`, `P_MAIR`, off silences the part and its reverb send.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; that changes the saved project, so bump
  `PROJ_FORMAT` in `app/app.h` and carry the old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Sea/Pipes/Setup/Mix; the scene (sky by preset, swell rolling in, the wash on the steps, the
  pipe mouths glowing in their notes' colours, the small pipes, gulls), header with the chord, help cards, autosave
  (settings at a quiet moment, each preset's world at most hourly), screen reader.
- Project: `app/project.c` (format 1, magic "WORG"): settings per preset, the mix (global), every preset's world;
  anything else in the store gives the defaults; a world that fails `en_world_valid` is found fresh.
- Host checks/commands: `app/host.c` (`ff MIN`, `blow`, `calm`, `set`, `gull`, `storeamb`, `worldN`...); scenarios
  in `tests/scenarios/`; engine tests `tests/host/organ_test.c`.
- Words for the screen reader: `app/words.tsv`.
- USB name "WIND ORGAN FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
