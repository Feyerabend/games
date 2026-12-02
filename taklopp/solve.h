/*
 * solve.h - proving a street can be finished, by searching through the
 * game's own physics for a way from the start to the goal.
 */
#ifndef SOLVE_H
#define SOLVE_H

#include <stdint.h>

#define MACRO      5          /* frames each choice of keys is held */
#define MAXPATH    4096
#define MAXNODE    200000

typedef struct {
    int found;
    int nodes;                /* states looked at */
    int frames;               /* length of the way found */
    int npath;
    uint8_t keys[MAXPATH];    /* one choice per MACRO frames */
    int16_t px[MAXPATH], py[MAXPATH];   /* where the box was after each */
} Solution;

extern Solution SOL;

/* Search the current level L. Cats and pigeons are left out: they can be
   jumped or stomped. Returns 1 if the goal can be reached. */
int solve(void);

#endif
