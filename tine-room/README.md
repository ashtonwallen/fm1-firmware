# TINE ROOM

A solo electric piano for the M-VAVE FM-1, playing neo-soul and jazz ballads by itself late at night. It starts
playing at power-on.

![Ninth Floor, piece 1](docs/img/screen-tines.png)

## What it plays

Every few minutes a new piece with its own key, tempo and title. Each preset picks one of four idioms. Jazz ballads
run in AABA form with ii-V-I changes, minor iv turns and chromatic ii-V's, and also come as a waltz or played out of
time. Neo-soul loops use planed ninth and eleventh chords with lazy swung stabs. Gospel tunes in slow 12/8 or 4/4 have
passing chords and walking basses, and modal vamps sit over a pedal bass. The left hand plays rootless voicings that
move by step with a bass note under them, and the right hand plays a sparse tune with fills. A piece opens out of time
and ends on a held extended chord.

The voice is a tine piano that barks when played hard, with a soft bell on the attack. It runs through a suitcase
amp's tremolo and a little drive into a quiet room. The screen shows the tines lighting up as they ring, with the
chord written above them.

## Controls

| Control | Does |
| --- | --- |
| Knobs 1-4 | the page's values |
| HOME | Piece page: tempo, density, bark, tremolo |
| ENV | Touch page: rubato, dynamics, swing, bell |
| GLO | Setup page: tremolo rate, drive, piece length, lights |
| FX | Mix page: melody, chords, bass, room (off to +6 dB, for every preset) |
| SELECT | steps through the pages |
| ALGORITHM | tremolo |
| PRESETS | the preset; each keeps its own settings |
| PLAY | play / rest |
| EDIT | next piece |
| REC | repeat this piece |
| OCT- / OCT+ | the keys' octave |
| Keys | play along |
| SAVE | saves; held, the preset goes back to its recipe |

Hold any button to see its help card. Settings save themselves at a quiet moment, and USB audio follows MASTER.

## Presets

Ninth Floor, Phone Off Hook, Lipstick Napkin, Unmade Bed, Shell Game (ballads); Corduroy Sofa, Eleventh Hour, Two
Sugars (neo-soul); Usher's Glove, Sweet Potato Pie, Collection Plate (gospel); Brownstone Stoop, Steam Pipes (vamps).

## Credits

Built on [AMB-1](https://github.com/charlesvestal/fm1-amb) by Charles Vestal (its platform use, knob strip, help
cards and screen reader), on [fm1-base](https://github.com/charlesvestal/fm1-base) and
[felucca-bsp](https://github.com/hugelton/felucca-bsp), from Felucca by Leo Kuroshita (Hügelton Instruments).
MPL-2.0: see `LICENSING.md`.
