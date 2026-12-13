/* Exercise the actual packaged clips through the PSP mixer on the host. */
#include "mixer.h"
#include "sound.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static uint32_t digest(unsigned seconds)
{
    int16_t pcm[2 * 441];
    unsigned signal = 0;
    uint32_t hash = 2166136261u;
    for (unsigned n = 0; n < 100 * seconds; n++) {
        mixer_fill(pcm, 441);
        for (int i = 0; i < 441; ++i) {
            assert(pcm[2*i] == pcm[2*i+1]);
            signal += pcm[2*i] != 0;
            hash = (hash ^ (uint16_t)pcm[2*i]) * 16777619u;
        }
    }
    assert(signal > 0);
    return hash;
}

static void check_silence(void)
{
    int16_t pcm[1024];
    mixer_fill(pcm,512);
    for (int i=0; i<1024; ++i) assert(!pcm[i]);
}

static void check_ambience(const char *path)
{
    uint32_t water = 0, later = 0;
    for (int i=MUSIC_TRACK1; i<MUSIC_COUNT; ++i) {
        assert(mixer_load(path));
        sound_options(0,1);
        check_silence(); /* No water on the title screen. */
        sound_music(i);
        uint32_t initial = digest(2); /* Just the main loop before first delay. */
        if (i == MUSIC_TRACK1) water = initial;
        else assert(water == initial);
        if (i == MUSIC_TRACK2) {
            sound_pause(1);
            check_silence();
            sound_pause(0);
        }
        uint32_t mixed = digest(15); /* Cross loop boundaries and all three delays. */
        if (i == MUSIC_TRACK1) later = mixed;
        else assert(mixed == later);
        sound_music(MUSIC_MENU);
        digest(1); /* Fade out. */
        check_silence();
        sound_music(i);
        assert(digest(2) == water);
        sound_options(0,0);
        check_silence();
        sound_options(0,1);
        assert(digest(2) == water);
    }
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "dist/FeedingFrenzy/sound.bin";
    assert(MUSIC_MENU == 0 && MUSIC_TRACK1 == 1 && MUSIC_TRACK2 == 2);
    assert(MUSIC_TRACK3 == 3 && MUSIC_TRACK4 == 4 && MUSIC_COUNT == 5);
    assert(!mixer_load(NULL));
    check_ambience(path);
    uint32_t music[MUSIC_COUNT];
    for (int i = 0; i < MUSIC_COUNT; ++i) {
        /* Start from silence so a prior track's fade cannot affect uniqueness. */
        assert(mixer_load(path));
        sound_music(i);
        music[i] = digest(2);
        for (int j = 0; j < i; ++j) assert(music[i] != music[j]);
        digest(75); /* Past the end of each original track, including its loop. */
        digest(1);
    }
    sound_music(MUSIC_MENU);
    assert(digest(2) != music[MUSIC_MENU]); /* Track 4 fades out over the intro. */
    assert(mixer_load(path));
    sound_pause(1);
    int16_t silence[1024];
    mixer_fill(silence, 512);
    for (int i = 0; i < 1024; ++i) assert(silence[i] == 0);
    sound_effect(SND_STAR);
    sound_pause(0);
    sound_music(-1);
    sound_music(MUSIC_COUNT);
    sound_effect(-1);
    sound_effect(SND_COUNT);
    assert(digest(2) == music[MUSIC_MENU]);
    uint32_t effects[SND_COUNT];
    for (int i = 0; i < SND_COUNT; ++i) {
        assert(mixer_load(path));
        sound_options(0,1);
        sound_effect(i);
        effects[i] = digest(2);
        assert(effects[i] != music[MUSIC_MENU]);
        for (int j = 0; j < i; ++j) assert(effects[i] != effects[j]);
    }
    uint32_t bites[4];
    for (int i=0; i<5; ++i) {
        sound_effect(SND_BITE);
        uint32_t h=digest(2);
        if(i==4) assert(h==bites[0]);
        else {
            for(int j=0;j<i;j++)assert(h!=bites[j]);
            bites[i]=h;
        }
    }
    assert(bites[0]==effects[SND_BITE]);
    assert(SND_OUTRO==SND_INTRO && SND_TIMER==SND_CLICK);
    sound_effect(SND_MERMAID);
    digest(1);
    sound_options(0,0);
    sound_effect(SND_CLICK);
    mixer_fill(silence,512);
    for (int i=0;i<1024;i++)assert(!silence[i]);
    sound_options(0,1);
    mixer_fill(silence,512);
    for (int i=0;i<1024;i++)assert(!silence[i]);
    assert(mixer_load(path));
    sound_options(1,0);
    sound_effect(SND_CLICK);
    assert(digest(2)==music[MUSIC_MENU]);
    printf("PASS: %d tracks, underwater ambience, loops, transitions, pause, separate mutes, %d effects and stereo output\n",
           MUSIC_COUNT, SND_COUNT+3);
    return 0;
}
