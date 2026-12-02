/*
 * game.h - Snöborg: a snowball fight between two forts, on the board of
 * board.h. The picture memory is the game's world: the snow, the walls and
 * the craters exist only as bits in it.
 */
#ifndef GAME_H
#define GAME_H
#include "board.h"

#define GROUND 216             /* the frozen ground: never dug */
#define SNOWTOP 208            /* the loose snow on it, 8 lines */
#define FEET 207
#define PTOP (FEET - 15)
#define NBALL 8
#define NSNOW 120              /* falling flakes, at most */
#define NDEBRIS 24
#define NFLAKE (NSNOW + NDEBRIS)
#define CMAX 72                /* ticks to full power */
#define FIRST_TO 3

enum { ST_TITLE, ST_PLAY, ST_ROUND, ST_OVER };
enum { F_ATEND = 1, F_HEAVY = 2 };
enum { IN_L = 1, IN_R = 2, IN_D = 4, IN_F = 8 };
enum { SFX_THROW = 1, SFX_SPLAT = 2, SFX_HIT = 4, SFX_BALL = 8, SFX_WON = 16, SFX_LOST = 32, SFX_HURT = 64 };
enum { IMG_STAND, IMG_THROW, IMG_CROUCH, IMG_HIT, NIMG };

typedef struct {
    int x, face, ai;
    int crouch, stun, ammo, charge, cool, scoop, scoopk, hits, throwt;
    int img, dx, dimg, drawn, dirty;
    int target, hold, dodge, wander;
} Player;

typedef struct {
    int32_t fx, fy, vx, vy;    /* 1/256 pixel */
    int on, owner, age, dx, dy, drawn;
} Ball;

typedef struct {
    int16_t x, y;
    uint8_t on, drawn, wait, debris;
} Flake;

typedef struct {
    int state, round, flags, input, timer;
    int score, wind, windt;
    uint32_t rng, ticks, tick_hist;
    uint8_t ticklog[64];       /* game ticks in each of the last 64 frames */
    int tickpos;
    Player p[2];
    Ball b[NBALL];
    Flake f[NFLAKE];
    char text[ROWB];           /* the score strip as drawn */
    int bar[2];                /* charge bars as drawn, in bytes */
    int sfx;
} Game;

extern Game G;

void game_init(uint32_t seed);
void game_start(void);
int  game_frame(void);         /* run until the beam finishes a frame; sound bits */
int  game_rom_bytes(void);
int  nflakes(void);
const uint8_t *player_img(int who, int img);

#endif
