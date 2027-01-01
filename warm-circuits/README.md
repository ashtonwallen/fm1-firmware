# WARM CIRCUITS

Electronic music in the style of 1990s bedroom records, for the M-VAVE FM-1. It plays original pieces by itself, one
after another, and starts at power-on.

![A piece playing on the desk](docs/img/screen-desk.png)

## What it plays

Each piece has a simple tune on a soft synth and a second line that answers it. Slow string pads, a round bass and a
small drum machine play underneath. There are 26 tunes, all written for this firmware, and each has its own chords. The
firmware picks a tune, a key, the sounds and the beat, then works out an order of sections with a build, a break
and an ending. The synths drift by a few cents, as old ones do.

The screen shows a desk at night. The lights on the drum machine follow its steps, the small keyboard shows the notes,
and the round scope draws the sound as it plays.

## Presets

- **Slow:** Library Van, Wobbly Tooth, Solder Smoke
- **Medium:** Lemon Battery, Satchel, Conkers, Ribbon Cable
- **Quick:** Double Maths, Gerbil Wheel, Balsa Glider, Fuse Wire, Anorak
- **Without drums:** Overhead Light

Library Van is hazy and a little out of tune, Wobbly Tooth has music boxes and several waltzes, and Fuse Wire has a slow
beat under a quick tempo.

## Controls

HOME, ENV and GLO open the Play, Sound and Setup pages. FX opens the Mix page, which sets the melody, pads, bass and
drums. PLAY rests, EDIT moves to the next piece, REC repeats the current one, and the keys play along. The ALGORITHM
knob sets how busy the drums are. Turn it all the way down for no drums. Holding any button except PLAY shows its help
card.

## Credits

Built on [AMB-1](https://github.com/charlesvestal/fm1-amb) by Charles Vestal, on
[fm1-base](https://github.com/charlesvestal/fm1-base) and [felucca-bsp](https://github.com/hugelton/felucca-bsp), from
Felucca by Leo Kuroshita (Hügelton Instruments). MPL-2.0: see `LICENSING.md`.
