#pragma once
#include "game.h"

int render_init(void);
void presentation_start(Game *g);
int results_sound(const Game *g);
void render_frame(const Game *g, float fraction, const unsigned best[2], int save_error, int silent);
void render_end(void);
