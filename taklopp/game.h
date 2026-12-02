/*
 * game.h - a street to cross: buttons, cats, pigeons, checkpoints, the
 * camera, and the frame-by-frame clock.
 */
#ifndef GAME_H
#define GAME_H

#include <stdint.h>
#include "player.h"
#include "level.h"

#define HZ      60
#define SCR_W   320
#define SCR_H   180
#define NENEMY  64
#define NPART   160

enum { ST_INTRO, ST_PLAY, ST_DEAD, ST_CLEAR };
enum { EN_CAT, EN_PIGEON };
/* sounds since the page last asked */
enum { SFX_JUMP = 1, SFX_LAND = 2, SFX_BUTTON = 4, SFX_STOMP = 8, SFX_DIE = 16, SFX_CHECK = 32, SFX_CLEAR = 64, SFX_SKID = 128, SFX_BONK = 256 };

typedef struct {
    int kind, alive, squash;
    int32_t x, y;            /* subpixels: centre of the feet (cat), centre (pigeon) */
    int32_t vx;
    int x0, range, y0, phase;
} Enemy;

typedef struct { int32_t x, y, vx, vy; int life, max, col; } Part;

typedef struct {
    int state, timer;
    uint32_t frame;          /* frames since the game began */
    uint32_t level_frames;   /* frames of play on this street */
    float acc, alpha;
    int paused, ticks_frame, step_once;
    int input, prev_input;

    Body p, pp;
    int anim, anim_t;

    int32_t cam_x, cam_y;    /* subpixels */
    int32_t pcam_x, pcam_y;
    int32_t lead;            /* the camera looks ahead of the runner */

    int ne;
    Enemy e[NENEMY];
    uint8_t got[MAXTHING];
    int buttons;
    int check_x, check_y, check_i;
    int deaths, stomps;
    uint32_t best;           /* best frames for this street, from the page */
    int new_best;

    int demo;                /* playing the solver's keys */
    int sfx;
    int np;
    Part part[NPART];
    uint32_t rng;
    char msg[48];
    int msg_t;
} Game;

extern Game G;

void game_level(int number);   /* make and start street `number` */
void game_restart(void);       /* the same street from its start */
void game_step(float dt);
void game_tick(void);
void game_demo(int on);

#endif
