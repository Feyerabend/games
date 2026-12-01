/*
 * game.h - the player, the monsters, items, turns and levels.
 */
#ifndef GAME_H
#define GAME_H

#include "map.h"
#include "fov.h"
#include "dmap.h"

#define MAXDEPTH 8
#define MAXMON 48
#define MAXITEM 32

enum { ST_TITLE, ST_PLAY, ST_DEAD, ST_WON };
enum { M_RAT, M_BAT, M_SPIDER, M_GOBLIN, M_TROLL, M_WARDEN, M_N };
enum { F_ERRATIC = 1, F_FLEES = 2, F_REGEN = 4 };
enum { I_GOLD, I_DRAUGHT, I_OIL, I_PICK, I_STONE };
enum { K_N, K_NE, K_E, K_SE, K_S, K_SW, K_W, K_NW, K_WAIT, K_DOWN, K_UP, K_QUAFF, K_EXPLORE, K_START };
enum { DBG_REVEAL = 1, DBG_FOV = 2, DBG_TOWARD = 4, DBG_FLEE = 8, DBG_EXPLORE = 16, DBG_REGIONS = 32 };
enum { S_EXAMINED, S_VISIBLE, S_EXPANDED, S_PASSES, S_AWAKE, S_MONSTERS, S_TURN, S_RADIUS, S_N };

/* Colours, by index into the page's palette. */
enum {
    C_BLACK, C_MEM, C_FLOOR, C_WHITE, C_YELLOW, C_RED, C_GREEN, C_BLUE, C_CYAN,
    C_MAGENTA, C_ORANGE, C_BROWN, C_WALL, C_MEMWALL, C_DIM, C_N
};
#define C_HEAT 16     /* 16 steps, near to far */
#define C_REGION 32   /* 16 hues for the generator layer */
#define C_TOUCHED 48  /* examined by shadowcasting */
#define C_LIT 49      /* visible */

typedef struct {
    char glyph;
    uint8_t col;
    const char *name;
    int hp, hit, dmin, dmax, speed, depth, xp, flags;
} MonType;

typedef struct { int type, x, y, hp, energy, awake, fleeing, alive; } Mon;
typedef struct { int type, x, y, n, taken; } Item;

typedef struct {
    Map map;
    Mon mon[MAXMON];
    Item item[MAXITEM];
    int nitem, made;
} Level;

typedef struct {
    uint32_t seed;
    Rng rng;              /* combat and wandering; levels have their own */
    int state, depth;
    Level lv[MAXDEPTH + 1];

    int px, py, hp, maxhp, lvl, xp, gold, draughts, oil, pick, stone, turn;
    char msg[256];
    int msglen;
    const char *killer;

    Fov fov;
    DMap toward, flee, explore;

    int debug, preview;   /* preview: generation stage shown, or -1 */
    Map pmap;
    int stat[S_N];
} Game;

extern Game g;
extern const MonType MT[M_N];

void game_init(uint32_t seed);
void game_key(int key);
int game_preview(int stage);      /* returns the number of stages */
int game_level_kind(int depth);
Level *cur(void);
int lamp_radius(void);
int xp_needed(int lvl);
void compute_explore(void);
Mon *mon_at(Level *L, int x, int y);
Item *item_at(Level *L, int x, int y);

#endif
