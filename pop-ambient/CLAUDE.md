# POP AMBIENT

Endless hazy loop ambient (2000s German micro-house ambient: blurred loops of strings, horns, guitar or choir over a
far-away kick) for the M-VAVE FM-1, on fm1-base. Started from a copy of KANKYO's tree (which came from FELT PIANO's
and AMB-1 Drift's: Charles Vestal's AMB-1, MPL-2.0). Own engine and screen; AMB-1's platform glue, knob strip, help
cards and screen reader kept. No label or artist names anywhere. Flashing goes through `../flasher` (its own safety
rules); releases are copied to `flasher/firmware/pop-ambient/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/pop-ambient && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`
(wsl.exe hands the line to a shell first: `$VAR` and loops expand early, so put loops in a script file).

- `./build.sh` dev package `app/build/popambient.fwsc` (identity FM-1_3700)
- `./build.sh --release X.Y` release `app/build/popambient-X.Y.fwsc` (FM-1_37XXYYZZ); needs `docs/img/screen-haze.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/pt tests/host/popamb_test.c app/dsp/popamb.c -lm`,
  then `/tmp/pt` (titles, texts, consonance of every progression and every note against its chord and bass, levels
  per style, extremes, each mix part alone and all off, skip, rest, keys, repeat, cost per style), `/tmp/pt dump
  STYLE SEED BARS` (sections, chords, every loop note and drum hit, bar by bar), `/tmp/pt demos DIR` (one 20 s WAV
  per style from its full part, plus a 3 min listen from power-on), `/tmp/pt stems DIR STYLE` (20 s with all parts,
  each part alone, no loops), `/tmp/pt levels` (rms and peak per minute), `/tmp/pt inst DIR` (each instrument alone),
  `/tmp/pt cost1 STYLE [dense]` (60 s timed from the full part, as AMB-1's Low Tide is timed)
- Engine cost: compare with AMB-1 Drift's Low Tide built the same way and run in the same go (glass-harp keeps a
  bench, `../glass-harp/app/build/bench/lowtide.c`, compiled against `../amb1-drift/app/dsp/amb.c`). The build host
  is shared and noisy: run Low Tide before and after. At 1.0 the busiest style measured at or under Low Tide.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/popamb.c` / `popamb.h`.
  - Voices (14, quietest stolen): strings (three detuned soft saws, two one-pole lows, a squared swell; fewer
    partials above 640 Hz), horns (two saws, a filter that opens with the envelope, a scoop), choir (hollow waves
    with vibrato into per-part formant filters that drift), guitar (four modes and a pick), electric piano (FM tine
    and two modes). `IGAIN` balances them. Pads: 10 notes of detuned saws (soft or hollow) through a breathing
    filter, a sine bass that walks to the nearest octave; `pad_chord` keeps common tones.
  - Drums: a muffled kick (pitch drop, two lows at 170 Hz), hats, shaker; the loops and bed duck under the kick
    (`dr.duck`) as much as the Pulse level lets them be heard.
  - Haze: hiss and a swelling low room tone (fades out while resting).
  - Mix (`render_mix`): the smear (three grains reading the loops' last 0.74 s, int16, in the pool), tape wow and
    flutter (a short stereo line), int16 ping-pong echo, 4-line FDN room (its return on the Haze level), a master
    low-pass that opens with the piece's bloom, leveller, tanh. Resting shortens the room and echo tails.
  - Harmony: `FIELDS` (progressions of up to six chords with a pentatonic that sits on all of them and their basses;
    the test checks no pentatonic note sits a semitone above a chord note unless it is one).
  - Composer: `plan` lays a piece out in sections (intro, build, rise, full, break, return, fade) with a target note
    count for each loop and a drum level; `loops_bar` moves each loop one note toward its target every few bars
    (Change); `loop_vary` nudges a note a step now and then. Loop material: `PLK` (plucked figures), `SWL` (two-voice
    swells; a swelled counter under a swelled loop sits half a bar later), `HIGH`. `drums_bar`, `final_bar` (the
    held close). Titles `en_title` (kept to 27 characters).
  - Styles: `STYLES` (nine settings, progressions, three instruments, pad, beat, register). Names follow
    `.claude-briefs/naming-rule.md`. Styles' slots are saved: adding styles or parameters changes the project format.
  - Note log `EN_LOG` (with each note's source and instrument) feeds the screen.
- Mix: `P_LOOPS`..`P_HAZE`, MIX_OFF (-30) to +6 dB, `en_mix_gain`; off gates the part and its sends. Global (not in
  the style slots), saved.
- UI: `app/ui.c`. Pages Piece (HOME), Blur (ENV), Setup (GLO), Mix (FX). The haze screen: `haze_grid` (a 31 x 19
  grid of colour from soft blobs: the loops, the chord bed, the kick's bloom; `PAL` per style, `INST_RGB` per
  instrument, highlights rolled off), `haze_blit` (bilinear, ordered dither to 5-6-5), `haze_bokeh` (a disc per
  note), `haze_foot` (the harmony lights and progress), `haze_top` (title, part, key, time). Header with the part
  and REPEAT, help cards `help_lines`, autosave (knobs rested 10 s, settings at most every 5 min, piece position at
  most hourly, only while resting or at a piece's close or gap), screen reader `speak`.
- Project: `app/project.c` (format 1, magic "POP1"); anything else in the store gives the defaults (KANKYO's project
  has the same size and shape: the magic tells them apart).
- Host checks/commands: `app/host.c` (`storeamb`, `storefelt`, `storekankyo`, `storejunk`; checks `section`,
  `pulse`, `kick`); scenarios in `tests/scenarios/`.
- Words for the screen reader: `app/words.tsv`.
- USB name "POP AMBIENT FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
