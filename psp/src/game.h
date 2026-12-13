#pragma once
#include "levels.h"
#include "profile.h"
#include "records.h"

enum { HZ=30, WIDTH=800, HEIGHT=600, VIEW_H=373, HUD_H=48, MAX_FISH=100, MAX_STARS=10, POPUPS=10, MAX_CHARGE=144 };
typedef enum { TITLE, SELECT_STAGE, MAP, INTRO, OPTIONS, SCORES, ACHIEVEMENTS, CREDITS, ENTRY, SAVER, PLAY, PAUSE, FLEE, MERMAID, CLEARING, CLEARED, DONE, LOST, SPLASH, CONTROLS, AQUARIUM } Scene;
enum { OPT_SOUND, OPT_MUSIC, OPT_HELP, OPT_HUD, OPT_LANGUAGE, OPT_DONE, OPT_COUNT };
enum { ACCEPT=1, BACK=2, START=4, CHANGE=8, DASH=16, SPECIAL=32, PREV=64, NEXT=128, UP=256, GUIDE=512, VIEW=1024 };
typedef struct { float x,y; unsigned press; } Pad;
enum { CLOSED, OPENING, OPEN, CLOSING, EMPTY_SHELL };
enum { NO_PRIZE, PEARL, BLACK_PEARL, EXTRA_LIFE };
typedef struct {
    float x,y,oldx,oldy,vx,vy;
    int facing;
} Body;
typedef struct {
    Body pos;
    int active,group,age,wave,tail,inflated,pearl,cooldown,dazed;
    int shellPhase,timer,turn,swimFacing;
    float cruise,drift;
} Fish;
typedef struct { float x,y; int points,ticks; } Popup;
/* Up to four overlapping bites at the fastest finish frame, plus a predator. */
enum { CHOMPS=5 };
typedef struct { float x,y,drift; int tick,frame; } Chomp;
typedef struct {
    Scene scene, pausedFrom;
    Scene returnScene;
    /* Set by the pack loader only after validating the optional campaign.
       This is installation state, never a profile or save preference. */
    int directorsCutInstalled,expanded;
    Profile *otherProfile;
    unsigned otherUnlocked[2];
    int page,language,languages,languageChosen,creditPages,turn,levelUpTick,frenzyTick,frenzyMult;
    float levelUpX,levelUpY;
    int menu,mapFrom,mapTicks,menuTicks,option,choice,muteMusic,muteEffects,hideHelp,sensitivity;
    int modernHud,hudAvailable;
    int deaths,stars,pearls,bite,bonusPoints,nextLife,banked,failed,continues;
    Profile *profile;
    Awards awards;
    unsigned newAwards;
    int awardPage;
    int scorePage,foodBank,foodCaught,cursor,saver;
    int dropAge[MAX_STARS];
    char playerName[PROFILE_NAME];
    int mermaidTime,dropTimer,clearTimer,mermaidActive;
    Body mermaid,drop[MAX_STARS];
    float mermaidSpeed,dropMax[MAX_STARS];
    const Stage *level;
    int timed,stage,ticks,tipTicks,lives,score,food,tier,caught;
    int entering,timeLeft,invuln,dying,dash,wait,chain,mult,streak,grow;
    int special,charge,boost,confused,stun,frozen,fury,doubleScore,shield;
    int selected,noticeTicks;
    unsigned unlocked[2],seed,sounds;
    uint64_t tipSeen;
    float camera,oldcam,camX,oldX;
    const char *notice;
    Body player;
    Fish fish[MAX_FISH];
    Fish meal[5];
    int claim[5];
    int pending,biteWait;
    Chomp chomps[CHOMPS];
    unsigned chompCount,chompSeed;
    Popup pops[POPUPS];
    int spawn[GROUPS],taken[GROUPS],waves[GROUPS],popup;
} Game;
/* Keep the preference when moving saves between the two artwork editions. */
static inline int modern_hud(const Game *g){return g->hudAvailable && g->modernHud;}
static inline int choose_language_on_start(const Game *g){return g->languages>1 && !g->languageChosen;}
static inline int stage_count(const Game *g){return g->expanded?DC_STAGES:STAGES;}
static inline int stage_mode(const Game *g){
    return g->expanded?stage_meta(g->stage)->mode:DC_GROWTH;
}
static inline int ticket_count(const Game *g){
    int n=0;
    if(stage_mode(g)==DC_TICKETS)
        for(int i=0;i<g->level->count;i++)
            if(g->level->groups[i].kind==POWERUP&&g->level->groups[i].sprite==SPR_LIFE)n+=g->taken[i];
    return n;
}
static inline int ability_kind(const Game *g){
    return g->expanded?stage_meta(g->stage)->ability:(g->stage>=9?DC_PULL:DC_NONE);
}

void game_init(Game *g,unsigned seed);
void game_step(Game *g,Pad pad);
Pad pad_decode(int lx,int ly,int right,int down,unsigned press);
float scale_of_player(const Game *g);
int oyster_frame(const Fish *f);
int oyster_open(const Fish *f,const Group *a);
int prey_tier(const Stage *s,const Group *a);
int can_eat_group(const Game *g,const Group *a);
int edible(const Game *g,const Fish *f);
