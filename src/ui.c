// pause menu and control settings for the Vita build: Resume, Controls (Contextual / Classic / Custom),
// the touchscreen flashlight frame, Return to title and Exit game. Settings live in <savedir>/vita_settings.ini.
#include "fp.h"
#include "ui.h"

const unsigned ui_bindbits[NBIND] = {UB_L, UB_R, UB_CROSS, UB_CIRCLE, UB_SQUARE, UB_TRIANGLE};
static const char *bindName[NBIND] = {"L", "R", "Cross", "Circle", "Square", "Triangle"};
static const char *actName[A_COUNT] = {"Unassigned", "Camera monitor", "Freddy mask", "Flashlight", "Left vent light", "Right vent light",
                                       "Light (side you face)", "Wind music box", "Mute call"};
static const char *layoutName[NLAYOUT] = {"Contextual", "Classic", "Custom"};
static const int layoutMap[2][NBIND] = {
    // L         R            Cross    Circle      Square        Triangle
    {A_MASK, A_MONITOR, A_FLASH, A_MUTE,    A_LIGHT_SIDE, A_MUSICBOX}, // Contextual
    {A_MASK, A_MONITOR, A_FLASH, A_LIGHT_R, A_LIGHT_L,    A_MUSICBOX}, // Classic
};
UICfg ui_cfg = {LAYOUT_CONTEXTUAL, {A_MASK, A_MONITOR, A_FLASH, A_LIGHT_R, A_LIGHT_L, A_MUSICBOX}, 0};

int ui_action_for(int bind) {
    if (bind < 0 || bind >= NBIND) return A_NONE;
    if (ui_cfg.layout == LAYOUT_CUSTOM) return ui_cfg.custom[bind];
    return layoutMap[ui_cfg.layout][bind];
}

// ---------------- settings file ----------------
static void cfg_path(char *p, size_t n) { snprintf(p, n, "%s/vita_settings.ini", G.savedir); }
void ui_load(void) {
    char p[300]; cfg_path(p, sizeof p); FILE *f = fopen(p, "r"); if (!f) { g_hideFlashUI = ui_cfg.hideflash; return; }
    char line[128];
    while (fgets(line, sizeof line, f)) {
        int v, k;
        if (sscanf(line, "layout=%d", &v) == 1 && v >= 0 && v < NLAYOUT) ui_cfg.layout = v;
        else if (sscanf(line, "hideflash=%d", &v) == 1) ui_cfg.hideflash = v != 0;
        else if (sscanf(line, "bind%d=%d", &k, &v) == 2 && k >= 0 && k < NBIND && v >= 0 && v < A_COUNT) ui_cfg.custom[k] = v;
    }
    fclose(f); g_hideFlashUI = ui_cfg.hideflash;
}
void ui_save(void) {
    char p[300]; cfg_path(p, sizeof p); FILE *f = fopen(p, "w"); if (!f) return;
    fprintf(f, "layout=%d\nhideflash=%d\n", ui_cfg.layout, ui_cfg.hideflash);
    for (int k = 0; k < NBIND; k++) fprintf(f, "bind%d=%d\n", k, ui_cfg.custom[k]);
    fclose(f); g_hideFlashUI = ui_cfg.hideflash;
}

// ---------------- text ----------------
typedef struct { char s[96]; int px; unsigned col; struct Tex *t; int w, h; unsigned used; } TCache;
static TCache tc[48]; static unsigned tcTick;
static TCache *text(const char *s, int px, unsigned col) {
    TCache *lru = &tc[0];
    for (int i = 0; i < 48; i++) {
        if (tc[i].t && tc[i].px == px && tc[i].col == col && !strcmp(tc[i].s, s)) { tc[i].used = ++tcTick; return &tc[i]; }
        if (tc[i].used < lru->used) lru = &tc[i];
    }
    if (lru->t) { plat_tex_free(lru->t); lru->t = NULL; }
    int w, h; font_render(px, s, 0, 0, 0, 0, &w, &h, 1, 0);
    uint8_t *pxs = font_render(px, s, w + 4, h, 0, (int)col, &lru->w, &lru->h, 0, 0); if (!pxs) return NULL;
    lru->t = plat_tex(lru->w, lru->h, 0, pxs, lru->w * 4); free(pxs);
    snprintf(lru->s, sizeof lru->s, "%s", s); lru->px = px; lru->col = col; lru->used = ++tcTick; return lru;
}
static void draw_text(const char *s, int px, unsigned col, float x, float y, int align) { // align: 0 left, 1 centre, 2 right
    TCache *c = text(s, px, col); if (!c || !c->t) return;
    if (align == 1) x -= c->w / 2.0f; else if (align == 2) x -= c->w;
    float xy[8] = {x, y, x + c->w, y, x + c->w, y + c->h, x, y + c->h}; plat_quad(c->t, 0, 0, 1, 1, xy, 0xFFFFFFFF, 0);
}

// ---------------- menu ----------------
enum { P_MAIN, P_CONTROLS, P_CONFIRM_TITLE, P_CONFIRM_EXIT };
enum { I_RESUME, I_CONTROLS, I_FLASH, I_TITLE, I_EXIT,                                  // main
       I_LAYOUT, I_BIND0, I_BACK = I_BIND0 + NBIND,                                      // controls
       I_NO, I_YES };                                                                    // confirm
static int open_, page, sel, nItems, items[16];
static float rowY[16], rowH = 50, panelX, panelW;

int ui_is_open(void) { return open_; }
static void build(void) {
    nItems = 0;
    if (page == P_MAIN) { items[nItems++] = I_RESUME; items[nItems++] = I_CONTROLS; items[nItems++] = I_FLASH;
        if (G.fi >= 2) items[nItems++] = I_TITLE; // not on the title screen itself
        items[nItems++] = I_EXIT; }
    else if (page == P_CONTROLS) { items[nItems++] = I_LAYOUT; for (int k = 0; k < NBIND; k++) items[nItems++] = I_BIND0 + k; items[nItems++] = I_BACK; }
    else { items[nItems++] = I_NO; items[nItems++] = I_YES; }
    if (sel >= nItems) sel = nItems - 1; if (sel < 0) sel = 0;
}
void ui_open(void) { open_ = 1; page = P_MAIN; sel = 0; build(); }
static void go(int p, int s) { page = p; sel = s; build(); }

// change a value row by d (-1 / +1); returns 1 if the row has a value
static int change(int it, int d) {
    if (it == I_CONTROLS || it == I_LAYOUT) { ui_cfg.layout = (ui_cfg.layout + d + NLAYOUT) % NLAYOUT; ui_save(); return 1; }
    if (it == I_FLASH) { ui_cfg.hideflash = !ui_cfg.hideflash; ui_save(); return 1; }
    if (it >= I_BIND0 && it < I_BIND0 + NBIND) {
        int k = it - I_BIND0;
        if (ui_cfg.layout != LAYOUT_CUSTOM) { for (int j = 0; j < NBIND; j++) ui_cfg.custom[j] = layoutMap[ui_cfg.layout][j]; ui_cfg.layout = LAYOUT_CUSTOM; }
        ui_cfg.custom[k] = (ui_cfg.custom[k] + d + A_COUNT) % A_COUNT; ui_save(); return 1;
    }
    return 0;
}
static int activate(int it) {
    switch (it) {
    case I_RESUME: open_ = 0; return UI_RESUME;
    case I_CONTROLS: go(P_CONTROLS, 0); return UI_NONE;
    case I_FLASH: change(it, 1); return UI_NONE;
    case I_TITLE: go(P_CONFIRM_TITLE, 0); return UI_NONE;
    case I_EXIT: go(P_CONFIRM_EXIT, 0); return UI_NONE;
    case I_LAYOUT: change(it, 1); return UI_NONE;
    case I_BACK: go(P_MAIN, 1); return UI_NONE;
    case I_NO: go(P_MAIN, page == P_CONFIRM_TITLE ? 3 : nItems); return UI_NONE;
    case I_YES: { int r = page == P_CONFIRM_TITLE ? UI_TITLE : UI_EXIT; open_ = 0; return r; }
    }
    if (it >= I_BIND0 && it < I_BIND0 + NBIND) change(it, 1);
    return UI_NONE;
}
int ui_update(unsigned pressed, int tap, int tx, int ty) {
    if (!open_) return UI_NONE;
    build();
    if (pressed & UB_START) { if (page == P_MAIN) { open_ = 0; return UI_RESUME; } go(P_MAIN, 0); return UI_NONE; }
    if (pressed & UB_UP) sel = (sel + nItems - 1) % nItems;
    if (pressed & UB_DOWN) sel = (sel + 1) % nItems;
    if (pressed & UB_LEFT) change(items[sel], -1);
    if (pressed & UB_RIGHT) change(items[sel], 1);
    if (pressed & UB_CIRCLE) { if (page == P_MAIN) { open_ = 0; return UI_RESUME; } if (page == P_CONFIRM_EXIT) go(P_MAIN, nItems); else go(P_MAIN, page == P_CONTROLS ? 1 : 3); return UI_NONE; }
    if (pressed & UB_CROSS) return activate(items[sel]);
    if (tap) { // only the drawn rows react to touch
        for (int i = 0; i < nItems; i++) if (tx >= panelX && tx < panelX + panelW && ty >= rowY[i] && ty < rowY[i] + rowH) {
            sel = i; int it = items[i];
            if ((it == I_CONTROLS || it == I_LAYOUT || (it >= I_BIND0 && it < I_BIND0 + NBIND)) && tx < panelX + panelW / 2 - 40) { if (it == I_CONTROLS && tx < panelX + panelW * 0.45f) return activate(it); change(it, it == I_CONTROLS ? 0 : -1); return UI_NONE; }
            return activate(it);
        }
    }
    return UI_NONE;
}

static void row(int i, const char *label, const char *value, int dim) {
    float y = rowY[i]; int s = i == sel;
    if (s) plat_rect(panelX + 8, y, panelW - 16, rowH - 4, 0x303030C0u);
    if (s) plat_rect(panelX + 8, y, 6, rowH - 4, 0xE0C030FFu);
    unsigned c = dim ? 0x808080 : (s ? 0xFFFFFF : 0xC8C8C8);
    if (value) { draw_text(label, 28, c, panelX + 36, y + 8, 0);
        char v[96]; snprintf(v, sizeof v, s && !dim ? "<  %s  >" : "%s", value); draw_text(v, 28, dim ? 0x808080 : (s ? 0xFFE070 : 0xC8C8C8), panelX + panelW - 36, y + 8, 2); }
    else draw_text(label, 28, c, panelX + panelW / 2, y + 8, 1);
}
void ui_draw(void) {
    if (!open_) return;
    build();
    plat_rect(0, 0, G.w, G.h, 0x000000B4u);
    panelW = 720; panelX = (G.w - panelW) / 2;
    const char *title = page == P_MAIN ? "PAUSED" : page == P_CONTROLS ? "CONTROLS" : page == P_CONFIRM_TITLE ? "RETURN TO TITLE?" : "EXIT THE GAME?";
    float h = 110 + nItems * rowH + (page == P_CONTROLS ? 90 : page >= P_CONFIRM_TITLE ? 50 : 20), y0 = (G.h - h) / 2;
    plat_rect(panelX, y0, panelW, h, 0x101010E8u); plat_rect(panelX, y0, panelW, 3, 0xC03020FFu); plat_rect(panelX, y0 + h - 3, panelW, 3, 0xC03020FFu);
    draw_text(title, 40, 0xFFFFFF, G.w / 2.0f, y0 + 22, 1);
    float y = y0 + 90;
    if (page >= P_CONFIRM_TITLE) { draw_text(page == P_CONFIRM_TITLE ? "Progress in the current night will be lost." : "Unsaved progress will be lost.", 24, 0xB0B0B0, G.w / 2.0f, y - 14, 1); y += 30; }
    for (int i = 0; i < nItems; i++) {
        rowY[i] = y + i * rowH; int it = items[i];
        switch (it) {
        case I_RESUME: row(i, "Resume", NULL, 0); break;
        case I_CONTROLS: row(i, "Controls", layoutName[ui_cfg.layout], 0); break;
        case I_FLASH: row(i, "Touch flashlight frame", ui_cfg.hideflash ? "Hidden" : "Shown", 0); break;
        case I_TITLE: row(i, "Return to title", NULL, 0); break;
        case I_EXIT: row(i, "Exit game", NULL, 0); break;
        case I_LAYOUT: row(i, "Layout", layoutName[ui_cfg.layout], 0); break;
        case I_BACK: row(i, "Back", NULL, 0); break;
        case I_NO: row(i, "No", NULL, 0); break;
        case I_YES: row(i, "Yes", NULL, 0); break;
        default: if (it >= I_BIND0 && it < I_BIND0 + NBIND) { int k = it - I_BIND0; row(i, bindName[k], actName[ui_action_for(k)], ui_cfg.layout != LAYOUT_CUSTOM && i != sel); }
        }
    }
    if (page == P_CONTROLS) {
        float iy = y + nItems * rowH + 6;
        draw_text("D-pad / left stick: look around, switch cameras, move", 22, 0x9A9A9A, G.w / 2.0f, iy, 1);
        draw_text("Select: mute call    Start: pause    Touch always works", 22, 0x9A9A9A, G.w / 2.0f, iy + 30, 1);
    }
    if (page == P_MAIN) draw_text("Cross: select    Circle / Start: resume    Left / Right: change", 20, 0x808080, G.w / 2.0f, y0 + h + 14, 1);
}
