# NYLON GUITAR

A solo classical guitar for the M-VAVE FM-1, on fm1-base, built from FELT PIANO 1.3's tree (itself from Charles
Vestal's AMB-1, MPL-2.0), with Tine Room's shell (Mix page, stems, bench). Own engine and screen; AMB-1's platform
glue, knob strip, help cards and screen reader kept. Flashing goes through `../flasher` (its own safety rules);
releases are copied to `flasher/firmware/nylon-guitar/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/nylon-guitar && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`

- `./build.sh` dev package `app/build/nylonguitar.fwsc` (identity FM-1_4900)
- `./build.sh --release X.Y` release `app/build/nylonguitar-X.Y.fwsc` (FM-1_49XXYYZZ); needs `docs/img/screen-guitar.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/gt tests/host/guitar_test.c app/dsp/guitar.c -lm`,
  then `/tmp/gt` (checks, theory, levels, stems, cost), `/tmp/gt dump STYLE SEED BARS` (chords with their shapes,
  then every note as role+string:note@tick; `!` marks a note outside the chord's scale, `#` two notes asked of one
  string at once), `/tmp/gt tables` (every shape every progression asks for, checked), `/tmp/gt theory`,
  `/tmp/gt demos DIR` (one 20 s WAV per style plus a 3 min listen from power-on), `/tmp/gt wav STYLE SEED SEC FILE`,
  `/tmp/gt note N FILE` (one key struck: `tools/pitch.py FILE N` reads its tuning and decay), `/tmp/gt levels`
- Engine cost: `app/build/bench/run.sh` (not tracked: `build/` is ignored) times every style against AMB-1 Drift's
  Low Tide the same way (thread CPU clock, quickest of six 10 s stretches). At 1.0 the busiest style ran at about
  0.6x Low Tide.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- Engine: `app/dsp/guitar.c` / `guitar.h`.
  - String: Karplus-Strong per voice (14, one per string plus the keys), a 1024-float line in the pool, linear
    interpolation, a one-pole loss filter (`loss`: pole from the string's stiffness, the loop gain from T60 at f0
    compensated, the phase delay taken off the length). The pluck (`pluck`) is a triangle at a point along the
    string (Tone and rest strokes move it), rounded by the flesh (a one-pole) with nail noise, the mean removed.
    Harmonics are a sine excitation. Slides and slurs glide the length of the voice already on that string. A string
    plucked again stops what it rang.
  - Body: six sympathetic open strings fed by the guitar while no finger is on them (asleep when stopped and quiet),
    four band-pass body modes (cedar to spruce by Body), finger squeaks (noise through a sweeping band, at Bass's
    level), the room (`render_room`, 4-line FDN), the bus (35 Hz high-pass, an instant-attack leveller above -3 dB,
    tanh).
  - Fingering: per-key shape tables `K_EM` ... `K_C` (tokens: roman numerals, case the third, `_p` a pedal voicing,
    `_5`/`_3` inversions; in minor keys the numerals count the natural minor, `vii` the leading note), `barre`
    for the rest, drop D for the D keys (`KEYS`), a capo per style. `en_check_tables` (EN_HOST) checks every token
    every form asks for. `ch_scale`: the key's scale with the chord's notes in, each altered note pushing out the
    degree it alters.
  - Composer: bar by bar into an event queue. Forms per idiom (`PRE_*`, `TRE_*`, `WAL_*`, `HAB_MIN`, `MIL_MIN`,
    `CHO_*`, `ETU_*`), tags, intros; `plan`, `new_piece`, `compose`, `play_bar`. Right-hand patterns `PP44` ...
    `PE34X` played by `play_pat` (p, alternate bass, i/m/a, pinched chords) under the tune's lowest string
    (`pc.mstr`). Tune: `mel_pick`/`melody_bar`/`tune_section` (themes kept per phrase and refitted), `tune_play`
    (rest strokes, slides, pull-offs), `tremolo_bar`, `sixths_play`, `baixaria` (choro bass runs), milonga bordoneo
    (`pc.bord`, the tune in the bass strings), the prelude's tune re-struck by `a` over the arpeggio (`pc.ptune`),
    `last_chord` (rolled, or rasgueado) and `harmonics`.
  - Styles: `STYLES` (ten settings, idiom, variant, keys, capo, room). Names follow `.claude-briefs/naming-rule.md`.
    New styles go at the end (`EN_NSTYLES`); the slots are saved, so adding styles changes the project format.
  - Note and chord logs (`EN_LOG` with string and fret, `EN_CHL` with the shape) feed the screen.
- New parameters go at the end of the `P_*` enum, before `P_NPARAMS`; that changes the saved project, so bump
  `PROJ_FORMAT` in `app/app.h` and carry the old format over in `app/project.c`.
- UI: `app/ui.c`. Pages Piece/Touch/Setup/Mix, the guitar (`draw_guitar`), the chord (`draw_sheet`), `draw_top`,
  header, help cards `help_lines`, autosave, screen reader `speak`.
- Project: `app/project.c` (format 1, magic "NYL1"); anything else in the store gives the defaults.
- Host checks/commands: `app/host.c`; scenarios in `tests/scenarios/`; engine tests `tests/host/guitar_test.c`.
- Words for the screen reader: `app/words.tsv`.
- USB name "NYLON GUITAR FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
