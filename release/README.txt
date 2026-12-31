Signal 21 v0.5.1 - a police job for GTA VI story mode
=====================================================

Sign on at a police station, put on the uniform, take a patrol car out of the
garage and work your shift: calls from dispatch, traffic stops, chases,
arrests, detective cases and a career from Cadet to Chief of Police.


WHAT YOU NEED
-------------
  - GTA VI story mode on PC, game version 1.0.2.1 (Xbox Series), and a save
    where you can walk around freely. A new game starts with a long intro.
  - ViceHook: https://github.com/0x000NULL/vicehook/releases
    Tested with 0.38.1 and 0.24.0. Don't use 0.25.0 to 0.27.0: they can close
    the game at startup, with or without this mod. That was fixed in 0.27.1.
  - Tested on larp-more-better. Vodka and other launchers may work but have
    not been tested. If a part of the uniform code doesn't fit your version,
    only the uniform switches off.

No other mods or menus are needed. Don't run it together with another police
mod, such as Leonida Dispatch: both would send you calls.


INSTALL
-------
  1. Close the game.
  2. Find your mods folder: the one your other .asi mods are in.
     In larp-more-better that is bin\mods.
  3. Open the "mods" folder in this zip and copy everything in it into yours.

It should then look like this:

    your mods folder\
        Signal21.asi
        Signal21\         (sounds and radio voices)

  4. Start the game, load your story and press F6.

Update:   copy the new files over the old ones. Your career is kept.
Remove:   sign off and change into your own clothes first, save, then delete
          Signal21.asi, Signal21.ini and the Signal21 folder.


CONTROLS
--------
                         Keyboard        Controller
  Open the menu          F6              LB + d-pad right
  Move in the menu       Arrow keys      D-pad
  Select                 Enter           A
  Back                   Backspace       B
  The action on screen   E               D-pad right
  Accept a call          E               D-pad right, twice quickly
  Menu size              - and +         under Settings

The action on screen changes with what you do: accept a call, pull a car
over, talk to someone, arrest them.

The menu key can be changed in Signal21.ini, which appears beside
Signal21.asi after the first start.


YOUR FIRST SHIFT
----------------
  1. Press F6 and set a route to the nearest police station. There are 13.
  2. Walk to the blue ring by the door and sign on. You get the uniform and
     your gear.
  3. Go to the garage at the station and pick a patrol car.
  4. Drive around. Dispatch calls you; accept with E, or two quick taps of
     d-pad right. You can also ask for a call in the menu, or just patrol and
     see what happens.
  5. When you have someone in handcuffs, request transport or take them to a
     station yourself. Taking them yourself pays more.


WHAT THERE IS TO DO
-------------------
  - 18 kinds of calls, from a shoplifter to a hostage situation
  - 9 things that happen while you patrol, without a call: a mugging, a street
    race, a drunk driver, a car crash and more
  - Traffic stops and street stops: ID, warrants, plates, questions, breath
    test, drug swab, searches, warnings, tickets, arrest
  - Detective cases: search the scene, question the witness, rule out suspects
  - A warrant board, and prisoner transfers that may be ambushed
  - Backup you can call: patrols, SWAT, K-9, helicopter, roadblock, ambulance,
    tow truck, prisoner transport. A partner can ride along.
  - Three goals per shift for extra pay


RANKS
-----
Cadet 0 calls, Officer 3, Senior Officer 15, Corporal 35, Sergeant 65,
Lieutenant 110, Captain 170, Major 250, Deputy Chief 350, Chief of Police 500.
A detective case counts as three calls. Higher ranks unlock patrol cars and
weapons. Don't want to wait? Settings > Unlock everything.


GOOD TO KNOW
------------
  - The uniform changes only your clothes. Your own clothes come back when the
    shift ends, and your own weapons are never taken away.
  - The game lets you carry two handguns and two long guns. If the locker
    can't give you one, drop one and pick Take gear in the menu.
  - You can wear the uniform off duty too, under Uniform in the menu.
  - On duty or in uniform, officers leave you alone, police gates open for you
    and parked police cars are unlocked. Each can be turned off in Settings.
  - Radio chatter, dispatch and menu sounds each have their own volume.
  - Sign off before you start a story mission.
  - The radio voices are computer-made. No voices from the game's actors were
    copied or imitated.


NOT FULLY TESTED YET
--------------------
  - Jason in uniform. All testing was done as Lucia.
  - Other mods that use F6 or d-pad right at the same time.
  - A setup with no other mods at all, and Vodka.


PROBLEMS?
---------
Look in ViceHook.log, beside ViceHook.dll, for lines with "Signal21:" and
include them when you report a problem.

Credits and licenses are in CREDITS.txt.
