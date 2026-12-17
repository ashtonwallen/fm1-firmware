# WEATHERVANE

An old coastal weather station played as music, for the M-VAVE FM-1, on fm1-base. Built from GLASS HARP 1.0's tree
(itself from CAVE, FELT PIANO and AMB-1 Drift: Charles Vestal's AMB-1, MPL-2.0). Own engine and screen; AMB-1's
platform glue, knob strip, help cards and screen reader kept. Flashing goes through `../flasher` (its own safety
rules); releases are copied to `flasher/firmware/weathervane/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/weathervane && export PATH="$HOME/.venvs/fm1/bin:$PATH" PYTHON="$HOME/.venvs/fm1/bin/python" && <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/weathervane.fwsc` (identity FM-1_2400)
- `./build.sh --release X.Y` release `app/build/weathervane-X.Y.fwsc` (FM-1_24XXYYZZ); needs `docs/img/screen-weathervane.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o vt tests/host/vane_test.c app/dsp/vane.c -lm`
  (WSL's `/tmp` is cleared between calls: build into `app/build/`), then `vt` (stations' rings, worlds over hours,
  a whole day of each station heard: notes on the chord, safe tones, no semitone or minor ninth between voices, the
  chord a step at a time; loudness within a few dB station to station; peaks; resting; keys; mix parts; cost),
  `vt dump STATION MINUTES [DAY]` (every chord, note and event, and the weather every 30 s: read it as a musician),
  `vt parts STATION MINUTES` (each mix part's level a minute), `vt wav STATION SEC FILE [MIX] [FF]`,
  `vt demos DIR` (one 20 s WAV per station plus a 3 min listen from power-on), `vt bench`.
- Engine cost: time `en_render` against AMB-1 Drift's busiest piece (Low Tide) built and run the same way
  (caravan's `app/build/bench/` shows how: thread CPU clock, quickest of six 10 s stretches).

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/vane.c` / `vane.h`. Runs the world inside the render (audio interrupt).
  - Stations: `STYLES[]` (twelve): knob recipe, mode, tonic, six chords (cents from the tonic, root first), the ring
    of eight sectors round the compass (ring[0] the prevailing wind's sector; veering brighter, backing darker;
    neighbours share at least two notes), prevailing wind, the wires' register, the buoy's pace, how wet its fronts
    are, sky. Names follow `.claude-briefs/naming-rule.md`.
  - World `en_world_t` (saved, 48 bytes a station): where the day is, days, today's gale, how far the front backs and
    veers the wind, the prevailing wind, the vane, the chord's sector, held, counts.
  - The day: calm (from 05:00), a front coming (backing, the glass falling, rain), the gale (strongest, the wind
    veering), clearing (showers), settling. `day_wind`, `day_dir`, `day_rain`, `day_press` are its curves; gusts,
    lulls and slow wander on top. Fronts sets how strong a day's gale gets (and none: dry days).
  - Harmony: the vane's slow direction picks the sector; the chord moves one sector at a time, with hysteresis and a
    35 s hold. `harmony()` retunes the wires to the nearest chord tones (low: root or fifth; middle: triad; top: any
    tone that is not a semitone from the triad), muting any that would make a semitone or minor ninth; the leaving
    wires fade first, the common tones never stop. The safe tones (triad, plus colours a semitone from nothing) are
    the only ones the whirr, buoy, bell and creak use.
  - Voices: nine guy-wires (bowed by wind across their bearing: each wire's threshold and gusts swell them), the
    anemometer whirr (pitch follows the cups' speed, snapped to safe tones, glides), the buoy (struck three-partial
    resonators in short figures ending on root or fifth, an echo off the cliffs), the station (barometer ticks,
    the teleprinter at 8 cps with a tuned bell at carriage returns, the vane's creak tuned to root or fifth), a low
    mast hum, the keys (a wire snapped to the nearest chord tone, under Touch).
  - Weather: wind (band-passed noise and a rumble, following the gusts), sea (surf on the swell, hiss), rain (an SVF
    wash plus many soft filtered drops through short resonances; never bare clicks). FDN room, leveller.
    Mix: `P_MWIRES` (wires, whirr, hum, keys), `P_MBUOY`, `P_MSTATION`, `P_MWEATHER`; gain `(v/80)^3`.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; that changes the saved project, so bump
  `PROJ_FORMAT` in `app/app.h` and carry the old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Weather/Sound/Setup/Mix; REC holds the weather; EDIT moves to the next part of the day. The
  scene: sky by the hour (05:00 at the day's start) and the weather, clouds with the wind, stars and moon, sea and
  swell with the buoy's light, headland, hut (lit window, teleprinter paper, barometer), lattice mast with nine
  wires lit in their notes' colours, spinning cups, the vane; the dial (direction arrow, Beaufort arc, the chord's
  sector). Header with the chord; autosave at `en_lull()`; screen reader.
- Project: `app/project.c` (format 1, magic "WVAN"): settings per station, the mix (global), every station's world;
  anything else in the store gives the defaults; a world that fails `en_world_valid` is found fresh.
- Host checks/commands: `app/host.c` (`ff MIN`, `gust`, `front`, `tele`, `storeamb`, `worldN`, `phase`, `held`...);
  scenarios in `tests/scenarios/`.
- Words for the screen reader: `app/words.tsv`, published from this repo's `app/web/words/`.
- USB name "WEATHERVANE FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
