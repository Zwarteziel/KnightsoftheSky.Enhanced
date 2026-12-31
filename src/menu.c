/* Knights of the Sky Enhanced - its own settings in the settings menu
 * (Ctrl+M; core/host/menu.h). The settings of the core are in the core; the
 * values and their defaults come from ini_read and ini_write. To add a
 * setting: a line in ini_write and ini_read, and one here. GPL-3.0-or-later. */
#include "kots.h"

#define NEW_OLD "0=original|1=new"

const MenuItem kots_menu[] = {
    /* ---- Graphics */
    {"Graphics", "game", "smooth", "Smooth motion", "0=20 pictures|1=60 pictures", .after = "hires", .help =
        "The pictures a second of the aeroplanes and the view. The original has 20. The flight model is the same in both."},
    {"Graphics", "game", "time_of_day", "Time of day", "mission=as ordered|day=day|dawn=dawn|dusk=dusk|random=random", .help =
        "The light of a flight. as ordered = the time in the orders of a mission. It only changes what you see. Ctrl+T switches it."},
    {"Graphics", "game", "haze", "Haze", MENU_ONOFF, .help =
        "Haze in the distance, in the high-resolution 3D view."},
    {"Graphics", "game", "colours", "Landscape colours", "0=original|1=soft", .help =
        "Softer earth, sea and field colours, or the hard EGA colours of the original."},
    {"Graphics", "game", "view_distance", "See further", MENU_ONOFF, .help =
        "More of the land, and trees, houses and aerodromes at up to about twice the distance."},
    {"Graphics", "game", "far_detail", "Full shapes far off", MENU_ONOFF, .help =
        "Trees, houses and other objects keep their full shape at a distance. In the original far trees are three sticks."},
    {"Graphics", "game", "trees", "Trees", NEW_OLD, .help =
        "Firs and broad-leaved trees with a trunk and a crown, or the two crossed triangles of the original."},
    {"Graphics", "game", "hills", "Hills", MENU_ONOFF, .help =
        "Low hills in open country. They are in the files of the game, but only the Amiga showed them. You cannot hit them."},
    {"Graphics", "game", "effects", "Fire and smoke", NEW_OLD, .help =
        "Fire, smoke that rises and stays, also over destroyed buildings, burning balloons, and earth thrown up by bombs, or the stars of the original."},

    /* ---- Sound */
    {"Sound", "game", "sound", "Sound", "0=off|1=on|speaker=PC speaker", .flags = MENU_RESTART, .help =
        "on = with the sound card chosen here."},
    {"Sound", "game", "music", "Sound card", "adlib=AdLib|mt32=Roland MT-32", .flags = MENU_RESTART, .help =
        "The MT-32 needs its ROM files, or a real one on a MIDI port. Without them the game plays AdLib."},
    {"Sound", "game", "mt32_model", "Roland model", "mt32=MT-32|cm32l=CM-32L", .flags = MENU_RESTART, .help =
        "Which one is emulated, from ROM files in a folder mt32-roms. When they are missing: the other one, or AdLib."},
    {"Sound", "game", "mt32_volume", "MT-32 volume", NULL, 0, 300, 10, "%", .help =
        "The volume of the emulated MT-32, next to that of everything together."},
    {"Sound", "game", "mt32_rev0", "Slow for old MT-32", MENU_ONOFF, .flags = MENU_RESTART, .help =
        "A pause after long messages, which a real MT-32 of the first generation needs. Only for a MIDI port."},

    /* ---- Gameplay */
    {"Gameplay", "game", "flight_speed", "Flight speed", "38=38%|43=43%|50=50%|60=60%|75=75%|100=100%", .help =
        "100 = a 386 or better. A 286 at 8 MHz comes to about 35, a fast 286 to about 60. Ctrl+F11 and Ctrl+F12 change it."},
    {"Gameplay", "game", "drift_fix", "Fly straight", MENU_ONOFF, .help =
        "Repairs a rounding error: with the stick let go the aeroplane flies straight, and it turns as fast to the left as to the right."},
    {"Gameplay", "game", "gyro", "Rotary engines", "0=original|1=gyroscope", .help =
        "They pull to one side, as the manual says: the nose rises in a left turn and drops in a right turn. Ctrl+G switches it."},
    {"Gameplay", "game", "gyro_strength", "Gyroscope strength", NULL, 0, 300, 10, "%", .help =
        "100 is normal, 200 twice as strong."},
    {"Gameplay", "game", "engine_damage", "Engine damage", MENU_ONOFF, .help =
        "Not in the original: a hit can damage an engine, yours too. It loses power, misses and smokes. Not head to head. Ctrl+E switches it."},
    {"Gameplay", "game", "damage_reports", "Damage reports", MENU_ONOFF, .help =
        "Tells what no longer works, and which part of an opponent you damaged."},
    {"Gameplay", "game", "traffic", "Lorries on the roads", MENU_ONOFF, .help =
        "Green ones west of the front and grey ones east of it, as in the Amiga version."},
    {"Gameplay", "game", "traffic_hits", "Lorries can be hit", MENU_ONOFF, .help =
        "Three bullets or a bomb destroy one. It does not count for a mission or your score."},

    /* ---- System */
    {"System", "game", "mips", "CPU speed", NULL, 10, 200, 5, " MIPS", .help =
        "Leave it at 40. Below about 20 the motion becomes uneven. For a slower game use Flight speed on the tab Gameplay."},
    {"System", "game", "offer_update", "Offer the update", MENU_ONOFF, .flags = MENU_RESTART, .help =
        "Version 1 of the game without its update: offer to download it at the start."},
    {"System", "game", "skip_gog_question", "Skip GOG's question", MENU_ONOFF, .flags = MENU_RESTART, .help =
        "The copy of GOG takes any answer to the question from the manual: pass that screen by itself."},
    {0}
};

/* the colours of "custom" in this game: canvas and wood, with the red of the
 * cockades; the player can change them in the menu */
const char kots_menu_custom[] =
    "window=#1c140a window_line=#b8925a title=#f4e6c2 title_back=#1c140a panel=#1c140a line=#b8925a tab=#b8925a "
    "tab_on=#ffffff tab_back=#a81c24 text=#d8bc8a value=#f4e6c2 select=#ffffff select_back=#2a4f8f head=#f4e6c2";

/* what a button can do: the keys of the game, as in its manual */
const char kots_menu_actions[] =
    "joy1=Fire|joy2=Drop bomb|O=Engine on/off|U=Free the gun|PLUS=Throttle up|MINUS=Throttle down|"
    "COMMA=Rudder left|PERIOD=Rudder right|L=Land|SPACE=Map|"
    "1=Cockpit|2=Look back|3=Look left|4=Look right|2/1=Back, held|3/1=Left, held|4/1=Right, held|"
    "F2=Tactical view|F4=Chase plane|F1=View F1|F3=View F3|F5=View F5|F6=View F6|F7=View F7|F8=View F8|F9=View F9|F10=View F10|"
    "R=Replay|ALT+P=Pause|Q=End: twice|ENTER=Enter|ESC=Esc|none=nothing";
