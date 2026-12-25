<img width="1280" height="960" alt="KOTS-Enhanced 2026-12-25 16-00-34-80" src="https://github.com/user-attachments/assets/634fdc0b-ba3e-4231-a589-8dab82944be3" />


# Knights of the Sky Enhanced

Version 1.0.0

In 1990 MicroProse released [**Knights of the Sky**](https://en.wikipedia.org/wiki/Knights_of_the_Sky),
a flight simulation of the First World War designed by Jeff Briggs. You fly for
the British, French or Germans over the Western Front, from the spring of 1916 to
the winter of 1918, in aircraft such as the Sopwith Camel, the Nieuport 17 and the
Spad 13. You take on patrols and balloons, follow the rumours about Immelmann,
Boelcke and Von Richthofen, and try to become the Ace of Aces.

Knights of the Sky Enhanced lets you play the MS-DOS version of **Knights of the
Sky** on a modern Windows installation without the need to install DOSBox. You
need your own copy of the original game, which can be bought on
[GOG](https://www.gog.com/game/knights_of_the_sky) or
[Steam](https://store.steampowered.com/app/347270). The original programs run
inside a small PC emulation layer, shared with my other Enhanced projects. SDL3
handles the window, scaling, sound and controllers.

## What's enhanced

_Graphics_
- **High-resolution 3D view**: Besides the original 320x200 resolution, the game can be played in a new high-res mode at 1280 x 800. The cockpit, map and the texts keep their original pixels. (On by default, use Ctrl+F4 or the .ini to switch);
- **Smooth motion**: Aeroplanes and the camera now move at 60 fps, while the flight model still makes calculations at 20 fps. This gives you smooth views, while the game plays the same as before. (On by default, use `smooth=1` or `=0`);
- **Landscape colours**: Instead of the hard EGA colors, the sky, sea and fields use softer equivalents. The cockpit and the menus are unchanged. (On by default, use `colours=1` or `=0`);
- **Ground dots**: Small dark points on the grass and the sea help to show your height, speed and bank. (Off by default, use Ctrl+D, `ground_dots=1` or`=0`. Only in high-res mode);
- **CRT shader**: By default the picture looks like a VGA monitor of the time, with the CRT shaders of DOSBox Staging 0.83. (On by default, use Ctrl+F6 to switch);
- **Display**: Window or full screen, with the original 4:3 aspect ratio, and *sharp*, *nearest* or *linear* scaling.

_Sound_
- **AdLib music and sound effects**: Emulated with Nuked-OPL3. This is the default.
- **Restored Roland MT-32 sound**: Emulated with Munt (you need the ROM files) or on a real MT-32 device. (Use `music=mt32` with `mt32_device=emulated` or `=[port]`).  A bug in the original game that silenced the engine in level flight is repaired.

_Gameplay_
- **Pace of the time**: The faster your original PC was, the faster the game ran. The enhanced version has a default pace that can be changed. (Default = 75, Use Ctrl+F11 or +F12, or set `flight_speed=`);
- **Flight model fix**: The original flight model rounded steering calculations down, making aeroplanes turn faster to one side or the other. Repaired by default; (Set `drift_fix=0` to restore the original flight model.
- **Rotary engines**: The manual mentioned that a rotary engine pulls an aeroplane to one side, but the game never did that. An option adds it for aeroplanes with such an engine. Off by default (use Ctrl+G, `gyro=1` or `=0`).
- **End a flight**: The original game had no option to quit a flight. Press Q twice to go back to the menu without landing.

_Controls_
- **Gamepad and flight sticks**: Play with a modern controller or a traditional joystick, also through a USB gameport adapter. The joystick calibration and the questions at the start are answered for you.
- **Menus**: The mouse points at the buttons and a click chooses. The D-pad and the stick move one step per push; the original missed or doubled pushes. A click or the A button skips the title.
- **Keyboard flying**: The arrow keys drive a smooth virtual joystick. The + and - of the numeric keypad also work the throttle.
- **Manual at hand**: F1 on the screen with the squadron insignia opens your own `Manual.pdf` at the right page.

_Fixes for te Steam-version_
- **The last update**: While the GOG-version has been updated to Rev. 2, the Steam-version is still Rev. 1. The enhanced version allows you to automatically download and patch the game. Your own files are not changed.
- **Copy-protection help**: Copy protection in the GOG-version is disabled, while the Steam-version makes you look up Squadron insignia. Pressing F1 during that screen pulls up the manual at the appropriate section.

Almost all of these options can be turned on or off in the ini file or with hotkeys. See the .ini file for more elaborate information and additional settings.

## Installation

1. Unzip `KOTS-Enhanced-1.0.0.zip` and copy `KOTS-Enhanced.exe` into the folder
   that holds `KNIGHTS.COM`, `FLIGHT.EXE` and `GAME.CAT`.
2. Start `KOTS-Enhanced.exe`.

On first start the program writes `kots-enhanced.ini` next to the exe. All
settings are in that file, each with a short explanation. A change takes effect
the next time you start the game.

### The Rev. 2 update

| Copy | Version | What happens |
|---|---|---|
| Original disks, Steam | 459.01 | updated to Rev. 2 (459.02) |
| GOG | 459.02, with an earlier `FLIGHT.EXE` | only `FLIGHT.EXE` is replaced by the last build |

The update is MicroProse's own `kots.zip`, which is not included here. When the
program finds version 459.01 it offers to download it from the
[Internet Archive](https://archive.org/details/KOTS_ZIP); nothing is fetched
unless you say yes. You can also get it by hand, for instance from
[Patches-Scrolls](https://www.patches-scrolls.de/patch/2368/7/26927), and put it
next to the program. The updated files go into the folder `kots-rev2`, where the
game then also saves its roster. Delete the folder to go back.

### The question from the manual

The original disks and the Steam version ask for a squadron insignia from the
manual; this program does not skip that question. The insignia are on pages 62
to 72. F1 opens `Manual.pdf` from the game folder (Steam's copy has it there), or
the file set with `manual=` in the ini file. GOG's own copy accepts any answer,
so there the screen is passed by itself (`skip_gog_question=0` shows it).

### Roland MT-32

Set `music=mt32` in the ini file and put the ROM files of an MT-32 or CM-32L in a
folder `mt32-roms` next to the program. They are recognised by their content, so
their names do not matter. For a real machine, set `mt32_device=` to (part of) the
name of its MIDI port; `kots-enhanced-sound.log` lists the ports and ROMs found.

## Keys

Keys of the game: O engine, < and > rudder, + and - throttle (with Shift: full or
closed), arrows or stick to fly, Enter fire, Del bomb, U free a jammed gun, L
automatic landing, Space map, 1-4 cockpit views, F1-F10 outside views, R replay,
Alt+P pause, Alt+Q leave the game without saving.

Added by Knights of the Sky Enhanced:

| Key | Action |
|---|---|
| Alt+Enter or F11 | Full screen on/off |
| F12 | Screenshot |
| Q, twice | End the flight (not head to head) |
| Ctrl+D | Ground dots on/off (saved) |
| Ctrl+F4 | High-resolution 3D view on/off (saved) |
| Ctrl+F6 | CRT shader on/off (saved) |
| Ctrl+F7 / Ctrl+F8 | Make the stick response less / more curved (saved) |
| Ctrl+F9 | Show speed, frame rate and CPU speed in the picture |
| Ctrl+F10 | Release or capture the mouse in flight |
| Ctrl+F11 / Ctrl+F12 | Slower / faster flight (saved) |
| Ctrl+G | Pull of a rotary engine on/off |

Q ends the flight as a landing on the spot: in the World War I campaign an
unfinished mission has failed, and far from home or behind the lines it takes
days or weeks to get back.

| Gamepad | Game |
|---|---|
| Left stick / right stick | Fly / look around (down: back) |
| A / B | Fire / bomb |
| X / Y | Engine / free a jammed gun |
| RT / LT | Throttle up / down |
| LB / RB | Rudder left / right |
| D-pad | F2 (up), land (down), F4 (left), cockpit (right); in menus: move |
| Start / Back | Pause / map |

## Known limits

- Head to head has hardly been tested.
- The high-resolution view, smooth motion and the other changes to the flight
  need Rev. 2. Without the update, version 459.01 runs as the original.
- With the CRT shader the high-resolution picture shows at most 400 lines.

## Building from source

The Windows build is cross-compiled on Linux with mingw-w64, a static SDL3 3.2
and a static libmt32emu from [Munt](https://github.com/munt/munt) (see
`build.sh`, which also builds the test runner). The emulation layer is in
`core/` (a git subtree of [ZWZ.DOS.Enhanced.Core](https://github.com/Zwarteziel/ZWZ.DOS.Enhanced.Core),
with a few additions for this game). The game profile and the changes to the
game are in `src/`.

`build/headless <gamedir> <ms> <script>` runs the game without a window from a
script with key presses, mouse clicks and screenshots, for tests.
`python3 src/make_icon.py` draws the icon again.

## Licences

- Knights of the Sky Enhanced source code, including the shared emulation layer:
  GPL-3.0-or-later, (c) 2026 Zwarteziel. See `LICENSE`.
- Munt / libmt32emu (linked statically in the Windows build): LGPL-2.1-or-later,
  (c) Dean Beeler, Jerome Fisher, Sergey V. Mikayev.
- Nuked-OPL3 (`core/third_party/opl3.c`, `opl3.h`): LGPL-2.1-or-later,
  (c) Nuke.YKT.
- CRT shaders and image adjustments (`core/third_party/dosbox-staging-shaders`):
  MIT, (c) The DOSBox Staging Team, Hyllian, Tyrells and others.
- SDL3 (linked statically in the Windows build): zlib licence.
- 8x8 BIOS font: derived from font8x8 by Daniel Hepper (public domain).
- Icon: original artwork made for this project, GPL-3.0-or-later.
- Knights of the Sky is (c) MicroProse. No game files, update files, manual or
  MT-32 ROMs are included.
