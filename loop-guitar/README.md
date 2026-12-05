# LOOP GUITAR

Generated ambient guitar for the M-VAVE FM-1. It plays by itself from power-on.

![Splicing Block, piece 1](docs/img/screen-reels.png)

## What it plays

An electric guitar runs through two tape machines in a long echo loop of three to eight seconds. The guitar plays
slow notes with a volume swell or a soft pick, and now and then a short phrase. Every note keeps going round the
loop, a little darker, softer and wobblier on each pass, so the layers gather into a chord and then thin out.

Each piece has its own key, mode and title, and moves through two or three chords chosen so that every layer agrees
with the others. A piece builds up for a while, holds and drifts to the next chord, then lets the loop fade before
the next one begins. An optional low drone sits under some presets, and the tape adds its hiss. The screen shows
the two reels turning with the notes riding the tape between them.

## Controls

| Control | Does |
| --- | --- |
| Knobs 1-4 | the page's values. Loop page: pace, sustain, loop length, tape wear |
| HOME, ENV, GLO | pages: Loop, Guitar (swell, tone, drive, room), Setup (vibrato, width, piece length, lights) |
| FX | Mix page: guitar, loop, drone and tape levels, from off to +6 dB. HOME goes back |
| SELECT | steps through the pages |
| ALGORITHM | sustain (the loop's feedback) |
| PRESETS | style. Each keeps its own settings |
| PLAY | play or rest. Resting erases the loop |
| EDIT | next piece |
| REC | repeat: this piece plays on |
| OCT- / OCT+ | the keys' octave |
| Keys | play along on the guitar, into the loop |
| SAVE | saves. Held: the style back to its recipe |

Hold any button for its help card. Settings save themselves at a quiet moment. The mix is shared by all styles.
USB audio follows MASTER.

## Styles

Splicing Block, Print-Through, Idler Wheel, Capstan Hum, Ferric Oxide, Quarter Inch, Bias Current, Erase Head,
Varispeed, Empty Spool, Volume Pedal, Third Generation, Demagnetizer.

## Credits

Built on [AMB-1](https://github.com/charlesvestal/fm1-amb) by Charles Vestal (its platform use, knob strip, help
cards, screen reader), on [fm1-base](https://github.com/charlesvestal/fm1-base) and
[felucca-bsp](https://github.com/hugelton/felucca-bsp), from Felucca by Leo Kuroshita (Hügelton Instruments).
MPL-2.0: see `LICENSING.md`.
