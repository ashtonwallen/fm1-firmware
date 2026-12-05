# PARLOUR DUO

A cello and piano duo for the M-VAVE FM-1, on fm1-base, built from FELT PIANO 1.2's tree (itself from AMB-1 Drift,
Charles Vestal's AMB-1, MPL-2.0). Own engine (cello, composer) and screen; FELT PIANO's piano voice; AMB-1's platform
glue, knob strip, help cards and screen reader kept. Flashing goes through `../flasher` (its own safety rules);
releases are copied to `flasher/firmware/parlour-duo/X.Y/`.

## Build (WSL Ubuntu)

From Git Bash: `MSYS_NO_PATHCONV=1 wsl.exe -d Ubuntu -- bash -lc 'cd /mnt/d/Projects/FM1/parlour-duo && PYTHON=~/.venvs/fm1/bin/python <cmd>' | tr -d '\0'`
(`$` variables inside that command get expanded on the way: put loops in a script, e.g. `app/build/run_scen.sh`).

- `./build.sh` dev package `app/build/parlourduo.fwsc` (identity FM-1_5800)
- `./build.sh --release X.Y` release `app/build/parlourduo-X.Y.fwsc` (FM-1_58XXYYZZ); needs `docs/img/screen-duo.png`
- `./build.sh --host` the simulator; `sh tests/run_tests.sh` all tests (run `./build.sh` first for the update path)
- Engine tests alone: `cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Iapp/dsp -Ibase/include -o /tmp/dt tests/host/duo_test.c app/dsp/duo.c -lm`, then
  - `/tmp/dt` all checks (titles, notes against the chords, every style's long run, trading, extremes, mix stems, skip/rest/keys, cost)
  - `/tmp/dt dump STYLE SEED [0]` a whole piece bar by bar (0 hides the piano's chords and arpeggios)
  - `/tmp/dt notes STYLE N` strong long notes outside the chord over N pieces
  - `/tmp/dt levels` each mix part alone per style; `/tmp/dt wav STYLE SEED SEC FILE [cello piano bass room]`
  - `/tmp/dt demos DIR` the demo clips (20 s per style after 30 s, and a 3-minute `00-listen.wav`)
- `app/build/spec.py WAV...` (needs numpy: `uv run --no-project --with numpy python ...`) band levels and clicks
- Engine cost: `app/build/bench/lowtide.c` times AMB-1 Drift's Low Tide the same way (build it against
  `../amb1-drift/app/dsp/amb.c`). Both land around 160-175 ns/frame on this host; run them back to back.

Keep LF line endings. No doubles or libm in the engine (fastmath.h). No 64-bit division.

## Where things are

- `app/dsp/duo.c` / `duo.h`: params, commands, the voices and the render.
  - Piano: FELT PIANO's modal piano (12 voices), mechanics, pedal, sympathetic strings. Tone sets the felt.
  - Cello (`cv_t`, `cel_on`, `render_cello`, 32-sample control steps): PolyBLEP saw minus a delayed copy (bow
    position), low-pass by bow force, band-passed bow noise louder in the slip, a scratch at the attack, envelope by
    articulation (`ART_NEW/BOW/SLUR/PIZZ` plus `GLIDE/ACC/DIM/SOFT`), a dip at each bow change, swell, delayed
    vibrato fading in, glides, a slow bow wander. Pizzicato: three decaying partials. Four voices: three for the
    piece (`cl_line` the singing one), one for the keys. All through one body (`render_body`: ten resonances and a
    direct path), panned left of the piano.
  - Mix: `mx[]` from P_MCELLO..P_MROOM (`en_mix_gain`: 70 = 0 dB, 100 = +6 dB, 0 off), per voice by role
    (`mixr`); the cello's sing and bass/pizz buses go to CELLO and BASS. ROOM scales the room's return and its air.
    `PIANO_G` / `CELLO_G` hold the designed balance.
  - Room: four-line FDN, leveller, tanh bus.
- `app/dsp/duo_comp.c` (included by duo.c): the composer, bar by bar into the event queue.
  - `STYLES` (13): ten settings, idiom, variant, register, pedal, tune selection. Names follow
    `.claude-briefs/naming-rule.md`.
  - Idioms: Elegy, Romance, Folk Song (`TUNES`, four original strophic tunes; verse settings `VT_*`), Sarabande
    (`GPAIRS`), Berceuse. Progressions `E_*`, `R_*`, `L_*`. Rhythms `R44/R34/R68/R128`.
  - `plan()` lays out the phrases (`phr_t`: harmony, who leads, the cello's job, melody mode); Trade decides the
    piano's verses (`force` gives most pieces one). `melody_bar`/`mel_pick` write the tune (themes kept and
    refitted, chord tones on strong beats), `emit` bows it (slurs, new bows, slides by Slides, breaths),
    `cello_bass`/`cello_pizz` the cello's other jobs, `pattern` the piano's accompaniment, `answer` its fills.
  - Logs for the screen: `EN_LOG` (piano notes and pizzicato), `EN_CLOG` (the cello's pitch and level every 40 ms),
    `EN_PED`; `en_lead`, `en_cello_job`, `en_bow_x`.
- New parameters go before `P_NPARAMS`; that changes the saved project: bump `PROJ_FORMAT` in `app/app.h`.
- UI `app/ui.c`: pages Piece (HOME), Bow (ENV), Setup (GLO), Mix (FX); ALGORITHM is Bow. Screen: header (style,
  who leads, BPM), title line (with the cello's other job), `draw_roll` (piano notes, `draw_cello` ribbon with the
  vibrato drawn four times wide, keys, the bow at now, pedal lane). Help cards, autosave, screen reader as FELT PIANO.
- Project `app/project.c`: format 1, magic "PDU1"; the mix and Length are global; anything else gives the defaults.
- Host checks `app/host.c` (`view lead job cello` and FELT PIANO's); scenarios `tests/scenarios/` (incl. `mix.amb`).
- Words for the screen reader: `app/words.tsv`, `app/words.allow`.
- USB name "PARLOUR DUO FM-1" in `app/fm1.toml`: must keep "FM-1" so M-Flasher finds the unit.
