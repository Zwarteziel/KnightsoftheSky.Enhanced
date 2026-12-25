/* Knights of the Sky Enhanced - offers to fetch MicroProse's Rev. 2 update.
 * GPL-3.0-or-later.
 *
 * Only for version 1 of the game without KOTS.ZIP (patch.c), and only when
 * the player says yes: nothing is fetched and no site is contacted before
 * that. What comes in is checked file by file in patch.c before anything is
 * written. If it does not work the player can open the page of a second site
 * and get the file by hand. "Don't ask again" is kept in the ini file
 * (offer_update=0). KOTS_WINDOW: the program with a window; the test runner
 * never asks. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host.h"
#include "kots.h"

int offer_update = 1;

#ifndef KOTS_WINDOW
uint8_t *kots_offer(size_t *n) { *n = 0; return NULL; }
void kots_offer_failed(const char *gamedir) { (void)gamedir; }
#else
#include <SDL3/SDL.h>

#define TITLE "Knights of the Sky Enhanced"
#define SITE L"archive.org"
#define SITE_PATH L"/download/KOTS_ZIP/KOTS.ZIP"
#define OTHER_PAGE "https://www.patches-scrolls.de/patch/2368/7/26927"
#define MAX_SIZE (4u << 20)

static char why[200];

static int ask(Uint32 kind, const char *text, const char *const *label, int n, int cancel) {
    SDL_MessageBoxButtonData b[4];
    int hit = cancel, count = 0;
    SDL_Window **w = SDL_GetWindows(&count);
    for (int i = 0; i < n; i++) {
        b[i].flags = (i == 0 ? SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT : 0) | (i == cancel ? SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT : 0);
        b[i].buttonID = i; b[i].text = label[i];
    }
    SDL_MessageBoxData d = {kind | SDL_MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT, count ? w[0] : NULL, TITLE, text, n, b, NULL};
    if (!SDL_ShowMessageBox(&d, &hit) || hit < 0) hit = cancel;
    SDL_free(w);
    return hit;
}

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
static uint8_t *fetch(size_t *n) {
    uint8_t *p = NULL; size_t got = 0; DWORD code = 0, len = sizeof code, k = 0;
    HINTERNET s = NULL, c = NULL, r = NULL; int ok = 0;
    snprintf(why, sizeof why, "no connection");
    s = WinHttpOpen(L"KOTS-Enhanced", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (s) WinHttpSetTimeouts(s, 10000, 10000, 15000, 15000);
    if (s) c = WinHttpConnect(s, SITE, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (c) r = WinHttpOpenRequest(c, L"GET", SITE_PATH, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);   /* follows redirects, but not to http */
    if (r && WinHttpSendRequest(r, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(r, NULL)
        && WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &len, WINHTTP_NO_HEADER_INDEX)) {
        if (code != 200) snprintf(why, sizeof why, "the site answered with error %lu", (unsigned long)code);
        else if ((p = malloc(MAX_SIZE)) != NULL) {
            for (;;) {
                if (!WinHttpReadData(r, p + got, (DWORD)(MAX_SIZE - got), &k)) { snprintf(why, sizeof why, "the download was cut off"); break; }
                if (!k) { ok = got > 0; break; }
                got += k;
                if (got >= MAX_SIZE) { snprintf(why, sizeof why, "the file is not the update"); break; }
            }
        }
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    if (!ok) { free(p); return NULL; }
    *n = got; why[0] = 0;
    return p;
}
#elif defined(KOTS_TEST_FETCH)
uint8_t *fetch(size_t *n);
#else
static uint8_t *fetch(size_t *n) { *n = 0; snprintf(why, sizeof why, "only built in on Windows"); return NULL; }
#endif

uint8_t *kots_offer(size_t *n) {
    static const char *const label[] = {"Download", "Not now", "Don't ask again"};   /* short: SDL's buttons on Windows have a fixed width */
    *n = 0; why[0] = 0;
    if (!offer_update) return NULL;
    int a = ask(SDL_MESSAGEBOX_INFORMATION,
        "This is version 1 of Knights of the Sky.\n\n"
        "Smooth motion and high resolution need MicroProse's own update to Rev. 2 (1991).\n"
        "It is not in the game folder. Download it now from the Internet Archive\n"
        "(archive.org, about 480 KB)?\n\n"
        "Your original game files are not changed: the update goes into the folder kots-rev2.",
        label, 3, 1);
    if (a == 2) { offer_update = 0; host_ini_set("game", "offer_update", "0"); }
    if (a != 0) return NULL;
    uint8_t *p = fetch(n);
    if (!p) *n = (size_t)-1;                 /* a yes, but it did not come in */
    return p;
}

/* after a yes that did not lead to the update */
void kots_offer_failed(const char *gamedir) {
    static const char *const label[] = {"Web page", "Play anyway"};
    char t[1800];
    if (!why[0]) snprintf(why, sizeof why, "the file is not the update, or the game folder is read-only");
    snprintf(t, sizeof t,
        "The update could not be installed: %s.\n\n"
        "You can also get it by hand from Patches-Scrolls. Save it as kots.zip in\n%s\n"
        "and start this program again.", why, gamedir);
    if (ask(SDL_MESSAGEBOX_WARNING, t, label, 2, 1) == 0) SDL_OpenURL(OTHER_PAGE);
}
#endif
