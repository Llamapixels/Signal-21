# Signal 21

A police job for GTA VI story mode. Sign on at a station, put on the uniform, take a patrol car out of the garage and work your shift: calls from dispatch, traffic stops, chases, arrests, detective cases, and a career from Cadet to Chief of Police.

![Night patrol](release/pictures/1%20cover%20-%20night%20patrol.jpg)

- 13 police stations, 14 patrol cars and 10 ranks
- 18 kinds of calls, and 9 things that happen on patrol without a call
- Traffic and street stops, detective cases, a warrant board and prisoner transfers
- Backup that drives to you: patrols, SWAT, K-9, helicopter, roadblock, ambulance, tow truck and prisoner transport
- More than 300 spoken radio clips
- Keyboard and controller

The full description is in [release/LANDING PAGE.md](release/LANDING%20PAGE.md).

## Play it

You need GTA VI on PC (game version 1.0.2.1, Xbox Series) and [ViceHook](https://github.com/0x000NULL/vicehook/releases). It was tested on larp-more-better with ViceHook 0.38.1 and 0.24.0. Don't use ViceHook 0.25.0 to 0.27.0: they can close the game at startup.

1. Download the zip from **Releases**. The green "Code" button gives you the source, not the finished mod.
2. Copy everything in the zip's `mods` folder into your mods folder.
3. Start the game, load your story and press **F6**, or **LB + D-pad right** on a controller.

More help is in [release/REQUIREMENTS AND INSTALL.md](release/REQUIREMENTS%20AND%20INSTALL.md).

## What it does on your computer

It runs inside the game as a ViceHook plugin. It reads its sounds from the `Signal21` folder and keeps your settings and career in `Signal21.ini`, both in your mods folder. It writes messages to ViceHook's log. It doesn't use the internet or change the game's files.

## Build it yourself

You need Windows, Visual Studio with the C++ tools, and CMake 3.21 or newer. The ViceHook SDK is included.

    cmake -S . -B build -A x64
    cmake --build build --config Release

The mod is then `build/Release/Signal21.asi`. To play with it, put it in your mods folder together with `dist/Signal21`, which has the sounds and voices.

To make the release zip, with Python 3:

    python tools/pack.py

After a new build, delete `dist/Signal21.asi` first, so the new one is packed.

## Test it without the game

The tests run the mod's own source against a stand-in game, so you don't need GTA. In Git Bash, after the first `cmake` line above:

    sh test/run.sh
    sh test/random.sh

The first one builds everything and runs each test. The second plays random shifts.

## The source

`src/patrol.cpp` is the plugin itself. Start reading there. It includes the other files.

| File in `src` | What it is for |
|---|---|
| `call.h`, `crew.h`, `hostage.h` | Calls, stops, arrests, several suspects, hostage situations |
| `cases.h` | Detective cases, warrants, prisoner transfers, shift goals |
| `street.h` | Things that happen on patrol without a call |
| `units.h`, `partner.h` | Backup and the partner |
| `station.h` | Signing on, the locker and the garage |
| `outfits.h` | The uniform |
| `badge.h` | Calm officers, police gates and unlocked police cars |
| `people.h`, `looks.h` | Who people are, what they carry and wear |
| `chatter.h` | The other officers on the radio |
| `menu.h`, `ui.h` | The menu and everything drawn on screen |
| `data.h` | Stations, uniforms, cars, weapons and ranks |
| `core.h`, `common.h`, `near.h` | Settings, sounds, messages and helpers |
| `*.inc` | Lists written by the scripts in `tools` |

| Folder | What is in it |
|---|---|
| `test` | The stand-in game and the tests |
| `tools` | Scripts that make the voices, sounds, shop list and zip, and three small plugins for measuring things in the game |
| `dist/Signal21` | The finished sounds and voices |
| `release` | Texts and pictures for the mod page |
| `SDK` | ViceHook's SDK |

`tools/voices.py` needs the Kokoro voice model, and `tools/stores.py` needs a place list. Neither is included. You only need them to make the voices or the shop list again.

## License and credits

Free software under the [GNU GPL v3](LICENSE). The parts made by others keep their own licenses. They are listed in [NOTICE.md](NOTICE.md) and [release/CREDITS.txt](release/CREDITS.txt).

The radio voices are computer-made. No voices from the game's actors were copied or imitated.

Not affiliated with or endorsed by Rockstar Games, Take-Two or any real police department.
