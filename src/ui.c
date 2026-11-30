// pause menu and control settings for the Vita build: Resume, Controls (Contextual / Classic / Custom),
// the touchscreen flashlight frame, Return to title and Exit game. Settings live in <savedir>/vita_settings.ini.
#include "fp.h"
#include "ui.h"
#include <strings.h>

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
typedef struct { char s[96]; int px, font; unsigned col; struct Tex *t; int w, h; unsigned used; } TCache;
static TCache tc[48]; static unsigned tcTick;
static TCache *text_f(const char *s, int px, unsigned col, int font) {
    TCache *lru = &tc[0];
    for (int i = 0; i < 48; i++) {
        if (tc[i].t && tc[i].px == px && tc[i].col == col && tc[i].font == font && !strcmp(tc[i].s, s)) { tc[i].used = ++tcTick; return &tc[i]; }
        if (tc[i].used < lru->used) lru = &tc[i];
    }
    if (lru->t) { plat_tex_free(lru->t); lru->t = NULL; }
    font_select(font); int w, h; font_render(px, s, 0, 0, 0, 0, &w, &h, 1, 0);
    uint8_t *pxs = font_render(px, s, w + 4, h, 0, (int)col, &lru->w, &lru->h, 0, 0); font_select(0); if (!pxs) return NULL;
    lru->t = plat_tex(lru->w, lru->h, 0, pxs, lru->w * 4); free(pxs);
    snprintf(lru->s, sizeof lru->s, "%s", s); lru->px = px; lru->col = col; lru->font = font; lru->used = ++tcTick; return lru;
}
static TCache *text(const char *s, int px, unsigned col) { return text_f(s, px, col, 0); }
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
static void vo_draw(void);
void ui_draw(void) {
    vo_draw();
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

// ---------------- Vita Options page inside the game's Options screen (forward) ----------------
static int vo_open; static Obj voKey; static OI voOI;
static int on_options(void);
static void vo_buttons(unsigned pressed);
static void vo_place(Obj *cursor);
static void vo_entry_box(float *x, float *y, float *w, float *h);

// ---------------- button navigation in the game's own menus ----------------
static int navFrame = -1, nNavOi, navOn; static uint16_t navOi[64]; static Obj *navSel;
static void nav_add(uint16_t h) { for (int i = 0; i < nNavOi; i++) if (navOi[i] == h) return; if (nNavOi < 64) navOi[nNavOi++] = h; }
static void nav_scan(void) {
    nNavOi = 0; navSel = NULL; navFrame = G.fi; // navOn stays: after Cross opens a new screen the cursor shows up there right away
    for (int g = 0; g < G.ng; g++) for (int k = 0; k < G.g[g].nc; k++) {
        Evt *c = &G.g[g].c[k]; OI *eo = c->type >= 32 ? oi_get(c->oi) : NULL;
        int click = c->type == -6 && c->num == -7, touch = eo && eo->ext_kind == XK_TOUCH;
        if (!click && !touch) continue;
        for (int j = 0; j < c->np; j++) { Param *p = &c->p[j]; if (p->code != 1) continue;
            if (p->s[0] >= 0) nav_add((uint16_t)p->s[1]);
            else { int qi = p->s[0] & 0x7FFF; if (qi < G.nq) for (int m = 0; m < G.q[qi].n; m++) nav_add(G.q[qi].oi[m]->handle); } }
    }
}
static int nav_rect(Obj *o, float *x, float *y, float *w, float *h) {
    int l, t, r, b; obj_rect(o, &l, &t, &r, &b); *x = l - G.winx; *y = t - G.winy; *w = r - l; *h = b - t;
    if (*w < 8 || *h < 8 || *w > G.w * 0.8f || *h > G.h * 0.8f) return 0; // skip dots and full-screen touch zones
    return *x + *w > 0 && *y + *h > 0 && *x < G.w && *y < G.h;
}
static int is_cursor(Obj *o) { return o->oi->name && !strncmp(o->oi->name, "cursor", 6); } // the game's own >> cursor, which nav_place moves: never a menu item
static int is_target(Obj *o) { if (!o || o->dead || is_cursor(o)) return 0; for (int i = 0; i < nNavOi; i++) if (o->oi->handle == navOi[i]) return 1; return 0; }
// the items: visible objects the game reacts to, and hidden touch zones that sit on a visible button (highlight the button, tap the zone)
typedef struct { Obj *key; float x, y, w, h, tx, ty; } NavItem;
static NavItem nit[96]; static int nn;
static void nav_items(void) {
    nn = 0;
    for (int i = 0; i < G.nobjslots && nn < 96; i++) {
        Obj *o = G.obj[i]; float x, y, w, h; if (!is_target(o) || o->type == 3 || !nav_rect(o, &x, &y, &w, &h) || (!o->hidden && !obj_shown(o))) continue; // buttons only, not texts like the version number
        NavItem e = {o, x, y, w, h, x + w / 2, y + h / 2};
        if (o->hidden) { // a hidden zone counts only when a visible object is under its centre
            Obj *vis = NULL; float vx = 0, vy = 0, vw = 0, vh = 0;
            for (int j = 0; j < G.nobjslots; j++) { Obj *v = G.obj[j]; float a, bb, c, d; if (!v || v == o || v->type != 2 || is_cursor(v) || !obj_shown(v) || !nav_rect(v, &a, &bb, &c, &d)) continue;
                float ox0 = a > x ? a : x, oy0 = bb > y ? bb : y, ox1 = a + c < x + w ? a + c : x + w, oy1 = bb + d < y + h ? bb + d : y + h; // most of the object lies inside the zone
                if (ox1 > ox0 && oy1 > oy0 && (ox1 - ox0) * (oy1 - oy0) >= c * d * 0.6f && (!vis || c * d < vw * vh)) { vis = v; vx = a; vy = bb; vw = c; vh = d; } }
            if (!vis) { // or a backdrop label (e.g. "Back" drawn into the background layer)
                int found = 0;
                for (int k = 0; k < G.nlo && !found; k++) { LO *lo = &G.lo[k]; OI *bo = oi_get(lo->oi); if (!bo || bo->type > 1 || bo->bimage < 0 || bo->bimage >= G.nimg) continue;
                    float bw = G.img[bo->bimage].w, bh = G.img[bo->bimage].h, bx = lo->x - G.winx, by = lo->y - G.winy;
                    if (bw > G.w * 0.8f || bh > G.h * 0.8f) continue;
                    if (e.tx >= bx && e.tx < bx + bw && e.ty >= by && e.ty < by + bh) { found = 1; float ix0 = bx > x ? bx : x, iy0 = by > y ? by : y, ix1 = bx + bw < x + w ? bx + bw : x + w, iy1 = by + bh < y + h ? by + bh : y + h; e.x = ix0; e.y = iy0; e.w = ix1 - ix0; e.h = iy1 - iy0; } }
                if (!found) continue;
                if (!nn || 1) { e.tx = e.x + e.w / 2; e.ty = e.y + e.h / 2; }
                int dup = 0; for (int k = 0; k < nn; k++) if (nit[k].key == o) dup = 1; if (!dup && nn < 96) nit[nn++] = e;
                continue;
            }
            float ix0 = vx > x ? vx : x, iy0 = vy > y ? vy : y, ix1 = vx + vw < x + w ? vx + vw : x + w, iy1 = vy + vh < y + h ? vy + vh : y + h;
            e.key = vis; e.x = vx; e.y = vy; e.w = vw; e.h = vh; e.tx = (ix0 + ix1) / 2; e.ty = (iy0 + iy1) / 2;
        }
        int dup = 0; for (int k = 0; k < nn; k++) if (e.tx >= nit[k].x && e.tx < nit[k].x + nit[k].w && e.ty >= nit[k].y && e.ty < nit[k].y + nit[k].h &&
                                                     nit[k].tx >= e.x && nit[k].tx < e.x + e.w && nit[k].ty >= e.y && nit[k].ty < e.y + e.h) { dup = 1; if (!o->hidden && nit[k].key != o) nit[k] = e; break; }
        if (!dup) nit[nn++] = e;
    }
    if (!vo_open && nn < 96 && on_options()) { NavItem e; e.key = &voKey; vo_entry_box(&e.x, &e.y, &e.w, &e.h); e.tx = e.x + e.w / 2; e.ty = e.y + e.h / 2; nit[nn++] = e; } // our "Vita Options" row
}
static NavItem *nav_first(void) { NavItem *b = NULL; float bs = 1e18f; for (int i = 0; i < nn; i++) { float k = (float)(int)((nit[i].y + nit[i].h / 2) / 24) * 10000 + nit[i].x + nit[i].w / 2; if (k < bs) { bs = k; b = &nit[i]; } } return b; }
static NavItem *nav_find(Obj *key) { for (int i = 0; i < nn; i++) if (nit[i].key == key) return &nit[i]; return NULL; }
static int has_back(Obj *o) {
    const char *s = o->type == 3 && o->text ? o->text : o->oi->name; if (!s) return 0;
    for (; *s; s++) if (!strncasecmp(s, "back", 4)) return 1;
    return 0;
}
void nav_hide(void) { navOn = 0; }
// the game's own menu blip (blip3 on channel 3), which the PC version plays when the arrow keys move the cursor
static void nav_blip(void) { static int h = -2; if (h == -2) h = snd_find("blip3"); if (h >= 0) snd_play(h, 2, 1); }
int nav_update(unsigned pressed, int *tapx, int *tapy) {
    if (navFrame != G.fi) nav_scan();
    if (vo_open) { if (pressed & (UB_UP | UB_DOWN | UB_LEFT | UB_RIGHT | UB_CROSS | UB_CIRCLE | UB_SQUARE)) { navOn = 1; vo_buttons(pressed); } return 0; }
    if (!nNavOi || !(pressed & (UB_UP | UB_DOWN | UB_LEFT | UB_RIGHT | UB_CROSS | UB_CIRCLE))) return 0;
    nav_items(); if (!nn) return 0;
    NavItem *cur = nav_find(navSel);
    if (pressed & UB_CIRCLE) { // Back
        for (int i = 0; i < nn; i++) if (has_back(nit[i].key)) { *tapx = (int)nit[i].tx; *tapy = (int)nit[i].ty; return 1; }
        return 0;
    }
    if (!navOn || !cur) { // the first press only shows the highlight on the top-left item
        if (!cur) cur = nav_first();
        navSel = cur->key; navOn = 1; if (!(pressed & UB_CROSS)) { nav_blip(); return 0; }
    }
    if (pressed & UB_CROSS) { *tapx = (int)cur->tx; *tapy = (int)cur->ty; return 1; }
    float cx = cur->x + cur->w / 2, cy = cur->y + cur->h / 2;
    if (pressed & (UB_UP | UB_DOWN)) { // up / down: the nearest item straight above / below (columns, like the Options screen), otherwise the next one in reading order
        int dy = (pressed & UB_DOWN) ? 1 : -1; NavItem *bestv = NULL; float bsv = 1e9f;
        for (int i = 0; i < nn; i++) { if (&nit[i] == cur) continue;
            float ax = nit[i].x + nit[i].w / 2 - cx, ay = nit[i].y + nit[i].h / 2 - cy, along = ay * dy, perp = fabsf(ax);
            if (along <= 8 || perp > along * 1.5f) continue; float sc = along + perp * 2.5f; if (sc < bsv) { bsv = sc; bestv = &nit[i]; } }
        if (bestv) { navSel = bestv->key; nav_blip(); return 0; }
        int ord[96]; float key[96]; int n = 0, at = 0;
        for (int i = 0; i < nn; i++) { float k = (float)(int)((nit[i].y + nit[i].h / 2) / 24) * 10000 + nit[i].x + nit[i].w / 2; int j = n++;
            while (j > 0 && key[j - 1] > k) { ord[j] = ord[j - 1]; key[j] = key[j - 1]; j--; } ord[j] = i; key[j] = k; }
        for (int i = 0; i < n; i++) if (&nit[ord[i]] == cur) at = i;
        __typeof__(navSel) prev = navSel; navSel = nit[ord[(at + ((pressed & UB_DOWN) ? 1 : n - 1)) % n]].key; if (navSel != prev) nav_blip();
        return 0;
    }
    int dx = (pressed & UB_RIGHT) ? 1 : -1; NavItem *best = NULL; float bs = 1e9f;
    for (int i = 0; i < nn; i++) { if (&nit[i] == cur) continue;
        float ax = nit[i].x + nit[i].w / 2 - cx, ay = nit[i].y + nit[i].h / 2 - cy, along = ax * dx, perp = fabsf(ay);
        if (along <= 4) continue; float sc = along + perp * 2.5f; if (sc < bs) { bs = sc; best = &nit[i]; } }
    if (best && best->key != navSel) { navSel = best->key; nav_blip(); }
    return 0;
}
void nav_place(void) { // no box of our own: the game's own arrow cursor goes next to the selected item, where a touch would put it
    if (open_) return;
    Obj *cur = NULL; for (int i = 0; i < G.nobjslots && !cur; i++) { Obj *c = G.obj[i]; if (c && !c->dead && c->oi->name && !strncmp(c->oi->name, "cursor", 6)) cur = c; }
    if (!cur) return; // only the menu screens have the game's cursor (keeps this off the office and minigames)
    if (vo_open) { vo_place(cur); return; }
    if (!navOn) return;
    if (navFrame != G.fi) nav_scan();
    nav_items(); NavItem *e = nav_find(navSel); if (!e) { e = nav_first(); if (!e) return; navSel = e->key; } // the selected button went away (new screen, dialog): start at the first one
    for (int i = 0; i < G.nobjslots; i++) { Obj *c = G.obj[i];
        if (!c || c->dead || !c->oi->name || strncmp(c->oi->name, "cursor", 6)) continue;
        if (e->key == &voKey) { c->x = (int)e->x - 32; c->y = (int)(e->y + e->h / 2); continue; }
        int l, t, r, b; obj_rect(e->key, &l, &t, &r, &b); c->x = l - 32; c->y = (t + b) / 2; } // like the game: X = left edge - 32, Y = the middle of the button
}
void nav_debug(void) { if (navFrame != G.fi) nav_scan(); nav_items(); printf("selected %s\n", navSel && navSel->oi->name ? navSel->oi->name : "-"); for (int i = 0; i < nn; i++) printf("item %d key #%d '%s' box %.0f,%.0f %.0fx%.0f tap %.0f,%.0f\n", i, nit[i].key->idx, nit[i].key->oi->name ? nit[i].key->oi->name : "", nit[i].x, nit[i].y, nit[i].w, nit[i].h, nit[i].tx, nit[i].ty); }

// ---------------- Vita Options page inside the game's Options screen ----------------
// The game's Options screen has a free spot under "Forced Subtitles": "Vita Options" goes there, in the same
// two-column layout (small label, big value under it). Its page shows the Vita-only settings the same way;
// the game's own rows are hidden meanwhile, its Back button and >> cursor stay.
#define VO_LPX 24   // label size (the game's option labels)
#define VO_VPX 44   // value size
enum { C_LAYOUT, C_FLASH, C_MAP, C_BIND0 };
typedef struct { int col, row; const char *label; int id; } VoCell;
static const VoCell voMain[] = {{0, 0, "Control Layout", C_LAYOUT}, {0, 1, "Flashlight Frame", C_FLASH}, {1, 0, "Button Mapping", C_MAP}};
static const VoCell voMap[] = {{0, 0, "L Button", C_BIND0}, {1, 0, "R Button", C_BIND0 + 1}, {0, 1, "Cross", C_BIND0 + 2}, {1, 1, "Circle", C_BIND0 + 3},
                               {0, 2, "Square", C_BIND0 + 4}, {1, 2, "Triangle", C_BIND0 + 5}, {0, 3, "Control Layout", C_LAYOUT}};
static const char *voAct[A_COUNT] = {"None", "Monitor", "Mask", "Flashlight", "Left Light", "Right Light", "Side Light", "Music Box", "Mute Call"};
static int vo_page, vo_sel; static unsigned voEat; static int voOptFrame = -1, voOptIs;
static int vo_n(void) { return vo_page ? (int)(sizeof voMap / sizeof voMap[0]) : (int)(sizeof voMain / sizeof voMain[0]); }
static const VoCell *vo_cell(int i) { return vo_page ? &voMap[i] : &voMain[i]; }
static int on_options(void) { // the game's Options screen (it has the Forced Subtitles button)
    if (voOptFrame != G.fi) { voOptFrame = G.fi; voOptIs = 0; voOI.name = "vitaOptions"; voKey.oi = &voOI; voKey.idx = -1; }
    if (voOptIs) return 1;
    for (int i = 0; i < G.nobjslots; i++) { Obj *o = G.obj[i]; if (o && !o->dead && o->oi->name && !strncmp(o->oi->name, "btnSubsForced", 13)) { voOptIs = 1; return 1; } }
    return 0;
}
static const char *vo_value(int id) {
    if (id == C_LAYOUT) return layoutName[ui_cfg.layout];
    if (id == C_FLASH) return ui_cfg.hideflash ? "Hidden" : "Shown";
    if (id == C_MAP) return "Open";
    return voAct[ui_action_for(id - C_BIND0)];
}
static float col_x(int col) { return col ? 760 : 264; }
static void value_box(const char *v, int col, int row, float *x, float *y, float *w, float *h) {
    TCache *c = text_f(v, VO_VPX, 0xFFFFFF, 1); float tw = c ? c->w : 100, th = c ? c->h : 50;
    *w = tw; *h = th; *x = col_x(col) - tw / 2; *y = 136 + row * 160 - th / 2;
}
static void vo_entry_box(float *x, float *y, float *w, float *h) { value_box("Open", 1, 3, x, y, w, h); }
static void vo_set_open(int on) { vo_open = on; g_voHide = on; vo_page = 0; vo_sel = 0; if (!on) navSel = &voKey; }
static void vo_back(void) { nav_blip(); if (vo_page) { vo_page = 0; vo_sel = 2; } else vo_set_open(0); }
static void vo_activate(int i, int d) {
    int n = vo_n(); if (i >= n) { vo_back(); return; }
    int id = vo_cell(i)->id; nav_blip();
    if (id == C_MAP) { vo_page = 1; vo_sel = 0; return; }
    if (id == C_LAYOUT) ui_cfg.layout = (ui_cfg.layout + d + NLAYOUT) % NLAYOUT;
    else if (id == C_FLASH) ui_cfg.hideflash = !ui_cfg.hideflash;
    else { int k = id - C_BIND0; if (ui_cfg.layout != LAYOUT_CUSTOM) { for (int j = 0; j < NBIND; j++) ui_cfg.custom[j] = layoutMap[ui_cfg.layout][j]; ui_cfg.layout = LAYOUT_CUSTOM; }
        ui_cfg.custom[k] = (ui_cfg.custom[k] + d + A_COUNT) % A_COUNT; }
    ui_save();
}
static void vo_center(int i, float *x, float *y) { if (i >= vo_n()) { *x = 907; *y = 696; return; } const VoCell *c = vo_cell(i); *x = col_x(c->col); *y = 136 + c->row * 160; }
static void vo_buttons(unsigned pressed) {
    int n = vo_n() + 1; // + Back
    if (pressed & UB_CIRCLE) { vo_back(); return; }
    if (pressed & UB_CROSS) { vo_activate(vo_sel, 1); return; }
    if (pressed & UB_SQUARE) { if (vo_sel < vo_n()) vo_activate(vo_sel, -1); return; }
    int dx = (pressed & UB_RIGHT) ? 1 : (pressed & UB_LEFT) ? -1 : 0, dy = (pressed & UB_DOWN) ? 1 : (pressed & UB_UP) ? -1 : 0; if (!dx && !dy) return;
    float cx, cy; vo_center(vo_sel, &cx, &cy); int best = -1; float bs = 1e9f;
    for (int i = 0; i < n; i++) { if (i == vo_sel) continue; float x, y; vo_center(i, &x, &y); float ax = x - cx, ay = y - cy;
        float along = dx ? ax * dx : ay * dy, perp = dx ? fabsf(ay) : fabsf(ax);
        if (along <= 8 || (dy && perp > along * 1.5f)) continue; float sc = along + perp * 2.5f; if (sc < bs) { bs = sc; best = i; } }
    if (best < 0 && dy) best = dy > 0 ? (vo_sel + 1) % n : (vo_sel + n - 1) % n; // past the end of a column: the next item, then around
    if (best >= 0 && best != vo_sel) { vo_sel = best; nav_blip(); }
}
static void vo_place(Obj *cursor) {
    if (!navOn) { cursor->x = -999; cursor->y = -999; return; }
    if (vo_sel >= vo_n()) { cursor->x = 854 - 32; cursor->y = 696; return; }
    const VoCell *c = vo_cell(vo_sel); float x, y, w, h; value_box(vo_value(c->id), c->col, c->row, &x, &y, &w, &h); cursor->x = (int)x - 32; cursor->y = (int)(y + h / 2);
}
static void eat(int i) { Touch *t = &G.in.t[i]; t->isnew = 0; t->down = 0; t->ended = 0; voEat |= 1u << i; }
// called at the start of every game tick: our page takes the touches it uses, and all of them while it is open
void vopt_input(void) {
    if (!on_options()) { if (vo_open) vo_set_open(0); voEat = 0; return; }
    for (int i = 0; i < MAXTOUCH; i++) {
        Touch *t = &G.in.t[i];
        if (t->isnew) {
            voEat &= ~(1u << i); float x = t->x + G.winx, y = t->y + G.winy;
            if (!vo_open) { if (x >= 560 && x < 960 && y >= 536 && y < 660) { eat(i); nav_blip(); vo_set_open(1); } continue; }
            eat(i);
            if (x >= 840 && x < 975 && y >= 650 && y < 745) { vo_sel = vo_n(); vo_back(); continue; }
            for (int k = 0; k < vo_n(); k++) { const VoCell *c = vo_cell(k); float x0 = c->col ? 560 : 64, y0 = 56 + c->row * 160;
                if (x >= x0 && x < x0 + 400 && y >= y0 && y < y0 + 116) { vo_sel = k; vo_activate(k, 1); break; } }
            continue;
        }
        if (voEat >> i & 1) { if (t->ended) voEat &= ~(1u << i); t->down = 0; t->ended = 0; }
        else if (vo_open) eat(i);
    }
}
static void label_at(const char *s, int col, int row) { TCache *c = text(s, VO_LPX, 0xFFFFFF); if (!c || !c->t) return;
    float x = col_x(col) - c->w / 2.0f, y = 104 + row * 160 - c->h; float xy[8] = {x, y, x + c->w, y, x + c->w, y + c->h, x, y + c->h}; plat_quad(c->t, 0, 0, 1, 1, xy, 0xFFFFFFFF, 0); }
static void value_at(const char *v, int col, int row) { TCache *c = text_f(v, VO_VPX, 0xFFFFFF, 1); if (!c || !c->t) return;
    float x, y, w, h; value_box(v, col, row, &x, &y, &w, &h); float xy[8] = {x, y, x + w, y, x + w, y + h, x, y + h}; plat_quad(c->t, 0, 0, 1, 1, xy, 0xFFFFFFFF, 0); }
static void vo_draw(void) {
    if (!on_options()) return;
    if (!vo_open) { label_at("Vita Options", 1, 3); value_at("Open", 1, 3); return; }
    for (int i = 0; i < vo_n(); i++) { const VoCell *c = vo_cell(i); label_at(c->label, c->col, c->row); value_at(vo_value(c->id), c->col, c->row); }
}
