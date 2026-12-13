/* Exercise the front end through game_step and the same save hook as main.c.
   No graphics, platform headers or existing player saves are needed. */
#include "session.h"
#include "savedata.h"
#include "menu_input.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static Game g;
static Profile profile;
static unsigned best[2];
static const int minimum[]={0,500,1500,3000,4000,10000};

static void boot(int enhanced){
    game_init(&g,438);
    session_load(&g,&profile,best);
    g.scene=SPLASH;
    g.languages=enhanced?LANGUAGE_COUNT:1;
    if(!enhanced)g.language=g.languageChosen=0;
    g.creditPages=enhanced?7:1;
}
static void step(unsigned key,Scene expected){
    Scene before=g.scene;
    game_step(&g,(Pad){.press=key});
    assert(g.scene==expected);
    if(g.scene!=before)assert(save_transition(&g,before,best));
}
/* Browsing pages must not affect the next stage's random rolls, the current
   run, or any persistent player state. */
static void browse(unsigned key,Scene expected){
    Profile saved=profile;
    Awards awards=g.awards;
    unsigned seed=g.seed,chomp=g.chompSeed;
    int bank=g.foodBank,score=g.score,time=g.timeLeft;
    step(key,expected);
    assert(g.seed==seed && g.chompSeed==chomp);
    assert(g.foodBank==bank && g.score==score && g.timeLeft==time);
    assert(g.profile==&profile && !memcmp(&profile,&saved,sizeof saved));
    assert(!memcmp(&g.awards,&awards,sizeof awards));
}
static void guide(unsigned close){
    Scene origin=g.scene;
    int choice=g.choice,menu=g.menu,language=g.language;
    browse(GUIDE,CONTROLS);
    assert(g.returnScene==origin && !g.menuTicks);
    browse(VIEW,CONTROLS);
    browse(NEXT,CONTROLS);
    assert(g.menuTicks==2);
    browse(close,origin);
    assert(!g.menuTicks && g.choice==choice && g.menu==menu && g.language==language);
}

static void splash_and_credits(int enhanced){
    boot(enhanced);
    int last=g.languages-1;
    assert(choose_language_on_start(&g)==enhanced);
    browse(PREV,SPLASH);assert(g.language==last);
    browse(GUIDE,SPLASH);assert(g.language==last && !g.sounds);
    browse(NEXT,SPLASH);assert(!g.language);
    for(int i=0;i<=last;i++){
        assert(g.language==i);
        browse(CHANGE,SPLASH);
    }
    browse(UP,SPLASH);assert(g.language==last);
    assert(language_read()==-1);
    browse(enhanced?START:ACCEPT,TITLE);
    assert(language_read()==(enhanced?last:-1));
    assert(!g.menuTicks && g.language==last);
    browse(PREV,TITLE);assert(g.menu==6);
    guide(BACK);
    browse(ACCEPT,CREDITS);assert(!g.page && !g.menuTicks);
    browse(PREV,CREDITS);assert(g.page==g.creditPages-1);
    browse(NEXT,CREDITS);assert(!g.page);
    for(int i=1;i<g.creditPages;i++){
        browse(ACCEPT,CREDITS);assert(g.page==i);
    }
    browse(START,TITLE);assert(g.menu==6);
    browse(ACCEPT,CREDITS);assert(!g.page);
    browse(BACK,TITLE);
    assert(g.language==last);
}

static void language_settings(void){
    boot(1);
    assert(g.language==7 && !choose_language_on_start(&g));
    browse(PREV,SPLASH);browse(CHANGE,SPLASH);browse(GUIDE,SPLASH);
    assert(g.language==7 && !g.sounds);
    browse(ACCEPT,TITLE);
    browse(NEXT,TITLE);browse(NEXT,TITLE);browse(ACCEPT,OPTIONS);
    /* A legacy enhanced installation has languages but no Modern HUD. */
    browse(UP,OPTIONS);assert(g.option==OPT_DONE);
    browse(UP,OPTIONS);assert(g.option==OPT_LANGUAGE);
    browse(NEXT,OPTIONS);assert(!g.language);
    browse(UP,OPTIONS);assert(g.option==OPT_HELP);
    browse(CHANGE,OPTIONS);assert(g.option==OPT_LANGUAGE);
    browse(CHANGE,OPTIONS);assert(g.option==OPT_DONE);
    browse(ACCEPT,TITLE);
    boot(1);
    assert(g.language==0 && g.languageChosen && !choose_language_on_start(&g));
    browse(PREV,SPLASH);assert(!g.language);
    browse(START,TITLE);
    g.hudAvailable=1;
    g.menu=2;browse(ACCEPT,OPTIONS);
    browse(UP,OPTIONS);browse(UP,OPTIONS);
    assert(g.option==OPT_LANGUAGE);
    browse(UP,OPTIONS);assert(g.option==OPT_HUD);
    browse(CHANGE,OPTIONS);assert(g.option==OPT_LANGUAGE);
    browse(ACCEPT,OPTIONS);assert(g.language==1 && modern_hud(&g));
    assert(save_options(&g) && language_read()==1); /* Home in Options */
    browse(PREV,OPTIONS);browse(PREV,OPTIONS);assert(g.language==7);
    browse(BACK,TITLE);assert(language_read()==7);
    boot(0);
    browse(ACCEPT,TITLE);g.menu=2;browse(ACCEPT,OPTIONS);
    browse(UP,OPTIONS);browse(UP,OPTIONS);assert(g.option==OPT_HELP);
    browse(BACK,TITLE);assert(language_read()==7);
    boot(1);assert(g.language==7 && !choose_language_on_start(&g));
    puts("PASS: first launch, saved English, language cycling, Done, Back, Home and edition changes");
}

static void title_shortcuts(void){
    boot(1);
    browse(ACCEPT,TITLE);
    for(int i=0;i<7;i++){
        assert(g.menu==i);
        int timed=g.timed;
        guide(GUIDE);
        browse(VIEW,AQUARIUM);
        browse(BACK,TITLE);
        if(i==4){
            browse(ACCEPT,CONTROLS);
            assert(g.returnScene==TITLE && !g.menuTicks);
            browse(UP,CONTROLS);
            browse(START,TITLE);
            assert(!g.menuTicks);
        }
        assert(g.menu==i && g.timed==timed);
        browse(NEXT,TITLE);
    }
    assert(!g.menu && !g.timed);
}

static void stage_selector(void){
    MenuInput input={0};
    boot(1);
    g.unlocked[0]=40;
    input.pending=ACCEPT;
    browse(take_presses(&input,g.scene,ACCEPT),TITLE);
    for(int i=0;i<HZ;i++)browse(take_presses(&input,g.scene,ACCEPT),TITLE);
    browse(ACCEPT,SELECT_STAGE);
    /* A held direction from the title does not start a map repeat. */
    for(int i=0;i<HZ;i++)browse(take_presses(&input,g.scene,PREV),SELECT_STAGE);
    assert(g.selected==40);
    input.pending=PREV;
    for(int i=0;i<18;i++){
        browse(take_presses(&input,g.scene,PREV),SELECT_STAGE);
        assert(g.selected==(i<12?39:38));
    }
    browse(take_presses(&input,g.scene,PREV),SELECT_STAGE);
    assert(g.selected==37);
    for(int i=0;i<HZ;i++)browse(take_presses(&input,g.scene,0),SELECT_STAGE);
    assert(g.selected==37);
    /* Short taps can be released before the next simulation tick. */
    input.pending=NEXT;
    browse(take_presses(&input,g.scene,0),SELECT_STAGE);
    assert(g.selected==38);
    input.pending=PREV|NEXT;
    browse(take_presses(&input,g.scene,0),SELECT_STAGE);
    assert(g.selected==38);
    input.pending=NEXT|ACCEPT;
    browse(take_presses(&input,g.scene,NEXT|ACCEPT),SELECT_STAGE);
    assert(g.selected==39);
    input.pending=NEXT;
    for(int i=0;i<12;i++)browse(take_presses(&input,g.scene,NEXT),SELECT_STAGE);
    assert(g.selected==40);
    /* Confirm as repeat comes due. Don't wrap to stage 1 or press through. */
    input.pending=ACCEPT;
    browse(take_presses(&input,g.scene,NEXT|ACCEPT),MAP);
    assert(g.selected==40);
    for(int i=1;i<=HZ;i++)step(take_presses(&input,g.scene,NEXT|ACCEPT),i==HZ?INTRO:MAP);
    for(int i=0;i<HZ;i++)browse(take_presses(&input,g.scene,NEXT|ACCEPT),INTRO);
    assert(g.stage==40 && !g.choice);
    input.pending=DASH|SPECIAL;
    assert(take_presses(&input,PLAY,DASH|SPECIAL)==(DASH|SPECIAL));
    assert(!take_presses(&input,PLAY,DASH|SPECIAL));
}

static void aquarium(int food,int pages){
    g.foodBank=profile.foodBank=food;
    Scene origin=g.scene;
    int scores=g.scorePage,menu=g.menu,ticks=g.ticks;
    browse(VIEW,AQUARIUM);
    assert(g.returnScene==origin && !g.page && !g.menuTicks);
    browse(PREV,AQUARIUM);assert(g.page==pages-1);
    browse(NEXT,AQUARIUM);assert(!g.page);
    for(int i=0;i<pages;i++){
        assert(g.page==i);
        browse(0,AQUARIUM);
        assert(g.menuTicks>0);
        browse(ACCEPT,AQUARIUM);assert(!g.menuTicks && g.page==i);
        browse(CHANGE,AQUARIUM);
        if(pages>1)assert(!g.menuTicks);
    }
    assert(!g.page && g.ticks==ticks);
    browse(origin==TITLE?VIEW:START,origin);
    assert(!g.menuTicks && g.scorePage==scores && g.menu==menu);
}
static void gallery(void){
    boot(1);
    browse(ACCEPT,TITLE);
    aquarium(0,1);
    for(int i=1;i<6;i++){
        aquarium(minimum[i]-1,i);
        aquarium(minimum[i],i+1);
    }
    for(int i=0;i<3;i++)browse(NEXT,TITLE);
    browse(ACCEPT,SCORES);
    browse(NEXT,SCORES);assert(g.scorePage==1);
    aquarium(FOOD_MAX,6);
    browse(BACK,TITLE);
}

static void pause_and_controls(void){
    boot(1);
    assert(!g.directorsCutInstalled);
    g.directorsCutInstalled=1; /* Simulate a validated installation for this run. */
    browse(PREV,SPLASH);
    browse(ACCEPT,TITLE);
    browse(ACCEPT,MAP);
    for(int i=1;i<HZ;i++)browse(0,MAP);
    step(0,INTRO);
    assert(g.language==7 && g.languageChosen && g.languages==8 && g.creditPages==7);
    assert(g.directorsCutInstalled);
    browse(NEXT,INTRO);assert(g.choice==1);
    guide(START);
    browse(PREV,INTRO);
    step(ACCEPT,PLAY);
    step(0,PLAY);
    Awards staged;
    awards_read(&staged);
    assert(g.awards.ticks==1 && !staged.ticks);
    int ticks=g.ticks,entering=g.entering;
    browse(START,PAUSE);
    awards_read(&staged);
    assert(staged.ticks==1 && g.pausedFrom==PLAY);
    browse(CHANGE,PAUSE);assert(g.choice==1);
    guide(ACCEPT);
    awards_read(&staged);
    assert(g.pausedFrom==PLAY && !memcmp(&staged,&g.awards,sizeof staged));
    browse(BACK,PLAY);
    assert(g.ticks==ticks && g.entering==entering && !g.failed);
    Profile saved;
    unsigned progress[2],scores[2];
    profile_read(&saved);progress_read(progress);records_read(scores);
    assert(!saved.foodBank && progress[0]==1 && progress[1]==1);
    assert(!scores[0] && !scores[1]);
}

static void complete(int bank,int food,Scene expected){
    g.foodBank=profile.foodBank=bank;
    g.foodCaught=food;
    g.scene=CLEARING;g.clearTimer=1;g.menuTicks=90;
    step(0,expected);
    assert(!g.menuTicks);
    Profile staged;
    profile_read(&staged);
    assert(g.foodBank==(int)staged.foodBank && !memcmp(&staged,&profile,sizeof staged));
}
static void unlocks_and_finale(void){
    boot(1);
    for(int i=1;i<6;i++){
        complete(minimum[i]-1,1,SAVER);
        assert(g.saver==i && g.foodBank==minimum[i]);
        if(i==5){
            assert(award_notice(&g)==ACH_FANATIC);
            browse(VIEW,SAVER);assert(award_notice(&g)==ACH_FANATIC);
            browse(ACCEPT,SAVER);assert(award_notice(&g)<0);
        }
        browse(0,SAVER);
        browse(VIEW,AQUARIUM);assert(g.page==i && !g.menuTicks);
        browse(NEXT,AQUARIUM);assert(!g.page);
        browse(BACK,SAVER);assert(g.saver==i && !g.menuTicks);
        browse(0,SAVER);
        browse(ACCEPT,CLEARED);assert(!g.menuTicks);
        Profile saved;
        Awards earned;
        profile_read(&saved);awards_read(&earned);
        assert(saved.foodBank==(unsigned)minimum[i] && earned.mask==g.awards.mask);
    }
    g.timed=1;
    complete(499,1,CLEARED);
    assert(g.foodBank==499);
    g.timed=0;g.stage=STAGES;g.level=stage_at(STAGES);
    complete(500,1,CLEARED);
    assert(award_notice(&g)==ACH_ORVILLE);
    browse(ACCEPT,CLEARED);
    browse(0,CLEARED);
    browse(ACCEPT,DONE);assert(!g.menuTicks);
    browse(0,DONE);assert(g.menuTicks==1);
    browse(BACK,TITLE);
}

int main(void){
    assert(levels_load("dist/FeedingFrenzy/levels.bin"));
    records_reset();
    splash_and_credits(0);
    splash_and_credits(1);
    language_settings();
    title_shortcuts();
    stage_selector();
    gallery();
    pause_and_controls();
    records_reset();
    unlocks_and_finale();
    puts("PASS: splash, credits, controls, pause saves, aquarium thresholds, unlocks and finale");
}
