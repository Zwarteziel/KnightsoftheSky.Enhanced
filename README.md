<img width="1280" height="960" alt="KOTS-Enhanced 2026-12-25 20-29-07-13" src="https://github.com/user-attachments/assets/0b0c6c5e-d659-4a50-b57c-76974817a001" />

# Knights of the Sky Enhanced

Version 2.0.0

In 1990 MicroProse released [**Knights of the Sky**](https://en.wikipedia.org/wiki/Knights_of_the_Sky),
a flight simulation of the First World War designed by Jeff Briggs. You fly for
the British or French over the Western Front, from the spring of 1916 to
the winter of 1918, in aircraft such as the Sopwith Camel and the Spad 13. You
take on patrols and balloons, follow the rumours about Immelmann, Boelcke and
Von Richthofen, and try to become the Ace of Aces.

Knights of the Sky Enhanced lets you play the MS-DOS version of **Knights of the
Sky** on a modern Windows installation without the need to install DOSBox. You
need your own copy of the original game, which can be bought on
[GOG](https://www.gog.com/game/knights_of_the_sky) or
[Steam](https://store.steampowered.com/app/347270). The original programs run
inside a small PC emulation layer, shared with my other Enhanced projects. SDL3
handles the window, scaling, sound and controllers.

## What's enhanced

_Graphics_
- **High-resolution 3D view**: Besides the original 320x200 resolution, the game can be played in a new high-res mode at 1280 x 800. The cockpit, map and the texts keep their original pixels.
- **Smooth motion**: Planes and the camera move at 60 fps, while the flight model still makes calculations at 20 fps. This gives you smooth views, while the game plays the same as the original. The outside views, the bomb view included, and the instant replay after a victory are just as smooth. The fps in the title bar counts the pictures: about 61 at every `flight_speed`.
- **Landscape colours**: Instead of the hard EGA colors the sky, sea and fields use softer equivalents.
- **Time of day**: It was always a sunny afternoon. The orders of a mission in the World War I campaign now have a time, as in the Amiga version: most missions are by day, some at daybreak and some at dusk, when the sun rises and sets over the front in that month. The sky and the light of the flight go with it. Other flights are by day. Ctrl+T switches between this, always day, dawn or dusk, and a random choice for every flight (`time_of_day` in the ini file). It only changes what you see.
- **Haze**: The land fades into the colour of the horizon in the distance. `haze=0` in the ini file switches it off, for the clear view of the original.
- **See further**: The original draws trees, houses and aerodromes only close to you. They now appear at up to about twice the distance, and more of the land is visible. `view_distance=0` gives the original.
- **Objects at a distance**: Far trees were three sticks that turned into triangles when you came closer. All objects on the ground now keep their full shape. `far_detail=0` gives the original.
- **Trees**: Every tree was two crossed triangles in one colour. There are now firs and broad-leaved trees with a trunk and a crown, each with its own height, in shades that follow the sun. They stand where the trees of the original stand. `trees=0` in the ini file gives the original.
- **Explosions and smoke**: A crash was one flickering star. It is now a ball of fire with flying pieces, a burning wreck and a column of smoke that you can see for about twenty seconds. Bombs and bullets throw up earth, or water over the sea, anti-aircraft fire leaves clouds, and a burning aeroplane trails smoke. It only changes what you see. `effects=0` in the ini file gives the original.
- **Hills**: Two models of low hills are hidden in the game's own files, but only the Amiga version used them. They now stand in open country, always in the same places, some as low as in the PC's files and some as high as on the Amiga, in shades of the grass around them. They are scenery: you cannot hit them. `hills=0` in the ini file removes them.
- **Traffic**: On the Amiga lorries drove along the roads, on the PC they only stood still. Now lorries drive here too, alone or up to six in a row: green ones west of the front, grey ones east of it. Three bullets or a bomb destroy one, and its wreck stays by the side of the road. It does not count for a mission or your score. In the ini file `traffic_hits=0` makes them scenery that you cannot hit, and `traffic=0` removes them.
- **Ground dots**: Small dark points on the grass and the sea help to show your height, speed and bank.
- **CRT shader**: By default the picture looks like a VGA monitor of the time, with the CRT shaders of DOSBox Staging.
- **Display**: Window or full screen, with the original 4:3 aspect ratio, and *sharp*, *nearest* or *linear* scaling.

_Sound_
- **AdLib music and sound effects**: Emulated with Nuked-OPL3. This is the default.
- **Restored Roland MT-32 sound**: Emulated with Munt (you need the ROM files) or on a real MT-32 device. A bug in the original game that silenced the engine in level flight is repaired.

_Gameplay_
- **Pacing**: The faster your original PC was, the faster the game ran. The enhanced version has a default pace that can be changed;
- **Flight model fix**: The original flight model rounded steering calculations down, making planes turn faster to one side or the other.
- **Rotary engines**: The manual mentioned that a rotary engine pulls an aeroplane to one side, but the game never did that. An option adds it for aeroplanes with such an engine. (Off by default)
- **Engine damage**: On the Amiga a hit could damage your engine, on the PC it could not. An option adds it: a damaged engine has less power, misses and smokes, a crippled one can hardly keep you in the air, and after a third hit it stops for good and you have to glide down. You can damage the engine of an opponent too. `engine_damage=1` in the ini file or Ctrl+E. (Off by default)
- **Damage reports**: When a control breaks, the message now says what you can no longer do, and whether bullets or flak did it. It stays for three seconds, and harmless hits no longer wipe it out. For an aeroplane that you hit, it names the part you damaged. The damage itself is the same as in the original. `damage_reports=0` in the ini file gives the original messages.
- **End flights**: The original game had no option to quit a flight. Press Q twice to go back to the menu without landing.

_Controls_
- **Gamepad and flight sticks**: Play with a modern controller or a traditional joystick, also through a USB gameport adapter. Joystick calibration is automatically done for you.
- **Keyboard flying**: The arrow keys drive a smooth virtual joystick. The + and - of the numeric keypad also work the throttle.
- **Mouse navigation**: Options in menus can now be clicked with a mouse pointer.

_Fixes for the Steam-version_
- **Auto update**: While the GOG-version has been updated to Rev. 2, the Steam-version is still Rev. 1. The enhanced version allows you to automatically download and patch the game. Your own files are not changed.
- **Copy-protection help**: Protection in the GOG-version is disabled by the publishers, while the Steam-version makes you look up Squadron insignia. Pressing F1 during that screen pulls up the manual at the appropriate section.

Almost all of these options can be turned on or off in the ini file or with hotkeys. See the .ini file for more elaborate information and additional settings.

## Installation

1. Unzip `KOTS-Enhanced-2.0.0.zip` and copy `KOTS-Enhanced.exe` into the folder
   that holds `KNIGHTS.COM`, `FLIGHT.EXE` and `GAME.CAT`.
2. Start `KOTS-Enhanced.exe`.

On first start the program writes `kots-enhanced.ini` next to the exe. All
settings are in that file, each with a short explanation. A change takes effect
the next time you start the game.

To update from an earlier version, replace only `KOTS-Enhanced.exe`. Your settings
and your pilots stay; new settings are added to the ini file by themselves.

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
| Ctrl+T | Time of day: by the mission orders, day, dawn, dusk, random (saved) |
| Ctrl+G | Pull of a rotary engine on/off |
| Ctrl+E | Engine damage on/off, in flight (saved) |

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

##
<img width="1280" height="960" alt="KOTS-Enhanced 2026-12-25 20-24-52-46" src="https://github.com/user-attachments/assets/ff2eef53-d813-4f08-87f0-8229903a20c6" />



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
- Characters of the DOS text screen (`core/pc/text_fonts.inc`): from the Ultimate Oldschool PC Font Pack
  by VileR (https://int10h.org/oldschool-pc-fonts/), CC BY-SA 4.0, changed from outlines to bits.
  See `core/third_party/LICENSE.oldschool-pc-fonts`.
- SDL3 (linked statically in the Windows build): zlib licence.
- 8x8 BIOS font: derived from font8x8 by Daniel Hepper (public domain).
- Icon: original artwork made for this project, GPL-3.0-or-later.
- Knights of the Sky is (c) MicroProse. No game files, update files, manual or
  MT-32 ROMs are included.
