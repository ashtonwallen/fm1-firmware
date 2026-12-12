# CARAVAN

A caravan crossing the desert, played as music on the M-VAVE FM-1. It plays by itself from power-on and never
arrives anywhere.

![Salt Road](docs/img/screen-caravan.png)

## What it plays

The caravan keeps its own clock, and a whole day takes about an hour and a half by default. At first light an oud
plays alone, slow taqasim that open on the tonic, climb the maqam and come home. Through the day the camels walk,
a frame drum keeps their pace, and the oud plays walking figures and short songs, with the ney joining now and
then. At the hottest hours the caravan slows down. At an oasis the whole band plays: oud and ney together on a
written tune, darbuka and riq under them. In the evening they play a sama'i by the fire, and at night one ney plays
under the stars with long rests between phrases. Now and then a sandstorm comes through and the camels kneel.

Every note comes from the route's maqam (Hijaz, Bayati, Rast, Saba, Kurd, Nahawand and others), tuned as the maqam
is played, with quarter tones only where it has them. Each route has a second maqam for the evening. The music is
written out by hand: tunes with a refrain that comes back, walking figures and taqasim gestures. The journey decides
who plays, how much and which piece, and the players add the slides, graces and tremolo.

The screen shows the caravan in silhouette under a sky that follows the hour, with the sun or the moon on its arc,
palms at an oasis, a tent and a fire at camp, and blowing sand in a storm.

## Controls

| Control | Does |
| --- | --- |
| Knobs 1-4 | the page's values |
| HOME | Caravan: pace, day length, oases, storms |
| ENV | Room: space, tone, width, ornament |
| GLO | Setup: desert level, hour, touch, lights |
| FX | Mix: oud, ney, drums, drone (off to +6 dB, kept across routes) |
| SELECT | steps through the pages |
| ALGORITHM | desert level (wind, sand, bells, fire, water) |
| PRESETS | route; each keeps its own settings and its own journey |
| PLAY | play or rest |
| EDIT | the musicians start their next tune |
| Keys | play the oud on the nearest note of the maqam |
| OCT- / OCT+ | the keys' octave |
| SAVE | saves; held, the route's knobs go back to its recipe |

Hold any button for its help card. Settings save themselves at a lull, and each route's journey at most hourly.

## Routes

Salt Road, Barchan, Tamarisk, Indigo Veil, Waterskin, Hamada, Frankincense, Five Wells, Khamsin, Hobble Rope,
Saddle Blanket, Date Stone.

## Credits

Version 1.1 is a rework of 1.0. I rewrote the music (written tunes, figures and taqasim in place of stitched
phrases, practiced maqam tuning, drum patterns played with dynamics and fills) and the voices (oud, ney, drums,
drone and the desert sounds), and gave the day a clearer shape. The routes, controls, screen and saves are the same.

Built on [AMB-1](https://github.com/charlesvestal/fm1-amb) by Charles Vestal (its platform use, knob strip, help
cards, screen reader), on [fm1-base](https://github.com/charlesvestal/fm1-base) and
[felucca-bsp](https://github.com/hugelton/felucca-bsp), from Felucca by Leo Kuroshita (Hügelton Instruments).
MPL-2.0: see `LICENSING.md`.
