# fm1-firmware

Custom firmware for the M-VAVE FM-1 pocket synth, plus a Windows flasher. Every firmware plays by itself from
power-on. Music generators write endless songs in one genre. Worlds run a small scene that plays itself and changes
over hours. Each has its own presets and a screen that moves with the music.

## Music generators

- [Felt Piano](felt-piano): solo piano. Satie-like waltzes, chorales, stride, slow and minor blues.
- [Juke Joint](juke-joint): blues trio in a back room, harmonica sitting in.
- [Organ Trio](organ-trio): soul-jazz Hammond, guitar and drums, with a rotating speaker.
- [Jazz Trio](jazz-trio): piano, walking bass, brushes, bebop lines.
- [Bossa Lounge](bossa-lounge): nylon guitar, brushes, upright bass, flute or vibes.
- [City Pop](city-pop): 1980s Japanese city pop.
- [Lofi Radio](lofi-radio): lo-fi hip-hop radio with dusty keys and swung drums.
- [Dub Desk](dub-desk): roots dub with an engineer riding the delays.
- [Deep House Decks](deep-house): two-deck deep house set, long blends.
- [Night Drive](night-drive): synthwave down a neon grid road.
- [Minimal Machine](minimal-machine): minimal techno from phasing loops.
- [Chip Tracker](chip-tracker): 8-bit game music, written live in a tracker.
- [FM Chip](fm-chip): 16-bit FM game music. Six channels, register view.
- [Gamelan](gamelan): pelog and slendro, gong to gong.
- [Patch Bay](patch-bay): modular synth that re-patches itself, always in key.

## Worlds

- [Cave](cave): drips ring tuned stalagmites that grow and retune over hours.
- [Rigging](rigging): tall ship whose ropes the wind plays. Course moves the harmony.
- [Kite Hill](kite-hill): kite lines hum chord tones through a windy day.
- [Tide Clock](tide-clock): small coast that follows the time of day.
- [Night Train](night-train): endless journey, landscapes and stations.
- [Tavern](tavern): folk session where regulars come in, trade tunes and go home.
- [Monastery](monastery): monks sing the hours over a drone.
- [Pond](pond): fish carry notes. Fish that meet play a chord.
- [Garden](garden): keys plant melodies that grow, flower and seed.

## Ambient

- [AMB-1 Drift](amb1-drift): AMB-1 wandering between 24 pieces, with new sounds.
- [Shortwave](shortwave): ambient stations on a scanning dial.
- [Decay Loops](decay-loops): tape loops that fall apart as they play.

Packages are on the [releases page](https://github.com/ashtonwallen/fm1-firmware/releases).

## Status

All pass their tests in the host simulator. Most have also run on a real FM-1. The newest haven't been tried on
hardware yet. Puya and UC25HQ80 flash chips both work.

## Flasher

[flasher](flasher) is a Windows app built around [M-Flasher](https://github.com/jvitkauskas/m-flasher). It checks the
chip and SHA-256, backs up the whole flash, writes and verifies the firmware, and restarts the device. It also sets up
USB audio so the FM-1 plays into the PC without becoming its output.

## Build

Builds run in WSL Ubuntu with JieLi's toolchain. Run `.wsl-setup.sh` once, then in a firmware's folder:

```
./build.sh --release 1.0     # package in app/build/
./build.sh --host            # simulator
sh tests/run_tests.sh        # tests
```

Clone with `--recursive`: `base/` in each firmware is a git submodule.

## Credits and licence

Built on [fm1-base](https://github.com/charlesvestal/fm1-base) and [AMB-1](https://github.com/charlesvestal/fm1-amb)
by Charles Vestal, and [felucca-bsp](https://github.com/hugelton/felucca-bsp). MPL-2.0. Fonts under SIL OFL 1.1.
See each folder's `LICENSING.md`. M-VAVE and FM-1 are trademarks of their owners. This project isn't affiliated
with them.
