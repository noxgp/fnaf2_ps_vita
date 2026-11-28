// pause menu and Vita control settings (drawn on top of the game in game coordinates)
#pragma once

// buttons as the menu sees them (the platform maps its own pad bits to these)
enum { UB_UP = 1, UB_DOWN = 2, UB_LEFT = 4, UB_RIGHT = 8, UB_CROSS = 16, UB_CIRCLE = 32, UB_SQUARE = 64, UB_TRIANGLE = 128,
       UB_L = 256, UB_R = 512, UB_START = 1024, UB_SELECT = 2048 };

// gameplay actions a button can do
enum { A_NONE, A_MONITOR, A_MASK, A_FLASH, A_LIGHT_L, A_LIGHT_R, A_LIGHT_SIDE, A_MUSICBOX, A_MUTE, A_COUNT };

// buttons that can be assigned
enum { BIND_L, BIND_R, BIND_CROSS, BIND_CIRCLE, BIND_SQUARE, BIND_TRIANGLE, NBIND };
extern const unsigned ui_bindbits[NBIND];

enum { LAYOUT_CONTEXTUAL, LAYOUT_CLASSIC, LAYOUT_CUSTOM, NLAYOUT };
typedef struct { int layout; int custom[NBIND]; int hideflash; } UICfg;
extern UICfg ui_cfg;

enum { UI_NONE, UI_RESUME, UI_TITLE, UI_EXIT };

void ui_load(void);
void ui_save(void);
int ui_action_for(int bind);            // action of a button in the current layout
int ui_is_open(void);
void ui_open(void);
int ui_update(unsigned pressed, int tap, int tx, int ty); // tap: a new touch at (tx, ty) in game coordinates
void ui_draw(void);

// menu navigation with the buttons on screens that are normally touched (title, options, Custom Night, extras):
// the arrows move a highlight between the objects the game reacts to, Cross taps it, Circle taps a "Back" item
int nav_update(unsigned pressed, int *tapx, int *tapy); // returns 1 when a tap should be sent at (tapx, tapy) in screen coordinates
void nav_hide(void);                                     // a real touch hides the highlight
void nav_place(void);                                   // puts the game's own arrow cursor next to the selected item (called before drawing)
