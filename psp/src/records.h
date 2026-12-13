#pragma once
/* Record writes stage changes in memory. The session commits all changed
   records to one PSP savedata entry at each checkpoint. */
void records_read(unsigned high[2]);
int records_write(const unsigned high[2]);

/* Highest selectable stage (1..40) for Adventure [0] and Time Attack [1].
   Replaying a stage cannot reduce progress. Returns 0 on invalid input. */
void progress_read(unsigned unlocked[2]);
int progress_write(const unsigned unlocked[2]);
void dc_progress_read(unsigned unlocked[2]);
int dc_progress_write(const unsigned unlocked[2]);

/* One HUD choice shared by the original and expanded modes. */
int hud_style_read(void);
int hud_style_write(int modern);

/* FFT3 language order. Missing data (-1) is distinct from English (0). */
enum { LANGUAGE_COUNT=8 };
int language_read(void);
int language_write(int id);

/* Local achievement progress, separate from replayable stages and leaderboards. */
typedef struct { unsigned ticks,sharks,stars,mask; } Awards;
void awards_read(Awards *a);
int awards_write(const Awards *a);
