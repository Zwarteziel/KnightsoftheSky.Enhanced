/* Knights of the Sky Enhanced - the Roland MT-32.
 * GPL-3.0-or-later.
 *
 * The game has a driver for it (RSOUND.KN, /AR): music, guns, explosions and
 * an engine with a sound of its own ("PlaneMotor") on an MPU-401 at 330h.
 * music=mt32 loads it and sends its MIDI to Munt or to a MIDI port.
 *
 * The driver has a mistake that silences the engine in flight. The music of
 * the menus leaves a volume slide running that has no end: the volume of MIDI
 * channel 2 goes up by one every third of a second, past 7Fh, where a byte is
 * no longer a volume but a command. When it gets to C7h, "change the
 * instrument of channel 8" is sent, which is the engine's channel; that cuts
 * its one long note, and the driver never starts it again. While the speed
 * changes, the engine's pitch messages come in between and spoil the command,
 * so it happens in level flight. Here a slide ends at 0 or 127.
 *   RSOUND.KN 1182 (after the volume is changed)   BX = the voice:
 *   +02 step of the slide   +0A volume */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "host.h"
#include "midi.h"
#include "roms.h"
#include "kots.h"

#define LOG_NAME "kots-enhanced-sound.log"

static int want, model = 1, rev0 = 1, volume = 100;     /* model: 1 = MT-32, 0 = CM-32L */
static char device[128] = "emulated", folder[1024];
static Synth *synth; static int to_nowhere;             /* opened by mt32_start, handed over by mt32_setup */
static char msg[700], rom_note[1300];
static uint32_t drv; static double looked;

void mt32_ini_write(FILE *f) {
    fprintf(f,
        "; Music and sound effects: adlib (default) or mt32 = Roland MT-32. sound= (below)\n"
        "; has to be on. mt32 plays AdLib when the ROM files or the MIDI port are not found\n"
        "music=%s\n"
        "; Where the MT-32 sound goes: emulated (Munt, needs the MT-32's ROM files) or the\n"
        "; name (or part of it) of a MIDI port with a real MT-32, e.g. UM-ONE. The MIDI\n"
        "; ports of this PC are listed in " LOG_NAME "\n"
        "mt32_device=%s\n"
        "; Which one is emulated: mt32 (default) or cm32l; the other when its ROMs are missing\n"
        "mt32_model=%s\n"
        "; Folder with the ROM files, recognised by their content, not their name. Empty =\n"
        "; look next to this program, in the game folder, the two folders above it and\n"
        "; DOSBox Staging's folder: first in folders called mt32-roms, MT-32, roms ..., then\n"
        "; in those places themselves and two levels of folders in them\n"
        "mt32_roms=%s\n"
        "; 1 = a pause after each SysEx message, which a real MT-32 of the first generation\n"
        "; needs (\"Exc. Buffer overflow\" otherwise). Only for a MIDI port\n"
        "mt32_rev0=%d\n"
        "; Volume of the emulated MT-32 in percent\n"
        "mt32_volume=%d\n", want ? "mt32" : "adlib", device, model ? "mt32" : "cm32l", folder, rev0, volume);
}

int mt32_ini_read(const char *k, const char *v) {
    if (!strcmp(k, "music")) want = !strcasecmp(v, "mt32") || !strcasecmp(v, "mt-32");
    else if (!strcmp(k, "mt32_device")) snprintf(device, sizeof device, "%s", v);
    else if (!strcmp(k, "mt32_model")) model = strcasecmp(v, "cm32l") && strcasecmp(v, "cm-32l");
    else if (!strcmp(k, "mt32_roms")) snprintf(folder, sizeof folder, "%s", v);
    else if (!strcmp(k, "mt32_rev0")) rev0 = atoi(v) != 0;
    else if (!strcmp(k, "mt32_volume")) { volume = atoi(v); if (volume < 0) volume = 0; if (volume > 300) volume = 300; }
    else return 0;
    return 1;
}

static int find_roms(const char *gamedir, int mt32, RomSet *r) {
    char base[1100], cand[5][1300]; const char *roots[5]; int n = 0;
    host_path("", base, sizeof base);
    if (folder[0]) snprintf(cand[n++], sizeof cand[0], "%s", folder);
    else {
        snprintf(cand[n++], sizeof cand[0], "%s.", base);
        if (gamedir[0]) {
            snprintf(cand[n++], sizeof cand[0], "%s", gamedir);
            snprintf(cand[n++], sizeof cand[0], "%s/..", gamedir);
            snprintf(cand[n++], sizeof cand[0], "%s/../..", gamedir);
        }
        const char *la = getenv("LOCALAPPDATA");
        if (la) snprintf(cand[n++], sizeof cand[0], "%s/DOSBox", la);
    }
    for (int i = 0; i < n; i++) roots[i] = cand[i];
    return roms_find(ROMS_MT32, roots, n, mt32 ? "mt32" : "cm32l", r);
}

const char *mt32_note(const char *key, const char *value) {
    if (strcmp(key, "mt32_model")) return NULL;
    if (device[0] && strcasecmp(device, "emulated")) return "MIDI port";   /* mt32_device= names a real one */
    int mt32 = strcasecmp(value, "cm32l") != 0;
    RomSet r;
    /* the other model's set is what the search gives when this one is not there */
    return find_roms(host_config() ? host_config()->gamedir : "", mt32, &r) && r.cm32l == !mt32 ? "ROM: found" : "no ROMs";
}

/* from GameInfo.build_args, which decides on the driver: 1 = the MT-32's */
int mt32_start(const Config *c) {
    char err[512] = "";
    msg[0] = rom_note[0] = 0;
    if (!want || !c->sound) return 0;
    if (synth || to_nowhere) return 1;
    if (!strcasecmp(device, "none")) { to_nowhere = 1; snprintf(msg, sizeof msg, "MT-32: the MIDI goes nowhere"); return 1; }   /* for tests */
    if (!device[0] || !strcasecmp(device, "emulated")) {
        RomSet r;
        if (find_roms(c->gamedir, model, &r)) {
            snprintf(rom_note, sizeof rom_note, "%s in %s", r.name, r.dir);
            synth_set_mt32_model(model);
            synth = synth_open(SYNTH_MT32EMU, r.dir, 44100, 0, err, sizeof err);
        } else snprintf(err, sizeof err, "no MT-32 ROM files found");
    } else synth = synth_open(SYNTH_PORT, device, 44100, rev0, err, sizeof err);
    if (synth) snprintf(msg, sizeof msg, "Sound: %s", synth_name(synth));
    else snprintf(msg, sizeof msg, "Sound: %s - AdLib instead", err);
    return synth != NULL;
}

/* from GameInfo.dos_setup */
void mt32_setup(Machine *m) {
    drv = 0; looked = 0;
    if (want) {
        char ports[1024]; synth_list_ports(ports, sizeof ports);
        machine_logf(m, 0, "MIDI ports: %s\n", ports[0] ? ports : "none");
        char base[1100], path[1300];
        host_path("", base, sizeof base); host_path(LOG_NAME, path, sizeof path);
        FILE *f = base[0] ? fopen(path, "w") : NULL;      /* not in the test runner */
        if (f) {
            fprintf(f, "%s\nROM files: %s\nMIDI ports of this PC (for mt32_device=): %s\n", msg[0] ? msg : "Sound is off (sound=)", rom_note[0] ? rom_note : "-", ports[0] ? ports : "none");
            fclose(f);
        }
    }
    if (rom_note[0]) machine_logf(m, 0, "MT-32 ROMs: %s\n", rom_note);
    if (msg[0]) { machine_logf(m, 0, "%s\n", msg); host_status(msg); }
    if (!synth && !to_nowhere) return;
    machine_enable_mpu(m);
    if (synth) { machine_set_synth(m, synth); synth = NULL; }   /* the machine closes it */
    m->music_volume = volume;
}

/* changed in the settings menu while the game runs */
void mt32_volume_changed(Machine *m) { m->music_volume = volume; }

/* from GameInfo.tick: the driver, once KNIGHTS.COM has loaded it */
void mt32_look(Machine *m) {
    static const uint8_t code[] = {0x8B, 0x5E, 0x04, 0x00, 0x47, 0x0A, 0x8B, 0x5E, 0x04, 0x8A, 0x47, 0x0A, 0x25, 0xFF, 0x00, 0x50};
    if (!m->mpu_on) return;
    if (drv) {
        if (!memcmp(m->mem + drv - 6, code, sizeof code)) { if (m->cpu.hook_n <= MT32_HOOK) m->cpu.hook_n = MT32_HOOK + 1; m->cpu.hook_lin[MT32_HOOK] = drv; return; }
        drv = 0; m->cpu.hook_lin[MT32_HOOK] = 0;
    }
    if (m->time_us < looked + 100000) return;
    looked = m->time_us;
    for (uint32_t i = 0x600; i < 0x9FF00; i++)
        if (m->mem[i] == code[0] && !memcmp(m->mem + i, code, sizeof code)) { drv = i + 6; m->cpu.hook_lin[MT32_HOOK] = drv; machine_logf(m, 0, "MT-32 driver found, volume slides limited\n"); return; }
}

void mt32_hook(Machine *m) {
    CPU *c = &m->cpu;
    uint8_t *v = m->mem + ((uint32_t)c->s[DS] << 4) + (uint16_t)CPU_W(c, BX);
    if (!(v[0x0A] & 0x80)) return;
    v[0x0A] = v[0x02] & 0x80 ? 0 : 127;
    v[0x02] = 0;
}
