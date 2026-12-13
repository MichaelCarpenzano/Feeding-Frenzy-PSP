#ifndef FF_SOUND_H
#define FF_SOUND_H

/* FS04 stores music first, then effects, in the order below. The four
   campaign IDs match track1.wav through track4.wav in the stage data. */
enum { MUSIC_MENU = 0, MUSIC_TRACK1, MUSIC_TRACK2, MUSIC_TRACK3, MUSIC_TRACK4, MUSIC_COUNT };
enum { MUSIC_POND = MUSIC_TRACK1, MUSIC_BONUS = MUSIC_TRACK2 };
enum {
    SND_BITE, SND_DASH, SND_GROW, SND_EATEN, SND_CLEAR,
    SND_OYSTER, SND_PEARL, SND_LIFE, SND_STAR, SND_POISON, SND_MINE, SND_SUCTION,
    SND_MERMAID, SND_HOVER, SND_CLICK, SND_INTRO, SND_CHOMP, SND_STUN,
    SND_SCHOOL, SND_PUFFER, SND_WARNING, SND_GAMEOVER, SND_SPAWN,
    SND_SPEED, SND_SPEED_END, SND_FURY, SND_FURY_END, SND_STUN_BUBBLE,
    SND_FRENZY, SND_DOUBLE_FRENZY, SND_CHIME,
    SND_COUNT,
    /* The original globalsounds and gameplaysounds tables share these sources. */
    SND_OUTRO = SND_INTRO, SND_TIMER = SND_CLICK
};

/* Pass the path to sound.bin. Failure leaves other calls safe and silent. */
int sound_init(const char *path);
void sound_music(int track);
void sound_effect(int event);
void sound_options(int music, int effects);
void sound_pause(int paused);
void sound_shutdown(void);

#endif
