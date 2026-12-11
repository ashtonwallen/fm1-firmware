# AQUA GLASS

Endless early-2000s "digital calm" for the M-VAVE FM-1, on fm1-base, built from KANKYO's tree (which came from
AMB-1 Drift's: Charles Vestal's AMB-1, MPL-2.0). Own engine and screen; AMB-1's platform glue, knob strip, help
cards and screen reader kept. Flashing goes through `../flasher` (its own safety rules); releases are copied to
`flasher/firmware/aqua-glass/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/aqua-glass && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`
(wsl.exe hands the line to a shell first: `$VAR` and loops expand early, so put loops in a script file).

- `./build.sh` dev package `app/build/aquaglass.fwsc` (identity FM-1_3600)
- `./build.sh --release X.Y` release `app/build/aquaglass-X.Y.fwsc` (FM-1_36XXYYZZ); needs `docs/img/screen-aqua.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/at tests/host/aquaglass_test.c app/dsp/aquaglass.c -lm`,
  then `/tmp/at` (titles, texts, consonance of every field and of every note against the chord of its onset bar,
  levels per style, extremes, each mix part alone and all off, skip, rest, keys, repeat, cost per style; about
  20 minutes), `/tmp/at dump STYLE SEED BARS` (what a piece plays, bar by bar), `/tmp/at demos DIR` (one 20 s WAV
  per style plus a 3 min listen), `/tmp/at stems DIR STYLE` (20 s with all parts, then each part alone)
- Engine cost: time `en_render` on the host against AMB-1 Drift's busiest piece (Low Tide) in the same run:
  `app/build/bench/` (`lowtide.c`, `run.sh`, built against `../amb1-drift/app/dsp/amb.c`).

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/aquaglass.c` / `aquaglass.h`.
  - Voices: FM electric piano (ratio 1), FM bubble pluck (ratio 2 with a quick upward glide), FM bell (1:3.5 plus
    partials), glass mallet and struck glass as modal resonators, airy flute. 16 voices, quietest stolen. Pads: 10
    notes, digital (detuned saws), glass (bright harmonic table, low-passed) or vocal (a formant filter); a sine bass.
  - Water: by scene (`SCENE_LV`): pool (lapping and foam), fountain (a stream), aquarium (rising bubbles), drips
    (tuned drops); soft clicks now and then in all. Its own level; at 0 dB it sits well under the music.
  - Space: chorus, int16 ping-pong echo (in the pool), 4-line FDN room, leveller, tanh.
  - Harmony: `FIELDS` (chord sets with one pentatonic that sits on all of them). Key lifts per section
    (`sec_kofs`, `pick_lift`); a note takes the key of the bar it starts in, and `fire` damps ringing notes that
    would sit a semitone over the new chord.
  - Composer: bar by bar into an event queue. Idioms Theme (`TM`/`TA`/`TL` motif, answer, low figure, an eighth-note
    arpeggio on the chord, weighted sections, one lifted), Bubbles (`ARP_A`/`ARP_B` arpeggio ladders entering and
    leaving one by one over a `PB` ostinato, second half lifted), Drift (`FMOT` figures with `FPER` periods, no
    pulse), Song (`SA`/`SB` phrases, A A' B A, the arpeggio in B and the lifted last period). Bells on colour
    tones (`bells_bar`). Titles `en_title`.
  - Styles: `STYLES` (nine settings, idiom, fields, instruments, pad, register, lift). Names follow
    `.claude-briefs/naming-rule.md`. Styles' slots are saved: adding styles or parameters changes the project format.
  - Note log `EN_LOG` (with each note's source and instrument) feeds the screen.
- Mix: `P_MELODY`..`P_WATER` (parts `PT_MEL`, `PT_PAD`, `PT_BUB` arps and bells, `PT_WATER`), MIX_OFF (-30) to
  +6 dB, `en_mix_gain`; off gates the part and its sends. Global (not in the style slots), saved.
- UI: `app/ui.c`. Pages Piece (HOME), Colour (ENV), Setup (GLO), Mix (FX); the tank (`tank_layout` lays out the
  panels and the gradient once a piece; `draw_tank` draws light shafts, drifting panels, water events and a bubble
  per note), `draw_pills` (the harmony and its reflection), header with the scene and REPEAT, help cards
  `help_lines`, autosave (knobs rested 10 s, settings at most every 5 min, piece position at most hourly, only while
  resting or at a piece's close or gap), screen reader `speak`.
- Project: `app/project.c` (format 1, magic "AQG1"); anything else in the store gives the defaults.
- Host checks/commands: `app/host.c` (`storeamb`, `storekankyo`, `storejunk`); scenarios in `tests/scenarios/`.
- Words for the screen reader: `app/words.tsv`.
- USB name "AQUA GLASS FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
