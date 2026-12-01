/*
 * city.h - the map, the tools, and the monthly simulation.
 */
#ifndef CITY_H
#define CITY_H

#include "rng.h"

#define N 64            /* the map is N x N tiles */
#define MAXH 7          /* terrain height; 0 is water */
#define FAR_AWAY 0xFFFF /* no road route to jobs */

enum { K_GRASS, K_WATER, K_TREES, K_ROAD, K_LINE, K_RES, K_COM, K_IND, K_PARK, K_PLANT, K_N };
enum { T_BULLDOZE, T_ROAD, T_LINE, T_RES, T_COM, T_IND, T_PARK, T_PLANT, T_RAISE, T_LOWER, T_N };
enum { R_OK, R_MONEY, R_PLACE, R_TERRAIN };

typedef struct {
    uint8_t h;          /* terrain height */
    uint8_t kind;
    uint8_t level;      /* zones: 0 empty, 1..3 built up */
    uint8_t variant;    /* which look, fixed when built */
    uint8_t powered;
    uint8_t access;     /* a road within two tiles */
    uint16_t pop;       /* residents, or jobs */
    uint16_t traffic;   /* trips through this road tile a month */
    uint16_t commute;   /* road steps to the nearest jobs */
} Tile;

typedef struct {
    uint32_t seed;
    Rng rng;
    Tile t[N][N];
    float pol[N][N];    /* pollution, spreads by diffusion */
    float val[N][N];    /* land value */
    int money, year, month, speed, tax;
    float clock;        /* seconds into the current month */
    int pop, jobs_c, jobs_i, outside_jobs;
    float dr, dc, di;   /* demand, -1..1 */
    int power_cap, power_use, powered, unpowered;
    int bfs_cells, diffusion_cells, months;
    char msg[96];
    float msg_timer;
} City;

extern City C;

static inline int on_map(int x, int y) { return x >= 0 && y >= 0 && x < N && y < N; }
static inline int is_zone(int k) { return k == K_RES || k == K_COM || k == K_IND; }

void city_init(uint32_t seed);
int city_tool(int tool, int x, int y);
int tool_cost(int tool);
void city_step(float dt);
void city_month(void);
void city_say(const char *s);

#endif
