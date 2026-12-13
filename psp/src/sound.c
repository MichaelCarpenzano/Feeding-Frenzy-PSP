#include "sound.h"
#include "mixer.h"
#include <pspkernel.h>
#include <pspaudio.h>
#include <stdint.h>

static int ready;
enum { OUTPUT_FRAMES = 512 };
static int16_t pcm[2][2*OUTPUT_FRAMES] __attribute__((aligned(64)));
static int channel, worker, stopping;

static int play_thread(SceSize bytes, void *args)
{
    (void)bytes;
    (void)args;
    unsigned index = 0;
    while (!__atomic_load_n(&stopping, __ATOMIC_ACQUIRE)) {
        mixer_fill(pcm[index], OUTPUT_FRAMES);
        if (sceAudioOutputBlocking(channel, PSP_AUDIO_VOLUME_MAX, pcm[index]) < 0)
            sceKernelDelayThread(10000);
        index ^= 1;
    }
    return 0;
}

int sound_init(const char *path)
{
    if (ready) return 1;
    if (!mixer_load(path)) return 0;
    __atomic_store_n(&stopping, 0, __ATOMIC_RELEASE);
    channel = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, OUTPUT_FRAMES, PSP_AUDIO_FORMAT_STEREO);
    if (channel < 0) return 0;
    worker = sceKernelCreateThread("ff_mixer", play_thread, 0x12, 0x4000, THREAD_ATTR_USER, NULL);
    if (worker < 0 || sceKernelStartThread(worker, 0, NULL) < 0) {
        if (worker >= 0) sceKernelDeleteThread(worker);
        sceAudioChRelease(channel);
        return 0;
    }
    ready = 1;
    return 1;
}

void sound_shutdown(void)
{
    if (!ready) return;
    ready = 0;
    __atomic_store_n(&stopping, 1, __ATOMIC_RELEASE);
    sceKernelWaitThreadEnd(worker, NULL);
    sceKernelDeleteThread(worker);
    sceAudioChRelease(channel);
}
