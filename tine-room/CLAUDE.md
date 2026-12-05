# TINE ROOM

A solo electric piano for the M-VAVE FM-1 playing neo-soul and jazz ballads by itself, on fm1-base, built from FELT
PIANO's tree (itself from Charles Vestal's AMB-1, MPL-2.0). Own engine and screen; AMB-1's platform glue, knob strip,
help cards and screen reader kept. Flashing goes through `../flasher` (its own safety rules); releases are copied to
`flasher/firmware/tine-room/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/tine-room && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/tineroom.fwsc` (identity FM-1_5700)
- `./build.sh --release X.Y` release `app/build/tineroom-X.Y.fwsc` (FM-1_57XXYYZZ); needs `docs/img/screen-tines.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/tine-room/tt tests/host/tine_test.c app/dsp/tine.c -lm`,
  then `/tmp/tine-room/tt` (checks, the tune against the chords, levels, stems, cost per style),
  `tt dump STYLE SEED BARS` (what a piece plays, bar by bar: chords, then B bass, C chords, M melody, F fills; a `!`
  marks a note outside its chord and scale), `tt demos DIR` (one 20 s WAV per style plus a 3 min listen),
  `tt wav STYLE SEED SEC FILE [MEL CHORD BASS ROOM]`. `app/build/dumps.sh BARS STYLE SEED ...` runs several dumps
  (wsl.exe eats `$` variables on the command line, so loops go in a script).
- CPU: `app/build/bench/run.sh` builds AMB-1 Drift's Low Tide (`../amb1-drift/app/dsp/amb.c`) and every Tine Room
  style the same way (512-frame blocks, 20 s in, 60 s timed) and prints both. Low Tide ~175 ns/frame here; the
  busiest style ~115 (0.65x); sixteen voices struck at once ~175.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/tine.c` / `tine.h`.
  - Voice: two-operator FM tine (modulator at the fundamental, its index the bark, rising with velocity and Bark),
    a bell partial on the attack (Bell), a bloom that settles, decay by register, dampers, pedal. 16 voices.
  - Amp and room: stereo tremolo as autopan (Tremolo, Rate), tanh drive with a little asymmetry (Drive), a speaker
    low-pass, a 4-line FDN room; hum and hiss scale with the Room level. Bus high-pass, leveller above -6 dB, tanh.
  - Mix: `P_MEL`, `P_CHORD`, `P_BASS`, `P_ROOM` (0 off, else value-30 dB, so 30 is 0 dB and 36 is +6). Each note
    carries its part (`PART` from its role); part gains ramp per block; `en_part_peak` is each part's level (the
    stem tests). Room off removes the room's send, wet return, hum and hiss.
  - Harmony: chord types `CT` (notes, chord scale, rootless A/B voicings), progressions written as roman-numeral
    strings parsed by `parse_bar` (`BA_*` major ballad sections, `MA_*` minor, `NEO`, `GOS`, `VMP` loops).
  - Composer: bar by bar into an event queue. `ballad_bar` (AABA, two-feel, waltz, out of time; rootless left hand
    led by `voicing`, a bass note, tune by `melody_bar`/`mel_pick`, fills, anticipations), `neo_bar` (sixteenth stabs
    `NPAT`, swung by `sw`), `gospel_bar` (12/8 or 4/4, bass octaves and walks, block chords under the tune),
    `vamp_bar` (pedal bass, quartal chords planed in the mode). `plan`/`new_piece`: intro out of time, choruses
    (head, solo, head out; a breakdown chorus in neo and vamp), tag twice, the held final chord.
  - Styles: `STYLES` (ten settings, idiom, variant, mode, room size). Names follow `.claude-briefs/naming-rule.md`.
    New styles go at the end (`EN_NSTYLES`); the slots are saved, so adding styles changes the project format too.
  - Note and chord logs (`EN_LOG`, `EN_CHL`) feed the screen.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; that changes the saved project, so bump
  `PROJ_FORMAT` in `app/app.h` and carry the old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Piece/Touch/Setup/Mix on HOME/ENV/GLO/FX; ALGORITHM turns Tremolo. Screen: header (style
  tag, PED, tempo, battery), title line, lead sheet (`draw_sheet`: chord now large, the one before, the amp's jewel
  lights following the tremolo), the tine harp (`draw_tines`: a tine per note A1..G#6, lit in its part's colour
  and shimmering as it rings), knob strip. Help cards `help_lines`, autosave, screen reader `speak`.
- Project: `app/project.c` (format 1, magic "TIN1"); anything else in the store gives the defaults. Mix levels and
  Length are global; the other ten values are kept per style.
- Host checks/commands: `app/host.c` (`partN` reads a mix part's level); scenarios in `tests/scenarios/`.
- Words for the screen reader: `app/words.tsv`.
- USB name "TINE ROOM FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
