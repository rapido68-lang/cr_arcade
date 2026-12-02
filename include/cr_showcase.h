/* cr_showcase.h -- what the demonstration game shows in the extra mode: short
 * scripts in which the machine, playing itself, picks up powerups and traps.
 * Port only; the classic demonstration is the original's. */
#ifndef CR_SHOWCASE_H
#define CR_SHOWCASE_H

#include "cr_machine.h"

/* Nonzero while a script is running the demonstration game. */
int  cr_showcase_on(const cr_machine *m);
/* A demonstration game begins: take the script in m->show.forced, if any, or
 * one at random that has not been shown in this round. */
void cr_showcase_begin(cr_machine *m);
void cr_showcase_stop(cr_machine *m);
/* Once per frame of play, before the directions are chosen. */
void cr_showcase_frame(cr_machine *m);
/* The script has finished: time for the demonstration player to be caught. */
int  cr_showcase_over(const cr_machine *m);
/* What the thing being shown is for, or NULL. */
const char *cr_showcase_caption(const cr_machine *m);

/* The scripts, numbered from 1. cr_showcase_kind gives the powerup of a step,
 * or 0 past the last one. */
int  cr_showcase_count(void);
int  cr_showcase_kind(int script, int step);

#endif
