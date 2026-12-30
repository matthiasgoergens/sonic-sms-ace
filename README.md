# Sonic turns into Mario: running your own code in Sonic the Hedgehog (Master System)

**Video: [Sonic on the Master System turns into Super Mario Bros. 3](https://youtu.be/ePN2qByx9eo)**

Sonic the Hedgehog on the Sega Master System, played with nothing but controller presses and the pause button, ends up running a program that comes in through the controller ports. The program here lets the Super Mario Bros. 3 curtain fall over Sonic's level and then shows World 1-1 of Super Mario Bros. 3, with sound.

It works in two emulators. It has not been tried on a real console, and three things are still set by hand, see [What is still set by hand](#what-is-still-set-by-hand).

There is no game data in this repository. You need your own copies of both games to rebuild the show.

## What happens

1. **The slip.** In Labyrinth Zone Act 1, Sonic rises in the first water shaft (x 027F, y 033A). The game switches back from ROM bank 15 to bank 2 at 4A20 and notes the new bank in its memory right after, at 4A23. The frame interrupt puts back whichever bank is noted, so if it lands exactly between the two, a window of about 13 processor cycles, the game goes on with bank 15. A game loop has to take almost exactly one video frame for that. A single press of pause moves the timing into the window.
2. **The damage.** In a level with water the game does `call z,91EB` in every 256th loop. With bank 15 mapped in, that runs data as code, which writes a few bytes to 0x10 − y, which is in the sound engine's memory. At the next loop point of that music track, the sound engine jumps to EDA0.
3. **The slide.** EDA0 to EFFF is empty memory. The processor runs through the zeros, which do nothing, into the table of sprites at D000. A big bubble at screen position (E5, B2) makes that table start with `E5 B2 40 ED B2`, which as code is `push hl; or d; ld b,b; inir`. Register C happens to hold DA, a mirror of the controller port, so 256 controller states are written to EDA0 and then run.
4. **The loader.** [`payload/mk.py`](payload/mk.py) builds the controller bytes: stage 1 is written with bytes that never need opposite directions, stage 2 is 19 bytes long, and stage 3 is any program of 256 bytes. All of it takes 789 controller reads.
5. **The show.** Stage 3 is a 168-byte player ([`payload/player.py`](payload/player.py)). It reads chunks for the video and sound chips from the controller, two reads per byte. [`show/curtain.h`](show/curtain.h) draws the curtain over the frozen Sonic picture, erases the sprites behind it line by line, and hands over to the SMB3 pictures while the curtain is closed. [`show/pictures.h`](show/pictures.h) turns the recorded SMB3 pictures into tiles, sprites and tones for the Master System.

World 1-1 is a recording that is played back. You can't control Mario.

No press in the run, the loader or the show needs up+down or left+right. The run uses controller 1 and pause, once to hit the window and once to go on. The loader and the show also use up and down of controller 2, because they share a port with controller 1. They change the controller for every read, many times per video frame and about 4 microseconds apart at the closest, so on a console this needs a device in the ports, not hands.

## Rebuild it

You need Linux, g++ with C++17 and Python 3, and ffmpeg for the video.

| Game | Size | CRC32 | SHA-1 |
| --- | --- | --- | --- |
| Sonic the Hedgehog (USA, Europe, Brazil), Master System | 262,144 | B519E833 | 6b9677e4a9abb37765d6db4658f4324251807e07 |
| Super Mario Bros. 3, NES, with the 16-byte iNES header | 393,232 | 0B742B33 | 6bd518e85eb46a4252af07910f61036e84b020d1 |

```
bash build.sh sonic.sms smb3.nes out video
```

This runs the loader from power-on, records the SMB3 pictures, builds the controller stream and plays it, and writes `out/video.mp4`. Leave out `video` if you only want the checks. The stream holds the recorded pictures and sound of SMB3, so it isn't in here. The script compares yours with its SHA-256:

```
8782d0ab30f09fb7fd75fd7e3f4f7ecc958575f4427b5cd68634a3ef4eca24cc  out/stream.bin
```

To repeat the checks in Gearsystem as well, get its source (we used commit 5df4bb34) and add its folder:

```
bash build.sh sonic.sms smb3.nes out gearsystem=/path/to/gearsystem
```

## What was checked

| | our core (`core/`) | Gearsystem |
| --- | --- | --- |
| Run from power-on | takeover in frame 1764 | the memory D200 to DBFF is the same in all 1,082 game loops |
| Loader | test program runs after 789 reads | the same, after 789 reads |
| Curtain | all pictures exact | all but the first exact |
| Whole show | 2,562 of 2,572 pictures exact | 2,561 of 2,574 pictures exact |

The SMB3 pictures that aren't exact come where many tiles change at once and don't all arrive in time. In Gearsystem the first one still shows four of Sonic's tiles that the game itself had overwritten, and the player puts them back.

The processor in our core passes zexdoc and zexall (`core/zex.cpp` runs them).

## What is still set by hand

- **The level.** The first level to load is made Labyrinth Act 1 by writing its number to D23E. The nine acts before it aren't part of the run yet.
- **The loop counter.** D223 gets the value EE when the level loads. It stands for how long the levels before took.
- **The start of the picture.** The run needs the video chip and the processor to start in a certain relation. Our core starts the picture at line 0, and Gearsystem gets a head start of 59,736 cycles to match. What a console does at power-on may differ, and the window is only about 13 cycles wide.

## What is where

- `run/`: `run.txt` is the run, one line per video frame with the controller port in hex (a pressed button is a 0) and pause. `loader-test.bin` has the 789 controller states of the loader with a small test program. `hit.txt` is the first part of the run, up to the slip. `play.cpp` plays them.
- `core/`: a small Master System core with exact timing for this purpose. A savestate is a plain copy.
- `payload/`: the loader and the player.
- `nes/`: a small NES core with the mappers MMC1 and MMC3, the inputs for World 1-1 (`movie-1-1.txt`: number of frames, buttons in hex), the program that records it, and the search that found the inputs.
- `show/`: builds and plays the show.
- `crosscheck/`: the same in Gearsystem.
- `search/`: `near6.cpp` looks for more hits near a known one, `reach7.cpp` finds the presses that bring the bubble to its place, and `full.cpp` joins both into a run. The first hit came out of a long line of earlier search programs that aren't here.

To see both searches at work (the first one finds new hits, usually within a few minutes, and writes them to `hit-*.txt`):

```
g++ -O2 -std=c++17 -o near6 search/near6.cpp core/z80.cpp core/video.cpp
HITF=run/hit.txt KM=60 ./near6 sonic.sms 9 14 100 hit 5000 27C 29A FFFF 33A 377
g++ -O2 -std=c++17 -o reach7 search/reach7.cpp core/z80.cpp core/video.cpp
UP=10 ./reach7 sonic.sms run/hit.txt 220 1 run/loader-test.bin
```

## Thanks

- Kroc Camen for the [public domain disassembly of the game](https://github.com/Resilixia/sonic1-sms-oz80), which made it possible to read what goes wrong.
- The TASVideos runs [5129S](https://tasvideos.org/5129S) and [6255S](https://tasvideos.org/6255S). The second one already uses a bank slip close to this one, in the lookup at 49E9.
- Ignacio Sánchez for [Gearsystem](https://github.com/drhelius/Gearsystem), the second opinion. It is GPL-3.0, and none of its code is in here.
- Charles MacDonald and Thomas Harte on the SMS Power forum, and nukeykt with the [decapped chips in Verilog](https://github.com/nukeykt/Nuked-SMS-FPGA), for when the console looks at the pause button.
- Frank D. Cringle for the Z80 test programs zexdoc and zexall.

## Licence

The code here is under the [MIT licence](LICENSE). It covers this code only, not the two games: Sonic the Hedgehog belongs to Sega and Super Mario Bros. 3 to Nintendo, and this project has nothing to do with either.
