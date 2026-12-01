/*
 * dmap.h - Dijkstra maps: every cell holds its distance to the nearest
 * goal, in tenths of a step. Anything that wants to reach a goal steps to
 * the neighbour with the lowest number, like water running downhill.
 */
#ifndef DMAP_H
#define DMAP_H

#include "map.h"

#define DINF 30000
#define STEP 10

typedef int16_t DMap[MH][MW];

extern int dmap_expanded;   /* cells taken off the queue, for the panel */

void dmap_clear(DMap d);
/* Spread outward from every cell set to 0. known_only limits the spread
   to cells the player has seen. */
void dmap_bfs(DMap d, const Map *m, int known_only);
/* Settle a map whose values were set by hand: sweep the grid, lowering
   any cell to its lowest neighbour plus a step, until nothing changes.
   Returns the number of sweeps. */
int dmap_relax(DMap d, const Map *m);

#endif
