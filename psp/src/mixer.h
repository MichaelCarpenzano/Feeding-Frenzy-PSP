#pragma once

/* Load before starting the audio thread. Only that thread calls mixer_fill. */
int mixer_load(const char *path);
void mixer_fill(void *interleaved_stereo, unsigned frames);
