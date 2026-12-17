# WEATHERVANE

An old weather station on a headland, played as music on the M-VAVE FM-1. It plays by itself from power-on.

![Copper Cockerel](docs/img/screen-weathervane.png)

## What it plays

The vane on top of the mast turns with the wind, and the way it points chooses the chord. When the wind backs or
veers, the harmony moves one step to a neighbouring chord that shares most of its notes. The guy-wires hum the
chord's notes when the wind crosses them, louder in the gusts and thinner in the lulls. The anemometer cups spin up
to a soft whirr whose pitch follows the wind speed and settles on a note of the chord. Out at sea a radio buoy
pings now and then. In the hut the barometer ticks and the teleprinter chatters quietly when a forecast comes in.

Each station goes through a day of weather: a calm morning, a front coming in with rain and a falling glass, a gale
in the afternoon, then clearing showers and a settled night. The wind, sea and rain have their own level.

## Controls

| Control | Does |
| --- | --- |
| Knobs 1-4 | the page's values |
| HOME | Weather: wind, gusts, fronts, length of the day |
| ENV | Sound: tone, breath, whirr, room |
| GLO | Setup: width, pings, touch, lights |
| FX | Mix: wires, buoy, station, weather (off to +6 dB, kept across stations) |
| SELECT | steps through the pages |
| ALGORITHM | weather level |
| PRESETS | station; each keeps its own settings and its own day |
| PLAY | play or rest |
| EDIT | moves on to the next part of the day |
| REC | holds the weather where it is; press again to let it go on |
| Keys | hum a wire on the nearest note of the chord |
| OCT- / OCT+ | the keys' octave |
| SAVE | saves; held, the station's knobs go back to its recipe |

Hold any button for its help card. Settings save themselves at a quiet moment, and each station's day at most
hourly.

## Stations

Copper Cockerel, Stevenson Screen, Mackerel Sky, Rising Slowly, Squally Later, Moderate or Good, Barograph Ink,
Isobar, Occluded, Sule Skerry, Station Cat, Wet Bulb.

## Credits

Built on [AMB-1](https://github.com/charlesvestal/fm1-amb) by Charles Vestal (its platform use, knob strip, help
cards, screen reader), on [fm1-base](https://github.com/charlesvestal/fm1-base) and
[felucca-bsp](https://github.com/hugelton/felucca-bsp), from Felucca by Leo Kuroshita (Hügelton Instruments).
MPL-2.0: see `LICENSING.md`.
