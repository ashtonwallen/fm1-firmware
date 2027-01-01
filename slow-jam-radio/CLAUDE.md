# SLOW JAM RADIO

1990s late-evening R&B for the M-VAVE FM-1, on fm1-base, built from WARM CIRCUITS' tree (itself from JUKE JOINT's and
FELT PIANO's, from Charles Vestal's AMB-1, MPL-2.0). Own engine, music and screen; AMB-1's platform glue, knob strip,
help cards and screen reader kept. Flashing goes through `../flasher` (its own safety rules); releases are copied to
`flasher/firmware/slow-jam-radio/X.Y/`.

## State

1.0 is built and its tests pass (the browser build is skipped without emcc). Not yet played on a real FM-1, and the
owner has not heard it yet. The voices to listen to first are the talkbox lead and the nylon guitar.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/slow-jam-radio && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/slowjam.fwsc` (identity FM-1_15800)
- `./build.sh --release X.Y` release `app/build/slowjam-X.Y.fwsc` (FM-1_158XXYYZZ); needs `docs/img/screen-hifi.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/jt tests/host/jam_test.c -lm`
  (jam_test.c includes jam.c), then `/tmp/jt` (all checks, about 3 minutes), `/tmp/jt songs` (every written bar adds up,
  no clash on a strong beat), `/tmp/jt dump PRESET SEED [D [T]]` (D 1 adds the drums, T picks a song),
  `/tmp/jt levels [SEC] | bench`, `/tmp/jt demos DIR`, `/tmp/jt wav PRESET SEED SEC FILE [PART [FROM]]` (PART 0-3 alone:
  lead, keys, bass, drums), `/tmp/jt voice WHAT FILE`

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/jam.c` / `jam.h`, which includes `jam_songs.c` (all the written music), `jam_band.c` (the arranger)
  and `jam_presets.c`.
  - `jam_songs.c`: the 15 songs (verse, build, chorus, bridge and ending: tune and chords), the beats, bass and
    comping patterns. Run `jt songs` after any edit, then read a dump of the song.
  - `jam_band.c`: the order of sections fitted to Length, song and key choice, chord voicing (close steps, kept clear of
    the tune), `turn()` (a sung turn over a long note), the last chorus's lift.
  - `jam.c`: leads, electric pianos, guitars, pads, basses, kits, chorus, echo, room, leveller.
  - `jam_presets.c`: new presets go at the end (`EN_NSTYLES`); that changes the saved project. Names follow
    `.claude-briefs/naming-rule.md`.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; bump `PROJ_FORMAT` in `app/app.h` and carry the
  old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Play/Sound/Setup/Mix, the hi-fi scene (two cached pictures of the room, lamp off and on, mixed
  each frame; `LOOK` has each preset's colours), `help_lines`, `speak`, `arrive` (each power-on starts somewhere new).
- Project: `app/project.c` (format 1, magic "SLJ1").
- Host checks: `app/host.c`; scenarios in `tests/scenarios/`. Screen reader words: `app/words.tsv`.
- USB name "SLOW JAM FM-1" in `app/fm1.toml` must keep "FM-1" so M-Flasher finds the unit.
