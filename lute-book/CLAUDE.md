# LUTE BOOK

A solo Renaissance lute for the M-VAVE FM-1, on fm1-base, built from NYLON GUITAR's tree (itself from FELT PIANO and
Charles Vestal's AMB-1, MPL-2.0). Own engine, music and screen; AMB-1's platform glue, knob strip, help cards and screen
reader kept. Flashing goes through `../flasher` (its own safety rules); releases are copied to
`flasher/firmware/lute-book/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/lute-book && export PATH="$HOME/.venvs/fm1/bin:$PATH" PYTHON="$HOME/.venvs/fm1/bin/python" && <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/lutebook.fwsc` (identity FM-1_1800)
- `./build.sh --release X.Y` release `app/build/lutebook-X.Y.fwsc` (FM-1_18XXYYZZ); needs `docs/img/screen-lute.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- `python3 tools/book.py` after any change to `tools/book_src.py`: checks every strain and writes `app/dsp/book.h`.
  Never edit `book.h` by hand.
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/lt tests/host/lute_test.c app/dsp/lute.c -lm`,
  then `/tmp/lt` (every check), `/tmp/lt dump STYLE SEED BARS` (a piece as four voices, `note/length` in sixteenths),
  `/tmp/lt theory N` (N pieces a style against the rules), `/tmp/lt openings STYLE N` (how many seeds open
  differently), `/tmp/lt keys`, `/tmp/lt levels`, `/tmp/lt bench`, `/tmp/lt demos DIR` (3 min from power-on and a 20 s
  WAV per style), `/tmp/lt wav STYLE SEED SEC FILE`, `/tmp/lt note N FILE`
- Engine cost: `app/build/bench/run.sh` (not tracked: `build/` is ignored) times every style against AMB-1 Drift's Low
  Tide the same way. At 1.0 the busiest style ran at about 0.85x Low Tide.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- The book: `tools/book_src.py`, 80 hand-written strains (treble, alto, tenor, bass and harmony), by kind, mode and
  place in the piece. `tools/book.py` refuses parallel fifths and octaves, crossings, unresolved leading notes, notes
  off the harmony and shapes a hand can't reach. Change the music there first.
- Engine: `app/dsp/lute.c` / `lute.h`.
  - Player: `new_piece` (key, lute, title) and `plan` (which strains, repeats, division levels, length), `prelude` (an
    optional opening bar, seven ways, so power-ons differ), `load_seg` (decodes a strain, then its divisions),
    `divide`/`figure` (a table of figures per interval, each tested by `room_for`, `clash` and `par58` against the other
    voices before it is kept), `fold_bass` (octaves for low keys), `hand` (one note to a course, within a stretch),
    `play_bar` (rubato, rolls, graces, voicing).
  - Sound: Karplus-Strong courses (`pluck`: one string for the first course, a pair for the rest, an octave string in
    the basses), four sympathetic basses, five body modes, a panelled room (`render_room`), the bus and leveller.
  - Styles: `STYLES` (ten settings, kind, mode, beats, lute pitch, keys, room, flags). Names follow
    `.claude-briefs/naming-rule.md`. New styles go at the end (`EN_NSTYLES`); the slots are saved, so adding styles
    changes the project format.
  - The note and chord logs (`EN_LOG` with course and fret, `EN_CHL`) feed the screen.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; that changes the saved project, so bump
  `PROJ_FORMAT` in `app/app.h` and carry the old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Piece/Touch/Setup/Mix, the tablature (`draw_leaf`), the title and initial (`draw_top`), help
  cards `help_lines`, autosave, screen reader `speak`. `arrive` mixes the seed for the first piece at power-on.
- Project: `app/project.c` (format 1, magic "LUT1"); anything else in the store gives the defaults.
- Host checks/commands: `app/host.c` (`seed N` fixes the pieces); scenarios in `tests/scenarios/`.
- Words for the screen reader: `app/words.tsv`.
- USB name "LUTE BOOK FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
