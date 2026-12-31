/* The emulator's stand-in for dji_glasses, DJI's menu program. Not DJI's code or pictures: drawn here, with the same five menu buttons
 * and the same button behaviour as on real goggles. It is started, stopped, preloaded and killed exactly as the real one: tgd runs it
 * with LD_PRELOAD, so Tinkerglass's own loader, core.display, core.menu and the mods' libraries run inside it. */
#define _GNU_SOURCE
#include "gfx.h"
#include "planes.h"
#include "buttons.h"
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
int EwProcessSignals(void); int CoreRoot__DoesNeedUpdate(void *); uint32_t EwPackColor(int, int, int, int);
int duss_hal_initialize(void *); int duss_hal_device_open(const char *, void *, void **); int duss_hal_device_start(void *, void *);
int duss_hal_mem_alloc(void *, void **, uint32_t, uint32_t, uint32_t, uint32_t); int duss_hal_mem_map(void *, void **);
int duss_hal_display_open(void *, void **, uint8_t); int duss_hal_display_aquire_plane(void *, uint8_t, int8_t *);
int duss_hal_display_push_frame(void *, int8_t, void *); int duss_hal_display_plane_blending_set(void *, int8_t, void *);
#define W 1920
#define H 1080
#define U32(p, o) (*(uint32_t *)((uint8_t *)(p) + (o)))
#define PTR(p, o) (*(void **)((uint8_t *)(p) + (o)))
/* one of our colours; the colour DJI's menu has in its place goes through the engine first, where a theme may change it */
static uint32_t tint(uint32_t ours, uint32_t stock) {
    uint32_t p = EwPackColor(stock >> 16 & 255, stock >> 8 & 255, stock & 255, 255), rgb = (p & 255) << 16 | (p & 0xff00) | (p >> 16 & 255);
    return rgb == stock ? ours : (ours & 0xff000000u) | rgb;
}
#define WHITE 0xffffffffu
#define GREY tint(0xff9aa4abu, 0x737373)
#define YELLOW tint(0xffffcc00u, 0xffcc00)
#define ORANGE 0xffff8a1fu
#define PANEL tint(0xf21b1d20u, 0x171717)
#define DARK tint(0xff0c0d0fu, 0x0d0d0d)
#define SEL tint(0xff34383du, 0x323232)
#define GREEN 0xff7fd6a0u
static int8_t gui = 2;                                  /* the menu's layer: 2 on Goggles 3, 5 on Goggles 2 */
static cv_t C[2], *c = C; static uint8_t desc[2][0x330]; static void *disp; static int cur;

/* ---- the entries of the mods ---- */
static struct { char id[96], label[96], sub[160]; } E[32]; static int ne, mods;
static int g2, pd;                                      /* Goggles 2: a touchpad and one button, another list of settings */
static void menu_load(void) {
    FILE *f = mods ? fopen(g2 ? "/data/tinkerglass/current/menu" : "/vendor/tinkerglass/current/menu", "r") : NULL; char l[1024]; ne = 0;
    while (f && fgets(l, sizeof l, f) && ne < 32) {
        char *p = l, *v[9] = { 0 }; int n = 0; l[strcspn(l, "\n")] = 0; while (p && n < 9) v[n++] = strsep(&p, "\t");
        if (n < 6 || (n > 7 && !strcmp(v[7], "hidden"))) continue;
        snprintf(E[ne].id, 96, "%s", v[0]); snprintf(E[ne].label, 96, "%s", v[2]); snprintf(E[ne].sub, 160, "%s", v[3]); ne++;
    }
    if (f) fclose(f);
}
static int launched;
static void launch(const char *id) {
    char a[256], b[256]; static int n; const char *d = "/data/tinkerglass/run/menu";
    snprintf(a, sizeof a, "%s/.launch-settings-%d-%d", d, getpid(), ++n); snprintf(b, sizeof b, "%s/launch-settings-%d-%d", d, getpid(), n);
    FILE *f = fopen(a, "w"); if (!f) return; fprintf(f, "%s\n", id); fclose(f); rename(a, b);
}
static const char *find(const char *start) { for (int i = 0; i < ne; i++) if (!strncmp(E[i].id, start, strlen(start))) return E[i].id; return NULL; }

/* ---- the pages. SW on/off, CH a choice, SL a slider, SUB another page, INFO text, ASK asks first, RUN starts a mod's program, RADIO one choice of a CH ---- */
enum { SW, CH, SL, SUB, INFO, ASK, RUN, RADIO, NOTE };
typedef struct { const char *page, *label; int type; const char *opt; int val; } item_t;
static item_t T3[] = {
    { "Status", "Aircraft", CH, "O4 Air Unit Pro|O4 Air Unit|O3 Air Unit|DJI Avata 2|DJI Neo|DJI Air 3S|DJI Mini 4 Pro", 0 },
    { "Status", "Connection", INFO, "not connected" }, { "Status", "Goggles battery", INFO, "@battery_charge" }, { "Status", "Fan", INFO, "@fan_speed" }, { "Status", "microSD card", INFO, "none" },
    { "Status", "Tinkerglass", INFO, "@mods" },
    { "Album", "No microSD card, so there is nothing to play.", NOTE, "" },
    { "Transmission", "Pilot", SUB, "Pilot" }, { "Transmission", "Audience", SUB, "Audience" },
    { "Pilot", "Broadcasting Mode", SW, "", 0 }, { "Pilot", "Focus Mode", CH, "Off|Auto", 1 }, { "Pilot", "Channel Mode", CH, "Auto|Manual", 0 }, { "Pilot", "Frequency Band", CH, "Dual-Band|2.4 GHz|5.8 GHz", 0 },
    { "Pilot", "Bandwidth", CH, "Auto|10 MHz|20 MHz|40 MHz|60 MHz", 0 }, { "Pilot", "There is no radio in the emulator.", NOTE, "" },
    { "Audience", "No goggles are broadcasting nearby (there is no radio here).", NOTE, "" },
    { "Settings", "Safety", SUB, "Safety" }, { "Settings", "Control", SUB, "Control" }, { "Settings", "Camera", SUB, "Camera" }, { "Settings", "Display", SUB, "Display" }, { "Settings", "About", SUB, "About" },
    { "Safety", "Max Flight Altitude", CH, "30 m|60 m|120 m|500 m", 2 }, { "Safety", "Max Flight Distance", CH, "No Limit|100 m|500 m|1000 m", 0 }, { "Safety", "RTH Altitude", CH, "30 m|60 m|100 m|120 m", 2 },
    { "Safety", "Camera View Before Loss", SW, "", 1 }, { "Safety", "ESC Beeping", SW, "", 0 }, { "Safety", "Aircraft Signal Lost Action", CH, "RTH|Hover|Land", 0 }, { "Safety", "Emergency Propeller Stop", SW, "", 0 },
    { "Control", "Stick Mode", CH, "Mode 1|Mode 2|Mode 3", 1 }, { "Control", "Gimbal Tilt Speed", CH, "Slow|Normal|Fast", 1 }, { "Control", "Handedness", CH, "Right|Left", 0 }, { "Control", "Unit", CH, "Metric (m/s)|Metric (km/h)|Imperial", 0 },
    { "Camera", "Aspect Ratio", CH, "16:9|4:3", 0 }, { "Camera", "Video Quality", CH, "4K 60fps|2.7K 60fps|1080p 100fps|1080p 60fps", 3 }, { "Camera", "Video Format", CH, "MP4|MOV", 0 }, { "Camera", "Gridlines", CH, "Off|Grid|Diagonals|Center", 0 },
    { "Camera", "Storage", CH, "Aircraft|Goggles microSD", 0 }, { "Camera", "Auto Record When Taking Off", SW, "", 0 }, { "Camera", "Camera View Recording", SW, "", 1 }, { "Camera", "Format", ASK, "There is no microSD card to format here." },
    { "Display", "Brightness", SL, "", 100 }, { "Display", "Display Scaling", CH, "100%|90%|80%|70%", 0 }, { "Display", "Show Home Point", SW, "", 1 }, { "Display", "Goggles Defog", SW, "", 0 }, { "Display", "Real View", CH, "2D|3D", 1 }, { "Display", "Real View PiP", SW, "", 0 },
    { "About", "Device", INFO, "Goggles 3 emulator" }, { "About", "Firmware", INFO, "@fw" }, { "About", "Serial Number", INFO, "none (pretend goggles)" }, { "About", "OTG Wired Connection", SW, "", 0 }, { "About", "Language", CH, "English", 0 },
    { "About", "Reset to Factory Default", ASK, "Put all settings of this menu back?" },
    { "Camera Settings", "Mode", CH, "Auto|Manual", 0 }, { "Camera Settings", "EV", CH, "-2.0|-1.0|0|+1.0|+2.0", 2 }, { "Camera Settings", "ISO", CH, "Auto|100|200|400|800|1600", 0 }, { "Camera Settings", "Shutter", CH, "Auto|1/60|1/120|1/240|1/480", 0 },
    { "Camera Settings", "White Balance", CH, "Auto|Manual", 0 }, { "Camera Settings", "Color", CH, "Normal|D-Log M", 0 }, { "Camera Settings", "Only remembered: there is no drone here.", NOTE, "" },
    { "Shortcuts", "Record", SW, "", 0 }, { "Shortcuts", "Enhanced", SW, "", 0 }, { "Shortcuts", "Head Track", SW, "", 0 }, { "Shortcuts", "Wi-Fi Share", SW, "", 0 }, { "Shortcuts", "Defog", SW, "", 0 }, { "Shortcuts", "Brightness", CH, "100%|75%|50%|25%", 0 },
};
static item_t T2[] = {
    { "Status", "Aircraft", CH, "O3 Air Unit|O4 Air Unit|O4 Air Unit Pro|DJI Avata|DJI Avata 2|DJI Mini 3 Pro|DJI Mavic 3", 0 },
    { "Status", "Connection", INFO, "not connected" }, { "Status", "Goggles battery", INFO, "@battery_charge" }, { "Status", "microSD card", INFO, "none" }, { "Status", "Tinkerglass", INFO, "@mods" },
    { "Album", "No microSD card, so there is nothing to play.", NOTE, "" },
    { "Transmission", "Pilot", SUB, "Pilot" }, { "Transmission", "Audience", SUB, "Audience" },
    { "Pilot", "Broadcast Mode", SW, "", 0 }, { "Pilot", "Focus Mode", CH, "Off|On|Auto", 2 }, { "Pilot", "Channel Mode", CH, "Auto|Manual", 0 }, { "Pilot", "Frequency Band", CH, "Dual-Band|2.4 GHz|5.8 GHz", 0 },
    { "Pilot", "Bandwidth", CH, "Auto|10 MHz|20 MHz|40 MHz", 0 }, { "Pilot", "There is no radio in the emulator.", NOTE, "" },
    { "Audience", "No goggles are broadcasting nearby (there is no radio here).", NOTE, "" },
    { "Settings", "Safety", SUB, "Safety" }, { "Settings", "Control", SUB, "Control" }, { "Settings", "Camera", SUB, "Camera" }, { "Settings", "Display", SUB, "Display" }, { "Settings", "About", SUB, "About" },
    { "Safety", "Max Flight Altitude", CH, "30 m|60 m|120 m|500 m", 2 }, { "Safety", "Max Flight Distance", CH, "No Limit|100 m|500 m|1000 m", 0 }, { "Safety", "RTH Altitude", CH, "30 m|60 m|100 m|120 m", 2 },
    { "Safety", "Obstacle Avoidance", CH, "Brake|Off", 0 }, { "Safety", "Aircraft Signal Lost Action", CH, "RTH|Hover|Land", 0 }, { "Safety", "AirSense", SW, "", 1 }, { "Safety", "Emergency Propeller Stop", SW, "", 0 },
    { "Control", "Stick Mode", CH, "Mode 1|Mode 2|Mode 3", 1 }, { "Control", "Gimbal Tilt Speed", CH, "Slow|Normal|Fast", 1 }, { "Control", "Invert Horizontal Swipe", SW, "", 0 },
    { "Camera", "Video Quality", CH, "4K 60fps|2.7K 60fps|1080p 100fps|1080p 60fps", 3 }, { "Camera", "Video Format", CH, "MP4|MOV", 0 }, { "Camera", "Gridlines", CH, "Off|Grid|Diagonals", 0 }, { "Camera", "Screen Center Point", CH, "Off|Cross|Dot", 0 },
    { "Camera", "Format", ASK, "There is no microSD card to format here." }, { "Camera", "Recording Device", CH, "Aircraft|Goggles|Both", 0 }, { "Camera", "Color", CH, "Normal|D-Cinelike", 0 }, { "Camera", "Anti-Flicker", CH, "Auto|50 Hz|60 Hz", 0 }, { "Camera", "Distortion Correction", SW, "", 0 },
    { "Display", "Brightness", SL, "", 100 }, { "Display", "Zoom", CH, "100%|90%|80%|70%", 0 }, { "Display", "Show Home Point", SW, "", 1 },
    { "About", "Device", INFO, "Goggles 2 emulator" }, { "About", "Firmware", INFO, "@fw" }, { "About", "Serial Number", INFO, "none (pretend goggles)" }, { "About", "Language", CH, "English", 0 },
    { "About", "Reset All", ASK, "Put all settings of this menu back?" },
    { "Camera Settings", "Mode", CH, "Auto|Manual", 0 }, { "Camera Settings", "ISO", CH, "Auto|100|200|400|800|1600", 0 }, { "Camera Settings", "Shutter", CH, "Auto|1/60|1/120|1/200|1/480", 0 }, { "Camera Settings", "EV", CH, "-2.0|-1.0|0|+1.0|+2.0", 2 },
    { "Camera Settings", "White Balance", CH, "Auto|Manual", 0 }, { "Camera Settings", "Only remembered: there is no drone here.", NOTE, "" },
    { "Shortcuts", "Record", SW, "", 0 }, { "Shortcuts", "Screen Lock", SW, "", 0 }, { "Shortcuts", "Enhanced", SW, "", 0 }, { "Shortcuts", "Head Track", SW, "", 0 }, { "Shortcuts", "Sound", SW, "", 1 }, { "Shortcuts", "Brightness", CH, "100%|75%|50%|25%", 0 },
};
static item_t TN[] = {
    { "Status", "Aircraft", CH, "O4 Air Unit Pro|O4 Air Unit|O3 Air Unit|DJI Avata 2|DJI Neo", 0 },
    { "Status", "Connection", INFO, "not connected" }, { "Status", "Goggles battery", INFO, "@battery_charge" }, { "Status", "microSD card", INFO, "none" }, { "Status", "Tinkerglass", INFO, "@mods" },
    { "Album", "No microSD card, so there is nothing to play.", NOTE, "" },
    { "Transmission", "Pilot", SUB, "Pilot" }, { "Transmission", "Audience", SUB, "Audience" },
    { "Pilot", "Broadcasting Mode", SW, "", 0 }, { "Pilot", "Focus Mode", CH, "Off|Auto", 1 }, { "Pilot", "Channel Mode", CH, "Auto|Manual", 0 }, { "Pilot", "Frequency Band", CH, "Dual-Band|2.4 GHz|5.8 GHz", 0 },
    { "Pilot", "Bandwidth", CH, "Auto|10 MHz|20 MHz|40 MHz", 0 }, { "Pilot", "There is no radio in the emulator.", NOTE, "" },
    { "Audience", "No goggles are broadcasting nearby (there is no radio here).", NOTE, "" },
    { "Settings", "Safety", SUB, "Safety" }, { "Settings", "Control", SUB, "Control" }, { "Settings", "Camera", SUB, "Camera" }, { "Settings", "Display", SUB, "Display" }, { "Settings", "About", SUB, "About" },
    { "Safety", "Max Flight Altitude", CH, "30 m|60 m|120 m|500 m", 2 }, { "Safety", "Max Flight Distance", CH, "No Limit|100 m|500 m|1000 m", 0 }, { "Safety", "RTH Altitude", CH, "30 m|60 m|100 m|120 m", 2 },
    { "Safety", "Camera View Before Loss", SW, "", 1 }, { "Safety", "Aircraft Signal Lost Action", CH, "RTH|Hover|Land", 0 }, { "Safety", "Emergency Propeller Stop", SW, "", 0 },
    { "Control", "Stick Mode", CH, "Mode 1|Mode 2|Mode 3", 1 }, { "Control", "Gimbal Tilt Speed", CH, "Slow|Normal|Fast", 1 }, { "Control", "Unit", CH, "Metric (m/s)|Metric (km/h)|Imperial", 0 },
    { "Camera", "Aspect Ratio", CH, "16:9|4:3", 0 }, { "Camera", "Video Quality", CH, "4K 60fps|2.7K 60fps|1080p 100fps|1080p 60fps", 3 }, { "Camera", "Video Format", CH, "MP4|MOV", 0 }, { "Camera", "Gridlines", CH, "Off|Grid|Diagonals|Center", 0 },
    { "Camera", "Storage", CH, "Aircraft|Goggles microSD", 0 }, { "Camera", "Camera View Recording", SW, "", 1 }, { "Camera", "Format", ASK, "There is no microSD card to format here." },
    { "Display", "Brightness", SL, "", 100 }, { "Display", "Display Scaling", CH, "100%|90%|80%|70%", 0 }, { "Display", "Show Home Point", SW, "", 1 },
    { "About", "Device", INFO, "Goggles N3 emulator" }, { "About", "Firmware", INFO, "@fw" }, { "About", "Serial Number", INFO, "none (pretend goggles)" }, { "About", "Language", CH, "English", 0 }, { "About", "Reset All", ASK, "Put all settings of this menu back?" },
    { "Camera Settings", "Mode", CH, "Auto|Manual", 0 }, { "Camera Settings", "EV", CH, "-2.0|-1.0|0|+1.0|+2.0", 2 }, { "Camera Settings", "ISO", CH, "Auto|100|200|400|800|1600", 0 }, { "Camera Settings", "Shutter", CH, "Auto|1/60|1/120|1/240|1/480", 0 },
    { "Camera Settings", "White Balance", CH, "Auto|Manual", 0 }, { "Camera Settings", "Color", CH, "Normal|D-Log M", 0 }, { "Camera Settings", "Only remembered: there is no drone here.", NOTE, "" },
    { "Shortcuts", "Record", SW, "", 0 }, { "Shortcuts", "Enhanced", SW, "", 0 }, { "Shortcuts", "Head Track", SW, "", 0 }, { "Shortcuts", "Screen Lock", SW, "", 0 }, { "Shortcuts", "Sound", SW, "", 1 }, { "Shortcuts", "Brightness", CH, "100%|75%|50%|25%", 0 },
    { "tinkerglass", "Press OK to open tinkerglass. The mods are in it.", NOTE, "" },
};
static item_t *T = T3; static int NT = sizeof T3 / sizeof T3[0];
#define NTMAX 96
_Static_assert(sizeof T3 / sizeof T3[0] <= NTMAX && sizeof T2 / sizeof T2[0] <= NTMAX && sizeof TN / sizeof TN[0] <= NTMAX, "too many settings");
static int def[NTMAX]; static plane_t *G;
#define SAVE "/data/g3menu/settings"
static int item(const char *p, const char *l) { for (int i = 0; i < NT; i++) if (!strcmp(T[i].page, p) && !strcmp(T[i].label, l)) return i; return -1; }
static void load(void) {
    char l[256]; FILE *f = fopen(SAVE, "r");
    while (f && fgets(l, sizeof l, f)) { char *e = strrchr(l, '='), *s = strchr(l, '/'); if (!e || !s) continue; *e = *s = 0; int i = item(l, s + 1); if (i >= 0) T[i].val = atoi(e + 1); }
    if (f) fclose(f);
}
static void save(void) {
    int br = item("Display", "Brightness"); if (G) G[7].pad[0] = (uint8_t)T[br].val;
    mkdir("/data/g3menu", 0755); FILE *f = fopen(SAVE ".new", "w"); if (!f) return;
    for (int i = 0; i < NT; i++) if (T[i].type <= SL && T[i].val != def[i]) fprintf(f, "%s/%s=%d\n", T[i].page, T[i].label, T[i].val);
    fclose(f); rename(SAVE ".new", SAVE);
}
static void opt(const char *o, int n, char *out, size_t z) { while (n-- > 0 && (o = strchr(o, '|'))) o++; snprintf(out, z, "%.*s", o ? (int)strcspn(o, "|") : 1, o ? o : "-"); }
static int opts(const char *o) { int n = 1; while ((o = strchr(o, '|'))) { n++; o++; } return n; }
static void telemetry(const char *k, char *out, size_t z) {
    char l[256]; FILE *f = fopen("/system/etc/g3/telemetry.csv", "r"); snprintf(out, z, "-");
    while (f && fgets(l, sizeof l, f)) { char *p = l, *q[5] = { 0 }; for (int i = 0; i < 5; i++) q[i] = strsep(&p, ",\n"); if (q[4] && !strcmp(q[2], k)) { snprintf(out, z, "%s %s", q[3], q[4]); break; } }
    if (f) fclose(f);
}

/* ---- where we are ---- */
enum { HOME, MENU, CAMERA, QUICK }; static int view, tab, inside, adjust, qsel;      /* inside: the buttons are in the page, not in the menu column */
static const char *const TABS[] = { "Status", "Album", "Transmission", "Settings", "More", "tinkerglass" };
static int n3, nt = 5, tabs[5] = { 0, 1, 2, 3, 4 };       /* the entries of the main menu. Goggles N3 has no More: Tinkerglass puts itself above DJI's entries there */
#define TAB(i) TABS[tabs[i]]
static struct { char page[48]; int it, sel, top; } S[8]; static int depth;               /* page "?": the choices of item it; "!": asks for item it */
static struct { char label[128], value[128]; int type, it, n; char id[96]; } R[48]; static int nr;
static void row(int type, int it, int n, const char *label, const char *value, const char *id) {
    if (nr >= 48) return; R[nr].type = type; R[nr].it = it; R[nr].n = n; snprintf(R[nr].label, 128, "%s", label); snprintf(R[nr].value, 128, "%s", value); snprintf(R[nr].id, 96, "%s", id); nr++;
}
static void build(void) {
    const char *p = S[depth].page; int it = S[depth].it; char v[128]; nr = 0;
    if (!strcmp(p, "?")) {
        for (int i = 0; i < opts(T[it].opt); i++) { opt(T[it].opt, i, v, sizeof v); row(RADIO, it, i, v, T[it].val == i ? "*" : "", ""); }
        if (it == 0 && find("analog.")) row(RUN, it, 0, "ANALOG", "mod", find("analog."));       /* as the Analog mod adds it to DJI's list */
    } else if (!strcmp(p, "!")) { row(NOTE, it, 0, T[it].opt, "", ""); row(ASK, it, 0, "Cancel", "", "no"); row(ASK, it, 0, "OK", "", "yes"); }
    else if (!strcmp(p, "More")) {
        for (int k = 0; k < 2; k++) {
            if (k) { row(SUB, -1, 0, "Wireless Streaming", "", "Wireless Streaming"); if (ne > nr - 1) row(NOTE, -1, 0, "Straight to a mod (on real goggles: open tinkerglass first)", "", ""); }
            for (int i = 0; i < ne; i++) if (!strncmp(E[i].id, "core.", 5) == !k) row(RUN, -1, 0, E[i].label, "", E[i].id);
        }
        if (!mods) row(NOTE, -1, 0, "No mods: put Tinkerglass's zip into the mods folder.", "", "");
    } else if (!strcmp(p, "Wireless Streaming")) row(NOTE, -1, 0, "Needs a phone or PC on the goggles' Wi-Fi. The emulator has none.", "", "");
    else for (int i = 0; i < NT; i++) if (!strcmp(T[i].page, p)) {
        const char *o = T[i].opt; v[0] = 0;
        if (T[i].type == CH) opt(o, T[i].val, v, sizeof v); else if (T[i].type == SL) snprintf(v, sizeof v, "%d%%", T[i].val);
        else if (T[i].type == INFO) { if (!strcmp(o, "@mods")) snprintf(v, sizeof v, "%s", mods ? "running" : "not running"); else if (!strcmp(o, "@fw")) { char id[92] = ""; __system_property_get("ro.build.display.id", id); snprintf(v, sizeof v, "%s (pretend)", strrchr(id, '-') ? strrchr(id, '-') + 1 : g2 ? "01.12.0000" : n3 ? "01.00.1500" : "01.00.1600"); } else if (*o == '@') telemetry(o + 1, v, sizeof v); else snprintf(v, sizeof v, "%s", o); }
        row(T[i].type, i, 0, T[i].label, v, T[i].type == SUB ? o : "");
    }
    if (S[depth].sel >= nr) S[depth].sel = nr ? nr - 1 : 0;
}
static int can(int i) { return i >= 0 && i < nr && R[i].type != INFO && R[i].type != NOTE; }
static void first(void) { build(); S[depth].sel = 0; S[depth].top = 0; while (S[depth].sel < nr - 1 && !can(S[depth].sel)) S[depth].sel++; }
static void open_page(const char *p, int it) { if (depth >= 7) return; depth++; snprintf(S[depth].page, 48, "%s", p); S[depth].it = it; first(); if (!strcmp(p, "?") && R[T[it].val].type == RADIO) S[depth].sel = T[it].val; }
static void show_tab(int t) { tab = t; depth = 0; snprintf(S[0].page, 48, "%s", TAB(t)); adjust = 0; first(); }
static void back(void) {
    if (adjust) { adjust = 0; return; }
    if (view == QUICK) view = HOME; else if (depth) { depth--; build(); } else if (view == MENU && inside) inside = 0; else view = HOME;
}
static void slide(int it, int v) { T[it].val = v < 10 ? 10 : v > 100 ? 100 : v; save(); }
static void press(int i) {
    if (!can(i)) return; S[depth].sel = i; int it = R[i].it;
    switch (R[i].type) {
        case SW: T[it].val = !T[it].val; save(); break;
        case CH: open_page("?", it); break;
        case SL: adjust = !adjust; break;
        case SUB: open_page(R[i].id, -1); break;
        case RADIO: T[it].val = R[i].n; save(); depth--; break;
        case RUN: launch(R[i].id); launched = 1; break;
        case ASK: if (strcmp(S[depth].page, "!")) { open_page("!", it); break; }
            if (!strcmp(R[i].id, "yes") && !strcmp(T[it].page, "About")) { for (int k = 0; k < NT; k++) T[k].val = def[k]; save(); }
            depth--; break;
    }
    build();
}
static int quick0(void) { return item("Shortcuts", "Record"); }
#define NQ 6
static void quick(int i) {
    int it = quick0() + i; qsel = i; if (i < NQ - 1) { T[it].val = !T[it].val; if (i == 4 && !g2 && !n3) T[item("Display", "Goggles Defog")].val = T[it].val; }
    else { T[it].val = (T[it].val + 1) % 4; T[item("Display", "Brightness")].val = 100 - 25 * T[it].val; }
    save();
}

/* ---- drawing ---- */
#define MX 128
#define MY 90
#define MW 212
#define MH 176
#define PX 344
#define PW 1236
#define RY 200
#define RH 84
#define NV 9
static void icon(int t, float x, float y, uint32_t k) {
    if (t == 0) { g_box(c, (int)x - 22, (int)y - 2, 11, 25, 0, k); g_box(c, (int)x - 5, (int)y - 21, 11, 44, 0, k); g_box(c, (int)x + 12, (int)y - 11, 11, 34, 0, k); }
    else if (t == 1) { g_box(c, (int)x - 25, (int)y - 19, 50, 38, 4, k); float a[] = { x - 9, y - 6, x + 8, y + 13, x - 20, y + 13 }, b[] = { x + 9, y - 1, x + 20, y + 13, x - 1, y + 13 }; g_poly(c, a, 3, DARK); g_poly(c, b, 3, DARK); g_disc(c, x + 13, y - 9, 4, DARK); }
    else if (t == 2) { g_box(c, (int)x - 25, (int)y - 10, 51, 7, 0, k); float a[] = { x - 9, y - 23, x - 9, y - 9, x - 25, y - 9 }; g_poly(c, a, 3, k); g_box(c, (int)x - 25, (int)y + 4, 51, 7, 0, k); float b[] = { x + 9, y + 9, x + 26, y + 9, x + 9, y + 24 }; g_poly(c, b, 3, k); }
    else if (t == 3) { float a[12]; for (int i = 0; i < 6; i++) { a[2 * i] = x + 26 * sinf((float)i * 1.0472f); a[2 * i + 1] = y - 26 * cosf((float)i * 1.0472f); } g_poly(c, a, 6, k); g_disc(c, x, y, 9, DARK); }
    else for (int i = -1; i < 2; i++) g_disc(c, x + 20 * i, y, 6.5f, k);
}
static char live[200]; static time_t live_at;          /* what the picture from outside is (g3live), empty: there is none */
static int live_look(void) { struct stat s; char b[200] = ""; time_t t = 0; if (!stat("/dev/g3/live", &s)) { t = s.st_mtime + 1; if (t == live_at) return 0; int f = open("/dev/g3/live", O_RDONLY | O_CLOEXEC); if (f >= 0) { ssize_t k = read(f, b, sizeof b - 1); b[k > 0 ? k : 0] = 0; close(f); } if (!*b) strcpy(b, "Live picture"); } int ch = strcmp(b, live); strcpy(live, b); live_at = t; return ch; }
static int chip;                                       /* a mod shows video from the video chip (vdec.c writes its number), or has the pretend radio */
static int chip_look(void) { int p = 0, was = chip; FILE *f = fopen("/dev/g3/chip", "r"); if (f) { if (fscanf(f, "%d", &p) != 1) p = 0; fclose(f); } chip = p > 0 && !kill(p, 0);
    if (!chip && (f = fopen("/dev/g3/radio/state", "r"))) { char b[24] = ""; if (!fgets(b, sizeof b, f)) b[0] = 0; chip = !strncmp(b, "a mod's receiver", 16); fclose(f); } return chip != was; }
static void home(void) {
    char b[64]; g_text(c, &F25, 40, 24, "EMULATOR", GREY); g_text(c, &F25, 200, 24, mods ? "Tinkerglass is running" : "stock, no mods", mods ? GREEN : 0xffe0b060u);
    telemetry("battery_charge", b, sizeof b); time_t t = time(NULL); struct tm m; gmtime_r(&t, &m); char s[128]; snprintf(s, sizeof s, "Goggles %s    %02d:%02d UTC", b, m.tm_hour, m.tm_min); g_text(c, &F25, W - 40 - g_width(&F25, s), 24, s, WHITE);
    if (view == HOME && *live) { int w = g_width(&F25, live); g_box(c, (W - w) / 2 - 24, 14, w + 48, 46, 8, 0xc0242629u); g_text(c, &F25, (W - w) / 2, 22, live, GREEN); }
    else if (view == HOME && !chip) {
        g_box(c, 1160, 712, 632, 130, 8, 0xe0242629u); g_text(c, &F25, 1190, 734, "No aircraft connected.", WHITE); g_text(c, &F25, 1190, 774, pd ? "Click here, or swipe right for the menu." : "Click here or press OK for the menu.", WHITE);
        g_box(c, 1160, 852, 632, 62, 8, 0xe02c3034u); opt(T[0].opt, T[0].val, b, sizeof b); g_text(c, &F25, 1190, 868, b, ORANGE);
    }
}
static void rows(int x, int w) {
    typeof(S[0]) *s = &S[depth]; int first_y = RY; if (s->sel < s->top) s->top = s->sel; if (s->sel >= s->top + NV) s->top = s->sel - NV + 1;
    char h[96]; if (!strcmp(s->page, "?") || !strcmp(s->page, "!")) snprintf(h, sizeof h, "%s", T[s->it].label); else snprintf(h, sizeof h, "%s", s->page);
    if (depth) g_arrow(c, x + 44, MY + 60, 12, 3, WHITE); g_text(c, &F32, x + (depth ? 72 : 36), MY + 40, h, WHITE); g_box(c, x + 36, MY + 96, w - 72, 2, 0, 0xff3a3f44u);
    for (int i = s->top; i < nr && i < s->top + NV; i++) {
        int y = first_y + (i - s->top) * RH, on = i == s->sel && can(i) && (view != MENU || inside); uint32_t k = on ? YELLOW : R[i].type == NOTE ? GREY : WHITE; const char *v = R[i].value; int r = x + w - 50;
        if (on) g_box(c, x + 20, y, w - 40, RH - 6, 8, SEL);
        g_text(c, R[i].type == NOTE ? &F25 : &F32, x + 44, y + (R[i].type == NOTE ? 24 : 18), R[i].label, k);
        switch (R[i].type) {
            case SW: { int o = T[R[i].it].val; g_box(c, r - 76, y + 20, 76, 38, 19, o ? 0xff2fa56bu : 0xff5a6066u); g_disc(c, (float)(o ? r - 19 : r - 57), (float)y + 39, 15, WHITE); break; }
            case CH: case SUB: case RUN: g_arrow(c, r - 8, y + 39, 10, 1, GREY); g_text(c, &F25, r - 34 - g_width(&F25, v), y + 23, v, GREY); break;
            case INFO: g_text(c, &F25, r - g_width(&F25, v), y + 23, v, GREY); break;
            case RADIO: g_disc(c, r - 16, y + 39, 15, GREY); g_disc(c, r - 16, y + 39, 12, SEL); if (*v) g_disc(c, r - 16, y + 39, 8, YELLOW); break;
            case SL: g_text(c, &F25, r - g_width(&F25, v), y + 23, v, adjust ? YELLOW : GREY); g_box(c, r - 500, y + 35, 400, 8, 4, 0xff5a6066u); g_box(c, r - 500, y + 35, 4 * T[R[i].it].val, 8, 4, adjust ? YELLOW : WHITE); g_disc(c, (float)(r - 500 + 4 * T[R[i].it].val), (float)y + 39, 14, adjust ? YELLOW : WHITE); break;
            default: break;
        }
    }
    if (nr > NV) { int all = NV * RH; g_box(c, x + w - 14, RY + all * s->top / nr, 5, all * NV / nr, 2, GREY); }
}
static void draw(void) {
    cur ^= 1; c = &C[cur]; memset(c->p, 0, W * H * 4); home();
    if (view == MENU) {
        g_box(c, MX, MY, MW, 5 * MH + 18, 8, PANEL); g_box(c, PX, MY, PW, 5 * MH + 18, 8, PANEL);
        for (int i = 0; i < nt; i++) { int y = MY + i * MH; uint32_t k = i == tab ? YELLOW : WHITE; if (i == tab) { g_box(c, MX, y, MW, MH, 8, DARK); if (!inside) g_box(c, MX, y, 6, MH, 3, YELLOW); } icon(tabs[i], MX + MW / 2, (float)y + 70, k); g_mid(c, &F25, MX + MW / 2, y + 106, TAB(i), k); }
        rows(PX, PW);
    } else if (view == CAMERA) { g_box(c, 1000, MY, 800, 5 * MH + 18, 8, PANEL); rows(1000, 800); }
    else if (view == QUICK) {
        g_box(c, 240, 820, 1440, 170, 12, PANEL);
        for (int i = 0; i < NQ; i++) { int x = 240 + i * 240, it = quick0() + i, on = T[it].val; char v[32]; if (i == NQ - 1) snprintf(v, 32, "%d%%", T[item("Display", "Brightness")].val); else strcpy(v, on ? "On" : "Off");
            if (i == qsel) g_box(c, x + 8, 828, 224, 154, 10, SEL); g_mid(c, &F25, x + 120, 850, T[it].label, i == qsel ? YELLOW : WHITE); if (i == 0) { g_disc(c, x + 120, 922, 22, WHITE); g_disc(c, x + 120, 922, 17, on ? 0xffe23b30u : SEL); } else g_mid(c, &F32, x + 120, 902, v, on && i < NQ - 1 ? GREEN : GREY); }
    }
    duss_hal_display_push_frame(disp, gui, desc[cur]);
}

/* ---- the buttons ---- */
static int own_tab(void) { if (tabs[tab] != 5) return 0; const char *i = find("core.settings"); if (i) launch(i); return 1; }     /* the N3's entry opens Tinkerglass at once */
enum { K_BACK = 158, K_OK = 28, K_UP = 108, K_DOWN = 103, K_LEFT = 106, K_RIGHT = 105 };
static void key(int k) {
    if (view == HOME) {
        if ((k == K_OK && !pd) || k == K_RIGHT) { menu_load(); view = MENU; inside = 0; show_tab(nt == 5 && n3); }
        else if (k == K_UP) { view = CAMERA; depth = 0; strcpy(S[0].page, "Camera Settings"); first(); }
        else if (k == K_DOWN) { view = QUICK; qsel = 0; }
        else if (k == (pd ? K_BACK : K_LEFT) && mods) { menu_load(); const char *i = find("core.settings"); if (i) launch(i); }
        return;
    }
    if (k == K_BACK) { back(); return; }
    if (view == QUICK) { if (k == K_LEFT && qsel) qsel--; else if (k == K_RIGHT && qsel < NQ - 1) qsel++; else if (k == K_OK) quick(qsel); else if (k == K_UP) back(); return; }
    if (view == MENU && !inside) { if (k == K_UP && tab) show_tab(tab - 1); else if (k == K_DOWN && tab < nt - 1) show_tab(tab + 1); else if (k == K_OK || k == K_RIGHT) { if (!own_tab()) inside = 1; } else if (k == K_LEFT) back(); return; }
    int *s = &S[depth].sel;
    if (adjust) { if (k == K_LEFT || k == K_DOWN) slide(R[*s].it, T[R[*s].it].val - 10); else if (k == K_RIGHT || k == K_UP) slide(R[*s].it, T[R[*s].it].val + 10); else adjust = 0; build(); return; }
    if (k == K_OK || k == K_RIGHT) { if (k == K_OK || (can(*s) && R[*s].type != SW && R[*s].type != RADIO)) press(*s); } else if (k == K_LEFT) back();
    else { int d = k == K_UP ? -1 : 1, i = *s + d; while (i >= 0 && i < nr && !can(i)) i += d; if (can(i)) *s = i; else if (d < 0) S[depth].top = 0; }
}
/* the pointer, as a motion controller's: x, y on the screen; click 0: it only moves. Returns whether something changed */
static int point(int x, int y, int click) {
    if (view == HOME) { if (click) key(K_RIGHT); return click; }
    if (view == QUICK) { int in = y >= 820 && y < 990 && x >= 240 && x < 1680, i = (x - 240) / 240, o = qsel; if (in) { if (click) quick(i); qsel = i; } else if (click) back(); return click || o != qsel; }
    if (view == MENU && x >= MX && x < MX + MW && y >= MY && y < MY + 5 * MH) { if (!click) return 0; int t = (y - MY) / MH; if (t >= nt) return 0; show_tab(t); inside = !own_tab(); return 1; }
    int px = view == MENU ? PX : 1000, pw = view == MENU ? PW : 800; if (x < px || x >= px + pw || y < MY || y > MY + 5 * MH + 18) { if (click) { view = HOME; adjust = 0; } return click; }
    if (y < MY + 96) { if (click && depth) back(); return click; }
    int i = S[depth].top + (y - RY) / RH; if (y < RY || !can(i) || i >= S[depth].top + NV) return 0;
    int ch = S[depth].sel != i || (view == MENU && !inside); if (view == MENU) inside = 1; if (ch) adjust = 0; S[depth].sel = i;
    if (click) { int l = px + pw - 550; if (R[i].type == SL) { if (x > l - 20 && x < l + 420) { slide(R[i].it, (x - l + 2) / 4); build(); } } else press(i); }
    return ch || click;
}
/* Goggles 2's touchpad: a tap is OK, a swipe a direction, a tap with two fingers BACK. Distances and times as Tinkerglass measured them */
static int pad(const struct input_event *e) {
    static struct { int on, sx, sy, x, y; } f[2]; static int slot, n, most, moved; static struct timespec t0;
    if (e->type == EV_ABS && e->code == ABS_MT_SLOT) slot = e->value; else if (slot < 0 || slot > 1) return 0;
    else if (e->type == EV_ABS && e->code == ABS_MT_TRACKING_ID) {
        if (e->value >= 0 && !f[slot].on) { if (!n) { clock_gettime(CLOCK_MONOTONIC, &t0); most = 0; } f[slot].on = 2; if (++n > most) most = n; } else if (e->value < 0 && f[slot].on) { f[slot].on = 0; n--; moved = 1; }
    } else if (e->type == EV_ABS && e->code == ABS_MT_POSITION_X) { f[slot].x = e->value; if (f[slot].on == 2) f[slot].sx = e->value; } else if (e->type == EV_ABS && e->code == ABS_MT_POSITION_Y) { f[slot].y = e->value; if (f[slot].on == 2) f[slot].sy = e->value; }
    else if (e->type == EV_SYN) {
        for (int i = 0; i < 2; i++) if (f[i].on == 2) { f[i].on = 1; f[i].sx = f[i].x; f[i].sy = f[i].y; }
        if (!moved || n) { moved = 0; return 0; } moved = 0;
        struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); long ms = (t.tv_sec - t0.tv_sec) * 1000 + (t.tv_nsec - t0.tv_nsec) / 1000000; int dx = f[0].x - f[0].sx, dy = f[0].y - f[0].sy, ax = abs(dx), ay = abs(dy);
        if (most > 1) return ms <= 1200 && ax <= 40 && ay <= 40 ? K_BACK : 0;
        if (ms <= 2000 && (ax >= 120 || ay >= 120)) { if (ax >= ay && T[item("Control", "Invert Horizontal Swipe")].val && view == HOME) dx = -dx; return ax >= ay ? dx < 0 ? K_LEFT : K_RIGHT : dy < 0 ? K_UP : K_DOWN; }
        return ms <= 1200 && ax <= 40 && ay <= 40 ? K_OK : 0;
    }
    return 0;
}
static int input_named(const char *want) {
    for (int i = 0; i < 16; i++) { char p[64], n[80] = ""; snprintf(p, sizeof p, "/dev/input/event%d", i); int f = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC); if (f < 0) continue; ioctl(f, EVIOCGNAME(sizeof n - 1), n); if (!strcmp(n, want)) return f; close(f); }
    return -1;
}
int main(void) {
    static struct { const char *n; void *a, *d, *r; } devs[3] = { { "/dev/ion0", (void *)main, (void *)main, 0 }, { "/dev/dji_display", (void *)main, (void *)main, 0 } };
    uint32_t zero = 0; void *ion, *dev; int8_t pl; g2 = is_g2(); pd = has_pad(); if (g2) { T = T2; NT = sizeof T2 / sizeof T2[0]; gui = 5; } pl = gui; mods = getenv("TG_EXPECT") != NULL;
    if (is_int()) { nt = getenv("TG_EXPECT") ? 5 : 4; T[item("About", "Device")].opt = "Goggles Integra emulator"; T[item("Control", "Invert Horizontal Swipe")].page = "-"; }      /* DJI's manual for the Integra names no More menu, and there is no touchpad */
    n3 = is_n3(); if (n3) { T = TN; NT = sizeof TN / sizeof TN[0]; nt = 4; if (mods) { nt = 5; tabs[0] = 5; for (int i = 1; i < 5; i++) tabs[i] = i - 1; } }
    if (duss_hal_initialize(devs) || duss_hal_device_open("/dev/ion0", &zero, &ion) || duss_hal_device_open("/dev/dji_display", &zero, &dev) || duss_hal_display_open(dev, &disp, 0)) return 3;
    for (int t = 0; duss_hal_display_aquire_plane(disp, 1, &pl); t++) { if (t > 50) return 4; usleep(100000); }
    for (int i = 0; i < 2; i++) {
        duss_hal_mem_alloc(ion, &PTR(desc[i], 0x20), W * H * 4, 0x80, 0, 0); void *v; duss_hal_mem_map(PTR(desc[i], 0x20), &v); C[i] = (cv_t){ v, W, H };
        U32(desc[i], 0x28) = 1; U32(desc[i], 0x38) = W; U32(desc[i], 0x3c) = H; U32(desc[i], 0x40) = W * 4;
    }
    uint8_t bl[24] = { 1 }; U32(bl, 4) = 255; bl[9] = 5; duss_hal_display_plane_blending_set(disp, gui, bl);
    int p = open(PL_PATH, O_RDWR | O_CLOEXEC); if (p >= 0) { G = mmap(0, sizeof(plane_t) * PL_N, PROT_READ | PROT_WRITE, MAP_SHARED, p, 0); if (G == MAP_FAILED) G = NULL; close(p); }
    for (int i = 0; i < NT; i++) def[i] = T[i].val; load(); if (G) G[7].pad[0] = (uint8_t)T[item("Display", "Brightness")].val;
    struct pollfd f[3] = { { open("/dev/input/event0", O_RDONLY | O_NONBLOCK | O_CLOEXEC), POLLIN, 0 }, { open(pd ? "/dev/input/event7" : "/dev/input/event3", O_RDONLY | O_NONBLOCK | O_CLOEXEC), POLLIN, 0 }, { input_named(pd ? "g3-mouse" : "ext_touch"), POLLIN, 0 } };
    static long root[512];                                  /* what the engine calls its root: mods only pass it on */
    int tx = 0, ty = 0, moved = 0, touched = 0; menu_load(); view = MENU; show_tab(nt == 5 && n3); draw();      /* the menu is open from the start, so that nobody takes the home screen for a fault */
    for (int round = 0;; round++) {
        int dirty = 0; struct input_event e; poll(f, 3, 50);
        for (int i = 0; i < 2; i++) while (read(f[i].fd, &e, sizeof e) == sizeof e) { int k = pd ? i ? pad(&e) : e.type == EV_KEY && e.value == 1 && e.code == G2_BACK ? K_BACK : 0 : e.type == EV_KEY && e.value == 1 ? e.code : 0; if (k) { key(k); dirty = 1; } }
        while (read(f[2].fd, &e, sizeof e) == sizeof e) if (e.type == EV_ABS) {
            if (e.code == ABS_MT_POSITION_X) { tx = e.value; moved = 1; } else if (e.code == ABS_MT_POSITION_Y) { ty = e.value; moved = 1; }
            else if (e.code == ABS_MT_TRACKING_ID && e.value < 0) dirty |= point(tx, ty, 1);
        }
        if (dirty) { touched = launched ? 0 : round; launched = 0; }      /* after opening a mod, its picture may take the menu's place at once */
        if (moved) { moved = 0; dirty |= point(tx, ty, 0); }
        if (round % 10 == 0 && live_look()) { dirty = 1; if (*live && view == MENU && (!touched || round - touched > 200)) { view = HOME; inside = 0; } }      /* a picture came: the menu makes room, unless somebody is using it */
        if (round % 10 == 5 && chip_look()) { dirty = 1; if (chip && view == MENU && (!touched || round - touched > 200)) { view = HOME; inside = 0; } }
        dirty |= CoreRoot__DoesNeedUpdate(root);
        if (dirty || round % 100 == 0) draw();
        EwProcessSignals();
    }
}
