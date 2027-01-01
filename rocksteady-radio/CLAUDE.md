# ROCKSTEADY RADIO

Late-1960s Jamaican rocksteady for the M-VAVE FM-1, on fm1-base. Built from HIGHLIFE VERANDA's tree (from Charles
Vestal's AMB-1, MPL-2.0). Own engine, music and screen; AMB-1's platform glue, knob strip, help cards and screen reader
kept. Flashing goes through `../flasher` (its own safety rules); releases are copied to
`flasher/firmware/rocksteady-radio/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/rocksteady-radio && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/rocksteady.fwsc` (identity FM-1_16100)
- `./build.sh --release X.Y` release `app/build/rocksteady-X.Y.fwsc` (FM-1_161XXYYZZ); needs `docs/img/screen-speakers.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/st tests/host/steady_test.c app/dsp/steady.c -lm`, then:
  - `/tmp/st` all checks
  - `/tmp/st lines PRESET SEED SECTIONS` the tune, horns, voices and bass of the sections named (letters of JIABSTE), a line a bar; `SONG=n` picks the song
  - `/tmp/st dump PRESET SEED BARS [FIRST]` every part on one grid, bar by bar
  - `/tmp/st forms` each preset's first songs, their keys and who leads each section
  - `/tmp/st songs` the written songs against their chords; `theory` every part against its chords; `levels`; `bench`
  - `/tmp/st demos DIR`; `wav PRESET SEED SEC FILE [START]`; `voice WHAT NOTE VEL SEC FILE` one sound alone
- `app/build/bench/` (not tracked) holds the timing and measuring scripts: `run.sh` against AMB-1 Drift's Low Tide,
  `prof.sh` the whole app against HIGHLIFE VERANDA, `voice.py` each voice's tuning, spectrum and envelope.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## The music

- `app/dsp/st_songs.c`: all the written music. 18 `SONGS`, each with a verse A, a chorus B and two solos S of eight bars
  (scale degrees and chords), an intro, its own bass lines, answers and the keys it may be played in. Below them the
  rhythm section: `DRUMS`, `CHOPS`, `BUBS` (two bars of sixteenths) and the fills.
- `app/dsp/st_band.c`: parsing, the song's plan (J the bass and drums alone, I intro, A verse, B chorus, S solo, T the
  intro again, E ending), `compose` one bar at a time, and each player. `fit` puts a tune in its instrument's range.
  The bar is counted in quarters at the tempo shown, so the drop falls on beats two and four and the chops on the
  offbeat eighths.
- The four parts of the Mix: the lead (organ, bubble, horns, voices, keys), chops (guitar, piano, the muted guitar that
  doubles the bass), bass, drums.
- `songs` and `theory` check the written lines. Read `lines` after changing any of them.

## The rest

- `app/dsp/steady.c` / `steady.h`: presets `STYLES`, the plucked strings, piano, bass, organ, horns, voices, drums, room
  and spring, the bus with its leveller.
- Presets: names follow `.claude-briefs/naming-rule.md`. New ones go at the end (`EN_NSTYLES`); that changes the saved
  project. New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; bump `PROJ_FORMAT` in `app/app.h` and
  carry the old format over in `app/project.c`. `P_DYN` has no knob.
- `app/ui.c`: pages Song, Band, Studio, Mix; `draw_stack` (`PAINT` colours; `stack_back` paints what doesn't move once
  and keeps it; `speaker`, `horn`, `board`), `help_lines`, the screen reader, `arrive` (the power-on seed).
- `app/project.c`: saving (format 1, magic "RKS1"). `app/host.c` with `tests/scenarios/`: simulator checks.
- USB name "ROCKSTEADY FM-1" in `app/fm1.toml` must keep "FM-1" so M-Flasher finds the unit.

## State

1.0 is done: 14 presets, 18 songs. It hasn't been played on the FM-1 or heard by the owner yet. The voices were set by
measurement only, so the wordless trio, the sax and the trombone are the first things to listen to. Nothing is
half-finished.
