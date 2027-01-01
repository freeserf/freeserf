Freeserf
========

Build status
------------
[![Windows Build Status](https://github.com/freeserf/freeserf/actions/workflows/windows.yml/badge.svg?branch=master)](https://github.com/freeserf/freeserf/actions/workflows/windows.yml)
[![Linux Build Status](https://github.com/freeserf/freeserf/actions/workflows/linux.yml/badge.svg?branch=master)](https://github.com/freeserf/freeserf/actions/workflows/linux.yml)
[![macOS Build Status](https://github.com/freeserf/freeserf/actions/workflows/macos.yml/badge.svg?branch=master)](https://github.com/freeserf/freeserf/actions/workflows/macos.yml)

Play
------
Copy the data file(s) from the original game to the same directory as freeserf. Alternatively you can put the data file in `~/.local/share/freeserf`. You may use data file(s) from DOS or Amiga game version.

* DOS game data file - one of: `SPAE.PA`, `SPAD.PA`, `SPAF.PA` or `SPAU.PA`, depending on the language of the game.
* Amiga game data files: `gfxheader`, `gfxfast`, `gfxchip`, `gfxpics`, `sounds`, `music`.

* DOS intro data files: `BLOCK1.PA`, `BLOCK2.PA`, `COOKIE.PA`, `0.PAL`, `1.PAL`, `2.PAL`, `3.PAL`, `4.PAL`, `5.PAL`, `7.PAL`. `6.PAL`, `SOUNDS.PA`,  `ADLINTRO.XMI` ,  `MPUINTRO.XMI`. 
- Amiga intro files: `SD00`, `US00`, `US02`, `PIC0`, `PIB1`, `PIC2`, `GA00`, `GA01`, `GA02`, `GAB2`, `GAC2`, `SMP0`, `SMP2`, `SML2`, `MUSI`,  `US03`, `US04`, `US06`, `PIC3`, `PIC4`, `PIC6`, `PIB5`, `GA03`, `GA04`, `KPIC`, `KMSK`, `SMP3`, `SMP4`, `SMP5`.

Keyboard gameplay controls:

* `1`, `2`, `3`, `4`, `5`: Activate one of the five buttons in the panel.
* `b`: Toggle overlay showing possibilities for constructions.
* `TAB`/SHIFT-`TAB`: Open next notification message; or return from last message.
* `+`/`-`: Increase/decrease game speed.
* `0`: Reset game speed.
* `p`: Pause game.
* `j`: Switch player.

Other keyboard controls:

* `F10`: Return to main menu to start a new game
* `s`: Enable/disable sounds playback
* `m`: Enable/disable music playback
* CTRL+`f`: Switch fullscreen mode on/off.
* CTRL+`z`: Save game in current directory.
* `[`/`]`: Zoom -/+


Audio
-----

To play back the sound track that is included in the original data files,
SDL3_mixer has to be enabled at compile-time. The music of the Amiga data
(MOD) needs no more setup. The MIDI music of the DOS data is played by
FluidSynth with a General MIDI SoundFont: the build downloads TimGM6mb
(GPL-2, about 6 MB) and installs it next to the program (CMake option
`ENABLE_SOUNDFONT`). FreeSerf also finds `TimGM6mb.sf2` next to the game
data, and `SDL_SOUNDFONTS` selects any other `.sf2` file. See the SDL3_mixer
documentation for more information.


Web build
---------
Install the [Emscripten SDK](https://emscripten.org/docs/getting_started/downloads.html),
copy the data files of the original game to `res/` (or set
`-DFREESERF_WEB_DATA_DIR=PATH`), then:

```
source /path/to/emsdk/emsdk_env.sh
emcmake cmake -S . -B build-web
cmake --build build-web --parallel
python3 -m http.server -d build-web
```

The page consists of `index.html`, `index.js`, `index.wasm` and `index.data`.
The last one contains the data files of the original game.

SDL3 and SDL3_mixer are built together with the game, from `vendor/SDL` and
`vendor/SDL_mixer` if they exist, else they are downloaded. Saved games and
settings are kept in the IndexedDB of the browser. The web build is in English
with the font of the game data; `-DENABLE_SDL3_TTF=ON -DENABLE_TRANSLATIONS=ON`
adds the translations.


Save games
----------
To load a save game file:

`$ freeserf -l FILE`

Freeserf will (try to) load save games from the original game, as well as saves from freeserf itself.
The game is paused after loading so press `p` to start the game.

Run `freeserf -h` for more info on command line options.


Bugs
----
Please report bugs at <https://github.com/freeserf/freeserf/issues>.


Development
-----------
The main source repository for this project is at <https://github.com/freeserf/freeserf>. See the HACKING document in the source code root for information on how to compile and how to contribute.
