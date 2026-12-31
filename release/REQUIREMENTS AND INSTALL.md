# Signal 21: requirements and install

## Requirements

| You need | Notes |
|---|---|
| GTA VI story mode on PC | Game version **1.0.2.1** (Xbox Series), started with a launcher that loads mods. Tested on **larp-more-better**. |
| [ViceHook](https://github.com/0x000NULL/vicehook/releases) | Tested with **0.38.1** and 0.24.0. Don't use 0.25.0 to 0.27.0: they can close the game at startup, with or without this mod. That was fixed in 0.27.1. |
| A save where you can walk around freely | A new game starts with a long intro. Finish that first. |
| About 12 MB of free space | |

You don't need a mod menu, VISE or an internet connection. Signal 21 has its own menu.

Don't run it together with another police mod, such as Leonida Dispatch.

## Install

1. Install **ViceHook** first if you don't have it, and start the game once to see that it works.
2. Close the game.
3. Find your mods folder. It's the one your other `.asi` mods are in:

   | Launcher | Mods folder |
   |---|---|
   | larp-more-better | `bin\mods` |
   | larp | `mods` beside `larp.exe` or its `bin` folder, or `%LOCALAPPDATA%\larp\mods` |
   | Vodka | `mods` beside `vodka.exe`, or `%LOCALAPPDATA%\VODKA\mods` |
   | VIctory | `%LOCALAPPDATA%\victory\mods` |

   Only larp-more-better has been tested with this mod.
4. Extract the zip, open the `mods` folder in it and copy everything in there into your mods folder.
5. Start the game, load your story and press **F6**, or **LB + D-pad right** on a controller.

It should look like this:

```
your mods folder\
    Signal21.asi
    Signal21\
        sound\
        voice\
```

## Update

Close the game and copy the new files over the old ones. Your career and settings are kept.

## Remove

1. In the game, sign off, change into your own clothes and save.
2. Close the game.
3. Delete `Signal21.asi`, `Signal21.ini` and the `Signal21` folder.

## If it doesn't work

**Nothing happens when I press F6.** Check that `Signal21.asi` is directly in your mods folder and not in a second `mods` folder inside it. Then open `ViceHook.log` and look for lines with `Signal21:`. If there's no new `ViceHook.log`, ViceHook itself isn't running.

**F6 already does something else.** After the first start there's a `Signal21.ini` beside `Signal21.asi`. Open it, change `menu=F6` to another key, such as `menu=F11`, and start the game again.

**The game closes at startup.** Check your ViceHook version. 0.25.0 to 0.27.0 have that problem.

**It says uniforms don't work on this version.** That part is made for game version 1.0.2.1. The rest of the mod still runs.

**The locker didn't give me a gun.** The game lets you carry two handguns and two long guns. If you're full, drop one and pick **Take gear** in the menu.

**I can't hear the radio.** Make sure you copied the `Signal21` folder too, and check the volumes under **Settings** in the menu.
