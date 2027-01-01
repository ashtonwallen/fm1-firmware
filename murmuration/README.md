# MURMURATION

MURMURATION is ambient firmware for the M-VAVE FM-1. A flock of starlings flies over a marsh at the end of the day, and
the music follows its shape. It starts by itself when you switch the FM-1 on, and it opens differently each time.

![The flock over the reeds at sunset](docs/img/screen-murmuration.png)

## What it plays

Ten soft voices are spread along the flock. When the birds pull together, the voices meet on one note and its fifth.
When the flock stretches, they spread into a wide chord. A dark wave running through the birds is a slow shimmer in the
sound, and the chord changes each time the flock turns. A soft bass plays underneath, and a bird at the edge lights up
for each glassy note. The wings are a faint rush of noise.

After about ten minutes the flock lands in the reeds, it goes quiet, and the birds rise again in a new key. If you leave
the controls alone for half a minute, the picture fills the screen.

## Controls

| Control | What it does |
| --- | --- |
| HOME | Flock page: pace, stretch, notes, tone |
| ENV | Sound page: echo, space, shimmer, glide |
| GLO | Setup page: width, length, keys, lights |
| FX | Mix page: flock, bass, edge, wings |
| SELECT | Steps through the pages |
| ALGORITHM | Sets the tone |
| PRESETS | Changes the preset |
| PLAY | Plays or pauses |
| EDIT | Starts the next evening |
| REC | Holds the current passage, so it repeats |
| Keys | Play along with the chosen sound |
| OCT- / OCT+ | Moves the keys by an octave |
| SAVE | Saves; hold it to reset the preset's knobs |

You can hold any button to see its help card. Settings also save themselves at a quiet moment.

## Presets

Seven Neighbours, Ten Thousand, Thumbprint, Poplar Row, Iron Filings, Liquorice Cloud, Copper Underwing, Selvedge, Barley Sugar, Long Exposure, Spilt Pepper, Sort Sol, Held Breath.

## Credits

This is built on [AMB-1](https://github.com/charlesvestal/fm1-amb) by Charles Vestal, which provides the knob strip, help
cards and screen reader, and on [fm1-base](https://github.com/charlesvestal/fm1-base) and
[felucca-bsp](https://github.com/hugelton/felucca-bsp), from Felucca by Leo Kuroshita (Hügelton Instruments). The licence
is MPL-2.0, and the details are in `LICENSING.md`.
