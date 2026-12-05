# KANKYO

Endless environmental music (1980s Japanese kankyo ongaku) for the M-VAVE FM-1, on fm1-base, built from FELT
PIANO's tree, which came from AMB-1 Drift's (Charles Vestal's AMB-1, MPL-2.0). Own engine and screen; AMB-1's
platform glue, knob strip, help cards and screen reader kept. Flashing goes through `../flasher` (its own safety
rules); releases are copied to `flasher/firmware/kankyo/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/kankyo && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`
(wsl.exe hands the line to a shell first: `$VAR` and loops expand early, so put loops in a script file).

- `./build.sh` dev package `app/build/kankyo.fwsc` (identity FM-1_6000)
- `./build.sh --release X.Y` release `app/build/kankyo-X.Y.fwsc` (FM-1_60XXYYZZ); needs `docs/img/screen-garden.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/kt tests/host/kankyo_test.c app/dsp/kankyo.c -lm`,
  then `/tmp/kt` (titles, texts, consonance of every field and every note against its chord, levels per style,
  extremes, each mix part alone and all off, skip, rest, keys, repeat, cost per style), `/tmp/kt dump STYLE SEED
  BARS` (what a piece plays, bar by bar), `/tmp/kt demos DIR` (one 20 s WAV per style plus a 3 min listen),
  `/tmp/kt stems DIR STYLE` (20 s with all parts, then each part alone)
- Engine cost: time `en_render` on the host against AMB-1 Drift's busiest piece (Low Tide, about 170-180 ns/frame on
  the build host when measured the same way). KANKYO's busiest style is about 155 ns/frame; sixteen voices held about
  170.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/kankyo.c` / `kankyo.h`.
  - Voices: FM electric piano (2-op, index envelope), marimba, vibes (motor tremolo), bell and glass as modal
    resonators, flute (vibrato, breath, chiff). 16 voices, quietest stolen. Pads: 10 notes of two detuned wavetable
    saws (soft or hollow) through an SVF, a sine bass; `pad_chord` keeps common tones.
  - Field: by season (`SEASON_LV`): brook and bubbles, songbirds (`S_WARBLER`...), frogs, crickets, wind and leaves,
    suikinkutsu drips tuned to the piece's pentatonic. Its own level, low in the balance.
  - Space: chorus, int16 ping-pong echo (in the pool), 4-line FDN room, leveller, tanh.
  - Harmony: `FIELDS` (chord sets with one pentatonic that sits on all of them; the test checks no pentatonic note
    sits a semitone above a chord note unless it is one).
  - Composer: bar by bar into an event queue. Idioms Postcard (`PM`/`PA`/`PL` motifs, answers, low figures over
    weighted sections), Phasing (`PP` patterns of different lengths, `PB` ostinatos, staggered entries and exits),
    Floating (`FMOT` figures with `FPER` periods), Song (`SA`/`SB` phrases, A A' B A). Loops vary a little per
    repeat (`loop_vary`, by Change). Bells on colour tones (`bells_bar`). Titles `en_title`.
  - Styles: `STYLES` (nine settings, idiom, fields, instruments, pad, register). Names follow
    `.claude-briefs/naming-rule.md`. Styles' slots are saved: adding styles or parameters changes the project format.
  - Note log `EN_LOG` (with each note's source and instrument) feeds the screen.
- Mix: `P_MOTIF`..`P_FIELD`, MIX_OFF (-30) to +6 dB, `en_mix_gain`; off gates the part and its sends. Global (not in
  the style slots), saved.
- UI: `app/ui.c`. Pages Piece (HOME), Colour (ENV), Setup (GLO), Mix (FX); the garden (`garden_layout` rakes the
  gravel once a piece into a bitmap; `draw_garden` draws stones, note rings, field events, season particles),
  `draw_tiles` (the harmony), header with season and REPEAT, help cards `help_lines`, autosave (knobs rested 10 s,
  settings at most every 5 min, piece position at most hourly, only while resting or at a piece's close or gap),
  screen reader `speak`.
- Project: `app/project.c` (format 1, magic "KNK1"); anything else in the store gives the defaults.
- Host checks/commands: `app/host.c` (`storeamb`, `storefelt`, `storejunk`); scenarios in `tests/scenarios/`.
- Words for the screen reader: `app/words.tsv`.
- USB name "KANKYO FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
