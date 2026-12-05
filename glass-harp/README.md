# GLASS HARP

A table of wine glasses by a rainy window, played as music on the M-VAVE FM-1. It plays by itself from power-on.

![Meniscus](docs/img/screen-glassharp.png)

## What it plays

Wet fingers circle the rims of a row of glasses and swell them into chords, with the slow beating of a glass
harmonica in each note and a quieter melody over the higher glasses. Each table has its own chords and tuning set
(pentatonics, just intonation, slendro, a harmonic series, whole tone), none with semitones.

Rain leaks into some of the glasses. As one fills, its note falls to the next note of the set; in dry spells the water
evaporates and the notes climb back. Drops make the glasses ring as they land. Squalls and sunbreaks come and go. The
rain on the window has its own level.

## Controls

| Control | Does |
| --- | --- |
| Knobs 1-4 | the page's values |
| HOME | Glasses: fingers, pace, drops, beating |
| ENV | Room: room, swell, tone, width |
| GLO | Setup: drift, events, touch, lights |
| FX | Mix: glass, ring, shimmer, rain (off to +6 dB, kept across tables) |
| SELECT | steps through the pages |
| ALGORITHM | rain level |
| PRESETS | table; each keeps its own settings and its own water |
| PLAY | play or rest |
| EDIT | the fingers move on to the next passage |
| Keys | rub the glass nearest the note |
| OCT- / OCT+ | the keys' octave |
| SAVE | saves; held, the table's knobs go back to its recipe |

Hold any button for its help card. Settings save themselves at a lull, and each table's water at most hourly.

## Tables

Meniscus, Armonica, Ullage, Downpipe, Leaded Light, Snifter, Sash Cord, Teaspoon, Bone Dry, Ring Stain, Lace Curtain,
Finger Bowl.

## Credits

Built on [AMB-1](https://github.com/charlesvestal/fm1-amb) by Charles Vestal (its platform use, knob strip, help
cards, screen reader), on [fm1-base](https://github.com/charlesvestal/fm1-base) and
[felucca-bsp](https://github.com/hugelton/felucca-bsp), from Felucca by Leo Kuroshita (Hügelton Instruments).
MPL-2.0: see `LICENSING.md`.
