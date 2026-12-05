# FELT PIANO

Endless generated solo piano for the M-VAVE FM-1. Plays by itself from power-on.

![Erik's Bowler, piece 1](docs/img/screen-roll.png)

## What it plays

Pieces, one after another, each with its own key, mode, tempo and title. Thirteen idioms, set by preset:
Gymnopedie-like waltz, Airport-style loops, felt ostinato, nocturne, sparse modal playing, Glass-style arpeggios,
four-part hymn, slow stride ballad, Debussy-style planing, 6/8 lullaby, slow 12/8 blues, minor blues, soft-pedal
ambient.

Modelled felt piano: soft hammers, dampers, pedal, sympathetic strings, key noise, small room. Screen: scrolling
piano roll, each note a fading line of light.

## Controls

| Control | Does |
| --- | --- |
| Knobs 1-4 | page's values. Piece page: tempo, density, felt, room |
| HOME, ENV, GLO | pages: Piece, Touch (rubato, dynamics, pedal, noise), Setup (age, width, piece length, lights) |
| SELECT | steps pages |
| ALGORITHM | felt |
| PRESETS | style. Each keeps its own settings |
| PLAY | play / rest |
| EDIT | next piece |
| REC | repeat: this piece plays on |
| OCT- / OCT+ | keys' octave |
| Keys | play along |
| SAVE | saves. Held: style back to its recipe |

Hold any button for its help card. Settings save themselves at a quiet moment. USB audio follows MASTER.

## Styles

Erik's Bowler, Slow Carousel, Velvet Lid, Paper Lanterns, Hammer Rail, Una Corda, Lemon Peel, Upright in 4B, Milk
Teeth, Row Q, Seat 9, Blue Pencil, Cold Radiator, Iron Pier, Coat Check.

New in 1.1: Laundromat, Bicycle Spokes, Revolving Door (arpeggios); Pew Cushion, Sexton's Keys (hymn); Tip Jar,
Brass Spittoon, Sleeve Garter (stride); Sunken Steeple, Flaxen Braid, Linen Sails (planing); Crib Mobile, Rocking
Horse (lullaby); Wet Ring, Mop Bucket, Bent Nickel (blues).

New in 1.2: Pawn Ticket, Wilted Corsage, Spare Key (minor blues).

New in 1.3: Swan Boat, Plaster Saint, Bone China (soft-pedal ambient: a few slow major-seventh, add9 and Lydian
chords, rolled gently with the una corda down and left to ring into each other, a single high note now and then,
in a long hall with a soft echo). Saves from 1.0, 1.1 and 1.2 carry over.

## Credits

Built on [AMB-1](https://github.com/charlesvestal/fm1-amb) by Charles Vestal (its platform use, knob strip, help
cards, screen reader), on [fm1-base](https://github.com/charlesvestal/fm1-base) and
[felucca-bsp](https://github.com/hugelton/felucca-bsp), from Felucca by Leo Kuroshita (Hügelton Instruments).
MPL-2.0: see `LICENSING.md`.
