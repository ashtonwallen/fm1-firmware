# PUMP ORGAN

A reed organ in an empty country church, for the M-VAVE FM-1. It plays by itself from power-on.

![Hymn Board, piece 1](docs/img/screen-organ.png)

## What it plays

Pieces follow one another, each with its own original tune, key, tempo and title. The preset picks the idiom: a
four-part hymn (alto and tenor worked out as it plays, the coupler drawn for the last verse, an amen), a modal
shape-note tune in open fifths, a gospel hymn with passing chords and a walking bass, a voluntary over pedal points,
or slow amens left to ring.

The voice is a free reed with Diapason, Melodia, Dulciana, Vox Humana, Sub-bass and an octave coupler. The bellows
swell with the music, with wind, treadle and key noise in a long plain room. The screen shows the stop rail, the
notes on a hymnal staff and the bellows.

## Controls

| Control | Does |
| --- | --- |
| Knobs 1-4 | the page's values. Piece page: tempo, stops, bellows, room |
| HOME, ENV, GLO | pages: Piece, Wind (Vox Humana, Sub-bass, coupler, rubato), Setup (age, width, piece length, lights) |
| FX | Mix page: tune, inner parts, bass, air (off to +6 dB). HOME goes back |
| SELECT | steps through the pages |
| ALGORITHM | the stops |
| PRESETS | the style; each keeps its own settings |
| PLAY | play or rest |
| EDIT | the next piece |
| REC | repeat: this piece plays on |
| OCT- / OCT+ | the keys' octave |
| Keys | play along |
| SAVE | saves; held, the style goes back to its recipe |

Hold any button to see its help card. Settings save themselves at a quiet moment. USB audio follows MASTER.

## Presets

Hymn Board, Hassock, Black Crepe, Harmonium Shed (hymns); Fa Sol La, Tuning Fork (shape note); Altar Call, Brush
Arbor, Cardboard Fan (gospel); Offertory Plate, Bell Rope (voluntaries); Sevenfold, Lych Gate (amens).

## Credits

Built on [AMB-1](https://github.com/charlesvestal/fm1-amb) by Charles Vestal (its platform use, knob strip, help
cards, screen reader), on [fm1-base](https://github.com/charlesvestal/fm1-base) and
[felucca-bsp](https://github.com/hugelton/felucca-bsp), from Felucca by Leo Kuroshita (Hügelton Instruments).
MPL-2.0: see `LICENSING.md`.
