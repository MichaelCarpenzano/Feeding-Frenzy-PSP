#include "game.h"
#include "menu_input.h"
#include "render.h"
#include "sound.h"
#include "session.h"
#include "savedata.h"
#include <pspkernel.h>
#include <pspctrl.h>
#include <pspdebug.h>
#include <pspdisplay.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

PSP_MODULE_INFO("Feeding Frenzy",0,0,66);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(1024);

static volatile int quit;
static int on_exit(int code,int arg,void *ctx){
    (void)code;(void)arg;(void)ctx;
    quit=1;return 0;
}
static int callbacks(SceSize size,void *arg){
    (void)size;(void)arg;
    int cb=sceKernelCreateCallback("exit",on_exit,NULL);
    if(cb>=0)sceKernelRegisterExitCallback(cb);
    sceKernelSleepThreadCB();
    return 0;
}
static unsigned presses(unsigned button){
    unsigned r=0;
    if(button&PSP_CTRL_CROSS)r|=ACCEPT;
    if(button&PSP_CTRL_CIRCLE)r|=BACK;
    if(button&PSP_CTRL_START)r|=START;
    if(button&PSP_CTRL_TRIANGLE)r|=GUIDE;
    if(button&PSP_CTRL_SELECT)r|=VIEW;
    if(button&PSP_CTRL_LTRIGGER)r|=DASH;
    if(button&PSP_CTRL_UP)r|=UP;
    if(button&PSP_CTRL_DOWN)r|=CHANGE;
    if(button&PSP_CTRL_LEFT)r|=PREV;
    if(button&PSP_CTRL_RIGHT)r|=NEXT;
    if(button&(PSP_CTRL_SQUARE|PSP_CTRL_RTRIGGER))r|=SPECIAL;
    return r;
}
static void enter_game_folder(int argc,char **argv){
    if(argc<1 || !argv || !argv[0])return;
    char path[512];
    if(strlen(argv[0])>=sizeof path)return;
    strcpy(path,argv[0]);
    char *slash=strrchr(path,'/');
    if(slash){*slash=0;chdir(path);}
}

#ifdef FF_SMOKE
#include "smoke.h"
#endif

int main(int argc,char **argv){
    enter_game_folder(argc,argv);
    int th=sceKernelCreateThread("exit_thread",callbacks,0x11,4096,0,NULL);
    if(th>=0)sceKernelStartThread(th,0,NULL);
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    if(!levels_load("levels.bin") || !render_init()){
        pspDebugScreenInit();
        pspDebugScreenPrintf("Feeding Frenzy\n\nCannot load levels or artwork.\nCopy the complete game folder.\n\nPress Circle to close.");
        while(!quit){
            SceCtrlData input={0};sceCtrlPeekBufferPositive(&input,1);
            if(input.Buttons&PSP_CTRL_CIRCLE)break;
            sceDisplayWaitVblankStart();
        }
        sceKernelExitGame();return 1;
    }
    int audio=sound_init("sound.bin");
    unsigned best[2],last=0;
    MenuInput input={0};
    int save_error=!savedata_open();
    static Game game;
    game_init(&game,sceKernelGetSystemTimeLow());
    game.directorsCutInstalled=dlc_load(DC_PATH);
    static Profile profile;
    session_load(&game,&profile,best);
    presentation_start(&game);
    sound_options(!game.muteMusic,!game.muteEffects);
    /* Fixed 30 Hz updates, display-synchronized input and interpolated motion.
       Integer microseconds multiplied by HZ avoid accumulating rounding error. */
    unsigned prev=sceKernelGetSystemTimeLow(),acc=0;
    while(!quit){
        SceCtrlData raw={0};sceCtrlPeekBufferPositive(&raw,1);
        unsigned b=raw.Buttons;
        input.pending|=presses(b&~last);last=b;
        unsigned held=presses(b);
        int dx=!!(b&PSP_CTRL_RIGHT)-!!(b&PSP_CTRL_LEFT);
        int dy=!!(b&PSP_CTRL_DOWN)-!!(b&PSP_CTRL_UP);
        Pad pad=pad_decode(raw.Lx,raw.Ly,dx,dy,0);
        unsigned now=sceKernelGetSystemTimeLow(),delta=now-prev;prev=now;
        if(delta>100000)delta=100000;
        acc+=delta*HZ;
        while(acc>=1000000){
            acc-=1000000;
            pad.press=take_presses(&input,game.scene,held);
#ifdef FF_SMOKE
            smoke_input(&game,&pad,audio,best,save_error);
#endif
            Scene before=game.scene;
            int music=game.muteMusic,effects=game.muteEffects;
            game_step(&game,pad);
            if(before==CLEARED && game.scene==CLEARED && game.menuTicks>0 && !game.newAwards){
                int cue=results_sound(&game);
                if(cue>=0)sound_effect(cue);
            }
            if(game.muteMusic!=music || game.muteEffects!=effects)
                sound_options(!game.muteMusic,!game.muteEffects);
            if(before!=game.scene){
                Scene where=game.scene;
                int paused=where==PAUSE||(where==CONTROLS&&game.returnScene==PAUSE);
                int inWater=where==PLAY||where==FLEE||where==MERMAID||where==CLEARING||paused;
                sound_music(inWater?game.level->track:where==AQUARIUM?MUSIC_TRACK3:MUSIC_MENU);
                sound_pause(paused);
                save_error=!save_transition(&game,before,best) || !savedata_request();
            }
            for(int i=0;i<SND_COUNT;i++)if(game.sounds&(1u<<i))sound_effect(i);
        }
        if(quit)break;
        if(!savedata_tick())save_error=1;
        render_frame(&game,acc/1000000.f,best,save_error,!audio);
#ifdef FF_SMOKE
        smoke_present();
#endif
    }
    if(game.scene==OPTIONS)save_options(&game);
    if(game.awards.ticks||game.awards.mask)awards_write(&game.awards);
    savedata_flush();
    sound_shutdown();
    render_end();
    sceKernelExitGame();
    return 0;
}
