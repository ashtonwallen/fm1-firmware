# PUMP ORGAN

A reed organ in an empty country church for the M-VAVE FM-1, on fm1-base, built from FELT PIANO 1.2's tree (itself
from Charles Vestal's AMB-1, MPL-2.0). Own engine and screen; AMB-1's platform glue, knob strip, help cards and screen
reader kept. Flashing goes through `../flasher` (its own safety rules); releases are copied to
`flasher/firmware/pump-organ/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/pump-organ && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/pumporgan.fwsc` (identity FM-1_5900)
- `./build.sh --release X.Y` release `app/build/pumporgan-X.Y.fwsc` (FM-1_59XXYYZZ); needs `docs/img/screen-organ.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/ot tests/host/organ_test.c app/dsp/organ.c -lm`,
  then `/tmp/ot` (checks, levels, cost per style), `/tmp/ot dump STYLE SEED BARS` (what a piece plays, bar by bar:
  `B` bass, `i` inner, `T` tune, `[root: pcs]` chords), `/tmp/ot parts` (the four-part writing with every fault
  printed), `/tmp/ot demos DIR` (one 20 s WAV per style plus a 3 min listen from power-on)
- Engine cost: time `en_render` on the host against AMB-1 Drift's busiest piece, Low Tide (~160 ns/frame here). The
  bench is `app/build/bench/lowtide.c`, built against `../amb1-drift/app/dsp/amb.c`. PUMP ORGAN's busiest style is
  about 90 ns/frame; fourteen voices held with every stop drawn about 130.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/organ.c` / `organ.h`.
  - Reeds: band-limited additive tables (Diapason, Melodia, Dulciana, Sub, Diapason+Dulciana; 8 octave bands each,
    in the pool), up to three oscillators a voice (the 8' ranks, the Sub-bass an octave down under the bass part,
    the coupler an octave up on the others), a two-pole low-pass that opens with the wind and as the reed speaks,
    slow speech, a quick release. 14 voices; the same note held on in the same part is one note made longer (ties).
  - Wind: `bellows()` (treadle strokes, a reservoir drawn on by what sounds, pressure that swells with the
    composer's `E_DYN` targets, Bellows its depth), the Vox Humana (5.6 Hz on level, pitch and tone), hiss, stroke
    breath, knocks (keys, treadles, a stop's thock). Room: pre-delay, three allpasses, a four-line FDN. Bus:
    high-pass, a leveller above -6 dB, tanh.
  - Mix: `en_mix_gain` (0 off, 80 unity, 100 +6 dB) per part on the voices themselves (so the room hears the same);
    AIR scales the noises and the room's return. A part at Off plays nothing.
  - Composer: a piece is a list of units (`plan_hymn`, `plan_gospel`, `plan_vol`, `plan_amen`), played bar by bar
    into an event queue. Tunes are strings in C: hymn and shape-note phrases and amens as steps
    `eighths:soprano:bass:chord` (`p` a soprano passing note, `q` a bass one), gospel tunes as a melody plus a chord
    a beat, voluntary phrases as chord tables over pedal points. `hy_solve` finds the alto and tenor per phrase (a
    cheapest path through `hy_pen`: chord complete, doubling, motion, no parallels; `pc.open` relaxes it for shape
    note). Gospel: `gospel_parse` adds turnarounds under held closes and the plagal tag; `gospel_bar` puts block
    chords under the tune and a pulsing or walking bass.
  - Styles: `STYLES` (ten settings, idiom, tunes, modes, flags). Names follow `.claude-briefs/naming-rule.md` (no
    name used elsewhere in the repo). New styles go at the end (`EN_NSTYLES`); the slots are saved, so adding styles
    changes the project format too.
  - The note log (`EN_LOG`, with each note's part, key and mode) feeds the staves.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; that changes the saved project, so bump
  `PROJ_FORMAT` in `app/app.h` and carry the old format over in `app/project.c`. The first ten are a style's own;
  Length and the mix are the player's (kept across styles).
- UI: `app/ui.c`. Pages Piece (HOME) / Wind (ENV) / Setup (GLO) / Mix (FX); ALGORITHM turns the stops. Screen:
  `draw_rail` (the stops drawn), `draw_staff` (treble and bass staves, heads by part, open when long, shape-note
  heads in shape-note tunes, key signature), `draw_bellows`, `draw_top`; help cards `help_lines`; autosave (knobs
  rested 10 s, settings at most every 5 min, piece position at most hourly, only while resting or at a piece's close
  or gap); screen reader `speak`.
- Project: `app/project.c` (format 1, magic "PMP1"); anything else in the store gives the defaults.
- Host checks/commands: `app/host.c`; scenarios in `tests/scenarios/`; engine tests `tests/host/organ_test.c`.
- Words for the screen reader: `app/words.tsv` (the url line is a placeholder; nothing is published yet).
- USB name "PUMP ORGAN FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
