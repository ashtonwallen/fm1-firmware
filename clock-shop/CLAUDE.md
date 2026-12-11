# CLOCK SHOP

A clockmaker's shop at night, played as music, for the M-VAVE FM-1, on fm1-base. Started from a copy of GLASS HARP
1.0's tree (from CAVE, FELT PIANO and AMB-1 Drift: Charles Vestal's AMB-1, MPL-2.0). Own engine and screen; AMB-1's
platform glue, knob strip, help cards and screen reader kept. Flashing goes through `../flasher` (its own safety
rules); releases are copied to `flasher/firmware/clock-shop/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/clock-shop && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/clockshop.fwsc` (identity FM-1_3900)
- `./build.sh --release X.Y` release `app/build/clockshop-X.Y.fwsc` (FM-1_39XXYYZZ); needs `docs/img/screen-clockshop.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/clock-shop/ct tests/host/clock_test.c -lm`
  (the test includes `clock.c`), then `/tmp/clock-shop/ct` (tunes on paper, shop tables, an hour of chimes and
  strikes, boxes, worlds over a day, levels, keys, mix stems, cost), `ct dump SHOP MINUTES [V] [NIGHT]` (every note
  and event from 8:59:30 pm; NIGHT 1/2 start before midnight / 3 am after running the world on: read it as a
  musician), `ct hours SHOP HOURS` (winding and weather), `ct wav SHOP SEC FILE [MIX] [AT]`, `ct demos DIR` (one 20 s
  WAV per shop around the 9 pm hour, plus a 3 min listen from power-on)
- Engine cost: `app/build/bench/run.sh` (untracked) times `en_render` against AMB-1 Drift's Low Tide, built and run the
  same way. The machine is often shared: compare the minimum of several interleaved runs.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/clock.c` / `clock.h`. Runs the world and the shop's time inside the render (audio interrupt).
  - Material: `CHIMES[]` (Westminster in its real order, five-bell rows, ting-tang, minor quarters, two growing
    quarter tunes, hours only), `TUNES[]` (waltz, air, barcarolle, carillon air, polka, minor waltz: melody as
    scale-relative semitones with lengths in eighths, a chord per bar; checked on paper by the test).
  - Shops: `SHOPS[]` (twelve): knob recipe, tonic and mode, chime and its voice/octave/pace, bim-bam, carillon,
    tunes, box octave and tempo, climate (rain), wall colour, clocks (place on the wall, tick period, tick/tock notes
    from a safe set per mode, material, level, strike note from the tonic triad, or cuckoo). Names follow
    `.claude-briefs/naming-rule.md`.
  - World `en_world_t` (saved, about 110 bytes a shop): minutes played, rain, box timer, counts, each clock's
    reserve (minutes left before it stops), wait before winding, the time it stopped.
  - Time: minutes and seconds of the day always run; chimes, strikes, boxes and the world run only while playing.
    Strikes are staggered across clocks (each its own offset and gap); a quarter waits for a box to finish; boxes
    never start on a chime's minute and only when they end before the next one.
  - Sound: modal voices (ticks, chime rods/bells/gong, music-box comb), cuckoo (two falling sine pairs and a breath),
    winding ratchet, room tone and rain, a four-line FDN room, leveller and soft clip. Mix `P_MTICK`, `P_MCHIME`,
    `P_MBOX`, `P_MROOM`, gain `(v/80)^3`.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; that changes the saved project, so bump
  `PROJ_FORMAT` in `app/app.h` and carry the old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Shop/Room/Time/Mix; the scene (wallpaper in the shop's colour under a lamp, longcase and
  Vienna regulator, wall clocks, cuckoo with falling weights, shelf with bracket and carriage clocks, music box with
  its lid, carillon bells, a watch; pendulums swing on the ticks, hands show the shop's time or the time a clock
  stopped, dials glow while their bell rings), header with the shop's time, help cards, autosave (settings at a
  lull, the worlds and the time at most hourly), screen reader. Hour and Minute are UI-only knobs (`en_time`).
- Project: `app/project.c` (format 1, magic "CLSH"): settings per shop, Touch/Start/mix (global), the time, every
  shop's world; anything else in the store gives the defaults; a world that fails `en_world_valid` is found fresh.
- Host checks/commands: `app/host.c` (`ff MIN`, `time H M`, `quarter`, `hour`, `rundown`, `wind`, `storeamb`,
  `storejunk`, checks `tod`, `strikes`, `boxes`, `windings`, `going`, `worldN`...); scenarios in `tests/scenarios/`.
- Words for the screen reader: `app/words.tsv` (the url line is a placeholder; nothing is published yet).
- USB name "CLOCK SHOP FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
