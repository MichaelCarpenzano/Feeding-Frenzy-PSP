#include "mixer.h"
#include "sound.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* FS04 stores 22,050 Hz mono IMA WAV blocks. A block begins with a
   signed predictor, step index and reserved byte, then 504 nibbles. */
enum { BLOCK_BYTES = 256, BLOCK_FRAMES = 505, BITE2 = MUSIC_COUNT + SND_COUNT,
       WATER_LOOP = BITE2 + 3, PAIRS = 3, CLIPS = WATER_LOOP + 1 + 2*PAIRS,
       RATE = 22050, MUTE_MUSIC = 1, MUTE_EFFECTS = 2 };
_Static_assert(SND_COUNT <= 32, "Game.sounds uses one bit per event");
typedef struct {
    const uint8_t *data;
    uint32_t frames;
} Clip;
typedef struct {
    const uint8_t *next;
    uint32_t remaining;
    int within, predictor, index;
} Voice;

static uint8_t bank[4608 * 1024];
static Clip clips[CLIPS];
static Voice voices[CLIPS]; /* music, then one retriggerable voice per source */
static int paused, requested_track;
static int mute, applied_mute, bite;
static int volume[MUSIC_COUNT];
static unsigned requests[SND_COUNT], seen[SND_COUNT];
static int previous, phase;
typedef struct { int clip, wait, gain; } Layer;
static Layer layers[PAIRS];
static uint32_t water_seed;
static int water_gain;

static const int steps[89] = {
    7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,
    34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,
    157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,
    724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,
    3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,
    15289,16818,18500,20350,22385,24623,27086,29794,32767
};
static const int adjustments[8] = { -1,-1,-1,-1,2,4,6,8 };

static int clamp16(int v)
{
    return v < -32768 ? -32768 : v > 32767 ? 32767 : v;
}

static void start(int id)
{
    voices[id].next = clips[id].data;
    voices[id].remaining = clips[id].frames;
    voices[id].within = 0;
}

static int sample(Voice *v)
{
    if (!v->remaining) return 0;
    if (v->within == 0) {
        v->predictor = (int16_t)(v->next[0] | (v->next[1] << 8));
        v->index = v->next[2]; /* validated while loading */
        v->next += 4;
    } else {
        int code = (v->within & 1) ? (*v->next & 15) : (*v->next++ >> 4);
        int step = steps[v->index];
        int delta = step >> 3;
        if (code & 1) delta += step >> 2;
        if (code & 2) delta += step >> 1;
        if (code & 4) delta += step;
        v->predictor = clamp16(v->predictor + (code & 8 ? -delta : delta));
        v->index += adjustments[code & 7];
        if (v->index < 0) v->index = 0;
        if (v->index > 88) v->index = 88;
    }
    if (++v->within == BLOCK_FRAMES) v->within = 0;
    --v->remaining;
    return v->predictor;
}

/* config/sound/ambience1.xml. Each pair uses random-not-last, which
   alternates after the first choice. Keep this RNG off the game thread. */
static unsigned water_random(void)
{
    water_seed = water_seed * 1664525u + 1013904223u;
    return water_seed;
}

static int water_delay(int i)
{
    static const int seconds[PAIRS][2] = {{2,4}, {3,6}, {2,7}};
    return seconds[i][0]*RATE + water_random() % ((seconds[i][1]-seconds[i][0])*RATE);
}

static int ambience(int active)
{
    enum { LOOP_GAIN = 3*RATE/2, LAYER_GAIN = RATE/10 };
    if (!water_gain) {
        if (!active) return 0;
        start(WATER_LOOP);
        for (int i=0; i<PAIRS; ++i) {
            int first = WATER_LOOP+1+2*i;
            voices[first].remaining = voices[first+1].remaining = 0;
            layers[i].clip = first + (water_random() >> 31);
            layers[i].wait = water_delay(i);
            layers[i].gain = 0;
        }
    }
    water_gain += active ? 3 : -5; /* 0.5 s in, 0.3 s out */
    if (water_gain < 0) water_gain = 0;
    if (water_gain > LOOP_GAIN) water_gain = LOOP_GAIN;
    if (!voices[WATER_LOOP].remaining) start(WATER_LOOP);
    int mix = sample(&voices[WATER_LOOP]) * water_gain / LOOP_GAIN;
    for (int i=0; i<PAIRS; ++i) {
        Layer *l = &layers[i];
        if (l->wait) { --l->wait; continue; }
        Voice *v = &voices[l->clip];
        if (!v->remaining) {
            if (!active) continue;
            start(l->clip);
        }
        if (active && l->gain < LAYER_GAIN) ++l->gain;
        if (!active && l->gain) --l->gain;
        if ((unsigned)l->gain > v->remaining) l->gain = v->remaining;
        mix += sample(v) * l->gain / LAYER_GAIN;
        if (!v->remaining || !l->gain) {
            int first = WATER_LOOP+1+2*i;
            l->clip = first + (l->clip == first);
            l->wait = water_delay(i);
            l->gain = 0;
        }
    }
    return mix;
}

/* Fade between tracks over 1024 input samples, about 46 ms. Only the
   requested track loops. Each new visit starts at the beginning. */
static int mix_sample(int track)
{
    int music = 0;
    for (int i = 0; i < MUSIC_COUNT; ++i) {
        if (track == i) {
            if (!volume[i] || !voices[i].remaining) start(i);
            if (volume[i] < 1024) ++volume[i];
        } else if (volume[i]) {
            --volume[i];
        }
        if (volume[i]) music += sample(&voices[i]) * volume[i];
    }
    /* Keep music advancing under mute, as with a zero category gain. */
    int mix = (applied_mute & MUTE_MUSIC) ? 0 : music * 5 / 1024;
    if (clips[WATER_LOOP].frames && !(applied_mute & MUTE_EFFECTS))
        mix += 2 * ambience(track != MUSIC_MENU);
    for (int i = MUSIC_COUNT; i < WATER_LOOP; ++i) {
        if (!voices[i].remaining) continue;
        /* Relative volumes from config/gameplaysounds.xml, in percent. */
        static const uint8_t gains[CLIPS] = {
            [MUSIC_COUNT + SND_BITE] = 70, [BITE2] = 80, [BITE2+1] = 90, [BITE2+2] = 90,
            [MUSIC_COUNT + SND_OYSTER] = 90, [MUSIC_COUNT + SND_SCHOOL] = 80,
            [MUSIC_COUNT + SND_FRENZY] = 95, [MUSIC_COUNT + SND_DOUBLE_FRENZY] = 95,
            [MUSIC_COUNT + SND_CHIME] = 60
        };
        int value = sample(&voices[i]) * 6;
        mix += gains[i] ? value * gains[i] / 100 : value;
    }
    return clamp16(mix / 8);
}

void mixer_fill(void *buffer, unsigned frames)
{
    int16_t *out = buffer;
    if (__atomic_load_n(&paused, __ATOMIC_RELAXED)) {
        memset(out, 0, frames * 2 * sizeof(*out));
        return;
    }
    int mask = __atomic_load_n(&mute, __ATOMIC_RELAXED);
    if (mask != applied_mute) {
        if (mask & MUTE_EFFECTS) {
            water_gain = 0;
            for (int i = MUSIC_COUNT; i < CLIPS; ++i) voices[i].remaining = 0;
        }
        previous = 0;
        applied_mute = mask;
    }
    /* The callback owns all decoder state. Multiple identical requests
       between callbacks coalesce into a single restart. */
    for (int i = 0; i < SND_COUNT; ++i) {
        unsigned serial = __atomic_load_n(&requests[i], __ATOMIC_RELAXED);
        if (seen[i] != serial) {
            seen[i] = serial;
            if (mask & MUTE_EFFECTS) continue;
            int clip = i + MUSIC_COUNT;
            if (i == SND_BITE) {
                if (bite) clip = BITE2 + bite - 1;
                bite = (bite + 1) % 4;
            }
            start(clip);
        }
    }
    int track = __atomic_load_n(&requested_track, __ATOMIC_RELAXED);
    /* Linear 2x interpolation into 44,100 Hz interleaved stereo. */
    for (unsigned i = 0; i < frames; ++i) {
        int value = previous;
        if (!phase) {
            previous = mix_sample(track);
            value = (value + previous) / 2;
        }
        phase ^= 1;
        *out++ = (int16_t)value;
        *out++ = (int16_t)value;
    }
}

static int read_section(FILE *file, int first, int stop, size_t *length)
{
    size_t begin = *length;
    for (int i = first; i < stop; ++i) {
        uint32_t frames; /* PSP is little-endian */
        if (fread(&frames, sizeof frames, 1, file) != 1 || !frames) return 0;
        uint32_t blocks = 1 + (frames - 1) / BLOCK_FRAMES;
        if (blocks > (sizeof bank - *length) / BLOCK_BYTES) return 0;
        clips[i].data = bank + *length;
        clips[i].frames = frames;
        *length += blocks * BLOCK_BYTES;
    }
    return fread(bank + begin, 1, *length - begin, file) == *length - begin;
}

static int read_bank(FILE *file)
{
    char tag[4];
    size_t length = 0;
    memset(clips, 0, sizeof clips);
    if (fread(tag, 1, 4, file) != 4 || memcmp(tag, "FS04", 4) ||
        !read_section(file, 0, WATER_LOOP, &length)) return 0;
    size_t got = fread(tag, 1, 4, file);
    if (got && (got != 4 || memcmp(tag, "AMBI", 4) ||
                !read_section(file, WATER_LOOP, CLIPS, &length))) return 0;
    if (fgetc(file) != EOF || ferror(file)) return 0;
    for (size_t pos = 0; pos < length; pos += BLOCK_BYTES)
        if (bank[pos + 2] > 88) return 0;
    return 1;
}

int mixer_load(const char *path)
{
    if (!path) return 0;
    FILE *file = fopen(path, "rb");
    if (!file) return 0;
    int ok = read_bank(file);
    fclose(file);
    if (!ok) return 0;
    memset(voices, 0, sizeof voices);
    memset(requests, 0, sizeof requests);
    memset(seen, 0, sizeof seen);
    previous = phase = paused = 0;
    mute = applied_mute = bite = 0;
    water_gain = 0;
    water_seed = 0x74209567u;
    memset(volume, 0, sizeof volume);
    requested_track = MUSIC_MENU;
    return 1;
}

void sound_music(int track)
{
    if ((unsigned)track < MUSIC_COUNT)
        __atomic_store_n(&requested_track, track, __ATOMIC_RELAXED);
}

void sound_effect(int event)
{
    if ((unsigned)event >= SND_COUNT ||
        (__atomic_load_n(&mute, __ATOMIC_RELAXED) & MUTE_EFFECTS) ||
        __atomic_load_n(&paused, __ATOMIC_RELAXED)) return;
    /* A single game thread publishes events to the audio thread. */
    unsigned serial = __atomic_load_n(&requests[event], __ATOMIC_RELAXED);
    __atomic_store_n(&requests[event], serial + 1, __ATOMIC_RELAXED);
}

void sound_options(int music, int effects)
{
    int mask = (music ? 0 : MUTE_MUSIC) | (effects ? 0 : MUTE_EFFECTS);
    __atomic_store_n(&mute, mask, __ATOMIC_RELAXED);
}

void sound_pause(int pause)
{
    __atomic_store_n(&paused, pause != 0, __ATOMIC_RELAXED);
}
