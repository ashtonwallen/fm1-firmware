# FELT PIANO

Endless generated solo piano for the M-VAVE FM-1, on fm1-base, built from AMB-1 Drift's tree (Charles Vestal's
AMB-1, MPL-2.0). Own engine and screen; AMB-1's platform glue, knob strip, help cards and screen reader kept. Flashing
goes through `../flasher` (its own safety rules); releases are copied to `flasher/firmware/felt-piano/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/felt-piano && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/feltpiano.fwsc` (identity FM-1_9600)
- `./build.sh --release X.Y` release `app/build/feltpiano-X.Y.fwsc` (FM-1_96XXYYZZ); needs `docs/img/screen-roll.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/ft tests/host/felt_test.c app/dsp/felt.c -lm`,
  then `/tmp/ft` (checks, levels, cost per style), `/tmp/ft dump STYLE SEED BARS` (what a piece plays, bar by bar),
  `/tmp/ft demos DIR [FIRST]` (one 20 s WAV per style from FIRST plus a 3 min listen: from power-on, or with FIRST
  half a minute of each new idiom), `/tmp/ft chorale` (the hymn's part-writing, every chord, with what it finds)
- Old styles must not change: `tests/host/same_test.c` fingerprints what the last release's styles render (all of
  the engine it is built with, or `EN_NSTYLES_V3` of the current one); build it against
  `git show HEAD:felt-piano/app/dsp/felt.c` (and felt.h) and the working engine, and compare the output
- Engine cost: time `en_render` on the host against AMB-1 Drift's busiest piece (Low Tide, ~168 ns/frame). Busiest
  FELT PIANO style is about the same; sixteen voices held with the pedal is the worst case (~180 ns/frame). Soft
  Pedal's styles run about 110-150 ns/frame: few voices, the echo and hall in place of the room

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/felt.c` / `felt.h`.
  - Piano voice: modal synthesis, 8 two-pole resonators per note (partials 1,1,2,2,3..6, doubles detuned), stretch
    and T60 by register, felt as a low-pass on partial amplitudes plus a soft attack, dampers (none above note 88),
    sustain pedal. 16 voices; quietest stolen; top partials culled once inaudible.
  - Body: hammer/key/damper/pedal knocks, six sympathetic strings tuned to the harmony, 4-line FDN room, Age wobble
    and hiss, leveller.
  - Composer: bar by bar into an event queue. Idioms `gym_bar`, `air_bar`, `ost_bar`, `noct_bar`, `modal_bar`
    (1.0); `arp_bar` (Glass-style cycles, `ACYC`), `hymn_bar` (tunes `HPHR` as soprano and bass, alto and tenor found
    per phrase by `hy_solve`, a cheapest path through `hy_pen`), `stride_bar` (`S_A`/`S_B` sections), `plane_bar`
    (pentatonic, fifths, sevenths or whole-tone chords over pedals), `lull_bar` (6/8), `blues_bar` (12/8, `BFORM`,
    `LICK`) (1.1); `mblues_bar` (minor blues, 12/8: `MBFORM`, `MLICK`, its own left hands `mb_lh`) (1.2); `soft_bar` (Soft Pedal
    ambient: progressions `SPROG` in voicings `SV`, A/B/A plan in `pc.sp_at`, chords `sp_chord` with the pedal
    changed only on a clash `sp_clash`, high notes `sp_high` from `SRHY`/`SMOT`) (1.3). Soft Pedal pieces set
    `una_corda` (darker hammer) and use their own space, `render_hall` (16-bit ping-pong echo `ec_*`, echo time by
    the style's var, into a long modulated four-line hall `hl_*`) in place of `render_room`; `fx_clear` empties the
    space coming in when the idiom changes. Compound time: `en_compound`, the beat a dotted quarter, `en_meter` 2 (6/8) or 4 (12/8).
    Melody picker `mel_pick` (steps, leap recovery, chord tones on strong beats, contour, kept themes); piece flow
    intro/body/end/gap; titles `en_title`.
  - Styles: `STYLES` (ten settings, idiom, variant, register, modes). Names follow `.claude-briefs/naming-rule.md`
    (no name used elsewhere in the repo). New styles go at the end (`EN_NSTYLES`); the slots are saved, so adding
    styles changes the project format too.
  - Note and pedal logs (`EN_LOG`, `EN_PED`) feed the screen.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; that changes the saved project, so bump
  `PROJ_FORMAT` in `app/app.h` and carry the old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Piece/Touch/Setup, piano roll (`draw_roll`, `draw_top`), header with PED and REPEAT pills,
  help cards `help_lines`, autosave (knobs rested 10 s, settings at most every 5 min, piece position at most hourly,
  only while resting or at a piece's close or gap), screen reader `speak`.
- Project: `app/project.c` (format 4, magic "FLT1"; formats 1 to 3, 1.0's fourteen, 1.1's thirty and 1.2's
  thirty-three slots, are carried over); anything else in the store gives the defaults.
- Host checks/commands: `app/host.c`; scenarios in `tests/scenarios/`; engine tests `tests/host/felt_test.c`.
- Words for the screen reader: `app/words.tsv` (the url line is a placeholder; nothing is published yet).
- USB name "FELT PIANO FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
