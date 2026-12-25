/* Knights of the Sky Enhanced - the Rev. 2 update. GPL-3.0-or-later.
 *
 * MicroProse's update (KOTS.ZIP, 1991) replaces 16 files of version 459.01.
 * It is not part of this program: the player puts the zip in the game
 * folder, or lets offer.c fetch it. When the game there is older, the new files are unpacked into the
 * folder kots-rev2, which the core lays over the game folder
 * (machine_set_overlay). The game's own files are never changed; deleting
 * kots-rev2 gives the old version back (and removes the roster saved since).
 *
 * GOG's copy is Rev. 2 with an earlier build of FLIGHT.EXE than the update
 * holds: there only that file is taken. GOG's ID.EXE is left alone. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "kots.h"
#include "hle.h"

#define CRC_SU_REV1 0xfbf47462u
#define CRC_SU_REV2 0x1db76eb1u
#define CRC_FLIGHT_GOG 0x2239987bu
#define DIR_REV2 "kots-rev2"

static const struct { const char *name; uint32_t crc, size; } files[] = {
    {"ASOUND.KN", 0xa84e5670u, 13584}, {"DS.EXE", 0x6e444c5du, 12772}, {"ESOUND.KN", 0x10e52985u, 15805},
    {"FLIGHT.EXE", 0x36a21a72u, 69950}, {"GAME.CAT", 0xba0c5422u, 294753}, {"GAME.EXE", 0x149acae5u, 78252},
    {"ID.EXE", 0xc26dfd1cu, 16236}, {"MIS1.DAT", 0x401b5f42u, 8234}, {"MIS2.DAT", 0x80c20a51u, 8234},
    {"MIS3.DAT", 0xb593fda7u, 8234}, {"NHANGAR.PAL", 0xced40fd2u, 768}, {"NHANGAR.PIC", 0x167cac93u, 16171},
    {"READ.ME", 0x6c2d39d0u, 2093}, {"RSOUND.KN", 0x50ea1168u, 15589}, {"SPLANES.CAT", 0x5ed09cc4u, 19270},
    {"SU.EXE", 0x1db76eb1u, 5241},
};
#define NFILES ((int)(sizeof files / sizeof files[0]))

static uint32_t crc32_of(const uint8_t *p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1))); }
    return ~c;
}

static uint8_t *load(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); long l = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *p = l > 0 && l < 64000000 ? malloc((size_t)l) : NULL;
    if (p && fread(p, 1, (size_t)l, f) != (size_t)l) { free(p); p = NULL; }
    fclose(f);
    *n = p ? (size_t)l : 0;
    return p;
}

/* ------------------------------------------------------------- inflate (RFC 1951) */
typedef struct { const uint8_t *in; size_t n, i; uint32_t bits; int nb, bad; uint8_t *out; size_t cap, o; } Inf;
typedef struct { uint16_t cnt[16], sym[288]; } Huff;

static int bits(Inf *s, int n) {
    while (s->nb < n) {
        if (s->i >= s->n) { s->bad = 1; return 0; }
        s->bits |= (uint32_t)s->in[s->i++] << s->nb; s->nb += 8;
    }
    int v = (int)(s->bits & ((1u << n) - 1));
    s->bits >>= n; s->nb -= n;
    return v;
}
static void huff(Huff *h, const uint8_t *len, int n) {
    uint16_t of[16]; memset(h->cnt, 0, sizeof h->cnt);
    for (int i = 0; i < n; i++) h->cnt[len[i]]++;
    h->cnt[0] = 0; of[1] = 0;
    for (int i = 1; i < 15; i++) of[i + 1] = (uint16_t)(of[i] + h->cnt[i]);
    for (int i = 0; i < n; i++) if (len[i]) h->sym[of[len[i]]++] = (uint16_t)i;
}
static int sym(Inf *s, const Huff *h) {
    int code = 0, first = 0, idx = 0;
    for (int l = 1; l <= 15 && !s->bad; l++) {
        code |= bits(s, 1);
        int c = h->cnt[l];
        if (code - c < first) return h->sym[idx + code - first];
        idx += c; first = (first + c) << 1; code <<= 1;
    }
    s->bad = 1;
    return 256;
}
static void codes(Inf *s, const Huff *hl, const Huff *hd) {
    static const uint16_t lb[] = {3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258};
    static const uint8_t le[] = {0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0};
    static const uint16_t db[] = {1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577};
    static const uint8_t de[] = {0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13};
    while (!s->bad) {
        int c = sym(s, hl);
        if (c == 256) return;
        if (c < 256) { if (s->o >= s->cap) { s->bad = 1; return; } s->out[s->o++] = (uint8_t)c; continue; }
        c -= 257; if (c >= 29) { s->bad = 1; return; }
        size_t len = (size_t)(lb[c] + bits(s, le[c]));
        int d = sym(s, hd); if (d >= 30) { s->bad = 1; return; }
        size_t dist = (size_t)(db[d] + bits(s, de[d]));
        if (s->bad || dist > s->o || s->o + len > s->cap) { s->bad = 1; return; }
        while (len--) { s->out[s->o] = s->out[s->o - dist]; s->o++; }
    }
}
/* 1 = out holds exactly cap bytes */
static int inflate(const uint8_t *in, size_t n, uint8_t *out, size_t cap) {
    Inf s = {in, n, 0, 0, 0, 0, out, cap, 0};
    int last = 0;
    while (!last && !s.bad) {
        last = bits(&s, 1);
        int type = bits(&s, 2);
        uint8_t len[320]; Huff hl, hd;
        if (type == 0) {
            s.bits = 0; s.nb = 0;
            if (s.i + 4 > n) return 0;
            size_t l = (size_t)(in[s.i] | in[s.i + 1] << 8); s.i += 4;
            if (s.i + l > n || s.o + l > cap) return 0;
            memcpy(out + s.o, in + s.i, l); s.o += l; s.i += l;
        } else if (type == 1) {
            for (int i = 0; i < 288; i++) len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            huff(&hl, len, 288); memset(len, 5, 30); huff(&hd, len, 30);
            codes(&s, &hl, &hd);
        } else if (type == 2) {
            static const uint8_t ord[19] = {16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15};
            int nl = bits(&s, 5) + 257, nd = bits(&s, 5) + 1, nc = bits(&s, 4) + 4;
            if (nl > 286 || nd > 30) return 0;
            memset(len, 0, sizeof len);
            for (int i = 0; i < nc; i++) len[ord[i]] = (uint8_t)bits(&s, 3);
            huff(&hl, len, 19);
            memset(len, 0, sizeof len);
            for (int i = 0; i < nl + nd && !s.bad;) {
                int c = sym(&s, &hl), rep, v = 0;
                if (c < 16) { len[i++] = (uint8_t)c; continue; }
                if (c == 16) { if (!i) return 0; v = len[i - 1]; rep = 3 + bits(&s, 2); }
                else if (c == 17) rep = 3 + bits(&s, 3);
                else rep = 11 + bits(&s, 7);
                if (i + rep > nl + nd) return 0;
                while (rep--) len[i++] = (uint8_t)v;
            }
            huff(&hl, len, nl); huff(&hd, len + nl, nd);
            codes(&s, &hl, &hd);
        } else return 0;
    }
    return !s.bad && s.o == cap;
}

/* ------------------------------------------------------------- zip */
static unsigned r16(const uint8_t *p) { return (unsigned)(p[0] | p[1] << 8); }
static uint32_t r32(const uint8_t *p) { return r16(p) | (uint32_t)r16(p + 2) << 16; }

/* the file called name in the zip, checked against its size and checksum */
static uint8_t *zip_get(const uint8_t *z, size_t zn, const char *name, uint32_t size, uint32_t crc) {
    if (zn < 22) return NULL;
    size_t e = zn - 22;
    while (r32(z + e) != 0x06054b50u) { if (!e || zn - e > 66000) return NULL; e--; }
    size_t p = r32(z + e + 16); int cnt = (int)r16(z + e + 10);
    for (; cnt-- > 0 && p + 46 <= zn && r32(z + p) == 0x02014b50u; p += 46 + r16(z + p + 28) + r16(z + p + 30) + r16(z + p + 32)) {
        size_t nl = r16(z + p + 28);
        if (nl != strlen(name) || p + 46 + nl > zn) continue;
        size_t i = 0; while (i < nl && toupper(z[p + 46 + i]) == name[i]) i++;
        if (i < nl) continue;
        size_t cs = r32(z + p + 20), lh = r32(z + p + 42);
        if (r32(z + p + 24) != size || lh + 30 > zn) return NULL;
        size_t d = lh + 30 + r16(z + lh + 26) + r16(z + lh + 28);
        if (d > zn || cs > zn - d) return NULL;
        uint8_t *out = malloc(size);
        int ok = out && (r16(z + p + 10) == 8 ? inflate(z + d, cs, out, size) : r16(z + p + 10) == 0 && cs == size && memcpy(out, z + d, size) != NULL);
        if (ok && crc32_of(out, size) == crc) return out;
        free(out);
        return NULL;
    }
    return NULL;
}

/* ------------------------------------------------------------- the update */
uint32_t crc_dos(Machine *m, const char *name) {   /* as the game sees the file: the overlay first */
    char host[1400]; int ex = 0; size_t n; uint32_t c = 0;
    if (host_resolve(m, name, host, sizeof host, &ex) || !ex) return 0;
    uint8_t *p = load(host, &n);
    if (p) { c = crc32_of(p, n); free(p); }
    return c;
}

int kots_patch(Machine *m, char *note, size_t nn) {
    char dir[1100], path[1400];
    note[0] = 0;
    snprintf(dir, sizeof dir, "%s/" DIR_REV2, m->gamedir);
    /* unpacked on an earlier start: the marker is written last */
    snprintf(path, sizeof path, "%s/REV2.OK", dir);
    FILE *f = fopen(path, "rb");
    if (f) { fclose(f); machine_set_overlay(m, dir); return KOTS_REV2_PATCHED; }
    uint32_t su = crc_dos(m, "SU.EXE");
    int only = -1, kind;
    if (su == CRC_SU_REV1) kind = KOTS_REV1;
    else if (su == CRC_SU_REV2) {
        if (crc_dos(m, "FLIGHT.EXE") != CRC_FLIGHT_GOG) return KOTS_REV2;
        kind = KOTS_REV2; only = 3;
    } else return KOTS_UNKNOWN;
    static const char *const where[] = {"kots.zip", "KOTS.ZIP", "_patch/kots.zip", "../_patch/kots.zip", "../kots.zip"};
    uint8_t *z = NULL; size_t zn = 0;
    for (int i = 0; i < 5 && !z; i++) { snprintf(path, sizeof path, "%s/%s", m->gamedir, where[i]); z = load(path, &zn); }
    int fetched = 0;
    if (!z && kind == KOTS_REV1) { z = kots_offer(&zn); fetched = z != NULL; if (!z && zn == (size_t)-1) kots_offer_failed(m->gamedir); }
    if (!z) {
        if (kind == KOTS_REV1) snprintf(note, nn, "Version 1 of the game: put the update kots.zip in the game folder for Rev. 2");
        return kind;
    }
    uint8_t *data[NFILES] = {0}; int ok = 1;   /* all of them checked before the first is written */
    for (int i = 0; i < NFILES && ok; i++)
        if (only < 0 || i == only) ok = (data[i] = zip_get(z, zn, files[i].name, files[i].size, files[i].crc)) != NULL;
    free(z);
    if (ok) machine_set_overlay(m, dir);
    for (int i = 0; i < NFILES; i++) {
        if (ok && data[i]) {
            snprintf(path, sizeof path, "%s/%s", dir, files[i].name);
            ok = (f = fopen(path, "wb")) != NULL;
            if (f) { ok = fwrite(data[i], 1, files[i].size, f) == files[i].size; if (fclose(f)) ok = 0; }
        }
        free(data[i]);
    }
    if (ok) {
        snprintf(path, sizeof path, "%s/REV2.OK", dir);
        ok = (f = fopen(path, "wb")) != NULL;
        if (f) { fputs("Knights of the Sky Enhanced: update Rev. 2 unpacked from kots.zip.\r\nDelete this folder to go back to the original files.\r\n", f); fclose(f); }
    }
    if (!ok) {
        machine_set_overlay(m, NULL);
        if (fetched) kots_offer_failed(m->gamedir);
        snprintf(note, nn, "kots.zip could not be used (not the Rev. 2 update, or the folder is read-only)");
        return kind;
    }
    snprintf(note, nn, only < 0 ? "Updated to Rev. 2 (the original files are unchanged)" : "FLIGHT.EXE updated to the last Rev. 2 build (the original is unchanged)");
    return only < 0 ? KOTS_REV2_PATCHED : KOTS_REV2_FLIGHT;
}
