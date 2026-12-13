/* Host-side integration between the game state machine and staged save data. */
#include "session.h"
#include "savedata.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static Game g;
static Profile profile;
static unsigned best[2];

static void check_preferences(void){
    assert((unsigned)g.muteEffects==profile.muteEffects && (unsigned)g.muteMusic==profile.muteMusic);
    assert((unsigned)g.hideHelp==profile.hideHelp && g.sensitivity==1);
}
static void load_run(void){
    game_init(&g,438);
    session_load(&g,&profile,best);
    assert(g.profile==&profile && g.foodBank==(int)profile.foodBank);
    check_preferences();
}
static void press(unsigned key){
    Scene before=g.scene;
    game_step(&g,(Pad){.press=key});
    if(before!=g.scene)assert(save_transition(&g,before,best));
}
static void dismiss_awards(void){
    while(award_notice(&g)>=0){
        Scene scene=g.scene;
        int notice=award_notice(&g);
        press(ACCEPT);
        assert(g.scene==scene && !(g.newAwards&(1u<<notice)));
    }
}
static void stage_dialog(Scene phase){
    assert(g.scene==phase && g.choice==0);
    dismiss_awards();
    Game original=g;
    press(NEXT);assert(g.choice==1);
    press(NEXT);assert(g.choice==1);
    press(ACCEPT);assert(g.scene==TITLE);
    g=original;
    press(NEXT);assert(g.choice==1);
    press(PREV);assert(g.choice==0);
    press(PREV);assert(g.choice==0);
    press(ACCEPT);assert(g.scene==(phase==INTRO?PLAY:MAP));
}

static void open_saved_stage(void){
    int stage=g.unlocked[0];
    press(ACCEPT);
    if(stage>1){
        assert(g.scene==SELECT_STAGE && g.selected==stage);
        press(PREV);assert(g.selected==stage-1);
        press(NEXT);assert(g.selected==stage);
        press(ACCEPT);
    }
    assert(g.scene==MAP);
    for(int i=0;i<HZ;i++)press(0);
    assert(g.stage==stage);
    stage_dialog(INTRO);
    check_preferences();
    for(int i=0;i<2*HZ;i++)press(0);
    assert(g.scene==PLAY&&!g.entering);
    printf("PASS: opened saved stage %d, briefing buttons and gameplay\n",stage);
}

static void resume_tests(void){
    const Scene phases[]={PLAY,FLEE,MERMAID,CLEARING};
    const unsigned keys[]={START,BACK,START|ACCEPT,BACK|ACCEPT,START|GUIDE,BACK|GUIDE};
    Game original=g;
    for(int scene=0;scene<4;scene++)for(int button=0;button<2;button++)for(int k=0;k<6;k++){
        g=original;g.scene=phases[scene];
        press(START);
        for(int j=0;j<button;j++)press(CHANGE);
        assert(g.scene==PAUSE&&g.choice==button);
        press(GUIDE);assert(g.scene==CONTROLS && g.returnScene==PAUSE);
        press(ACCEPT);assert(g.scene==PAUSE && g.choice==button && g.pausedFrom==phases[scene]);
        press(keys[k]);
        assert(g.scene==phases[scene] && g.ticks==original.ticks &&
               g.continues==original.continues && !g.failed && g.score==original.score);
    }
    g=original;
    press(START);assert(g.scene==PAUSE&&g.choice==0);
    press(ACCEPT);assert(g.scene==PLAY&&g.ticks==original.ticks);
    puts("PASS: Controls and 48 Start/Back combinations preserve play, school exit, Mermaid and stage clear");
}

static void end_game(Scene phase,int timed,int failed,int score){
    g.scene=phase;g.timed=timed;g.failed=failed;g.score=score;
    press(START);press(UP);
    assert(g.scene==PAUSE&&g.choice==1);
    press(ACCEPT);
    assert(g.scene==LOST&&!g.continues);
    dismiss_awards();
}

static void title_options(void){
    assert(g.scene==TITLE && g.menu==0);
    press(CHANGE);press(CHANGE);press(ACCEPT);
    assert(g.scene==OPTIONS && g.option==0);
}

static void check_options(void){
    load_run();
    assert(!g.muteEffects && !g.muteMusic && !g.hideHelp);
    /* The stick preset is retained in the profile but ignored during play. */
    profile.muteEffects=profile.muteMusic=profile.hideHelp=1;
    profile.sensitivity=3;
    assert(profile_write(&profile));
    load_run();title_options();
    press(CHANGE|NEXT);assert(g.option==OPT_MUSIC && g.muteMusic);
    press(UP|ACCEPT);assert(g.option==OPT_SOUND && g.muteEffects);
    press(PREV|NEXT);assert(g.option==OPT_SOUND && g.muteEffects);
    press(BACK|ACCEPT);assert(g.scene==TITLE && g.menu==2 && g.muteEffects);
    press(ACCEPT);assert(g.scene==OPTIONS && g.option==OPT_SOUND);
    press(ACCEPT);
    assert(!g.muteEffects && g.muteMusic && g.hideHelp);
    assert(save_options(&g)); /* Home while the menu remains open */
    load_run();
    assert(!g.muteEffects && g.muteMusic && g.hideHelp && profile.sensitivity==3);
    title_options();
    press(CHANGE);assert(g.option==1);
    press(ACCEPT);assert(!g.muteMusic && g.hideHelp);
    press(CHANGE);assert(g.option==2);
    press(ACCEPT);assert(!g.hideHelp);
    press(BACK);assert(g.scene==TITLE && g.menu==2);
    load_run();
    assert(!g.muteEffects && !g.muteMusic && !g.hideHelp && profile.sensitivity==3);
    title_options();
    for(int i=0;i<3;i++){press(ACCEPT);press(CHANGE);}
    assert(g.option==OPT_DONE);
    press(ACCEPT);assert(g.scene==TITLE && g.menu==2);
    load_run();
    assert(g.muteEffects && g.muteMusic && g.hideHelp && profile.sensitivity==3);
    puts("PASS: title options, Home, Back, Done, restored audio and hints, fixed sensitivity");
}

static void check_hud_options(void){
    load_run();
    assert(g.modernHud && !modern_hud(&g));
    g.hudAvailable=1;
    assert(modern_hud(&g));
    title_options();
    press(UP);assert(g.option==OPT_DONE);
    press(UP);assert(g.option==OPT_HUD);
    press(NEXT);assert(!modern_hud(&g));
    press(PREV);assert(modern_hud(&g));
    press(ACCEPT);assert(!modern_hud(&g));
    press(ACCEPT);assert(modern_hud(&g));
    press(CHANGE|PREV);assert(g.option==OPT_DONE && modern_hud(&g));
    press(ACCEPT);assert(g.scene==TITLE && hud_style_read());
    /* The standard edition skips the row and leaves the user's choice intact. */
    load_run();assert(g.modernHud && !modern_hud(&g));
    title_options();
    press(UP);assert(g.option==OPT_DONE);
    press(UP);assert(g.option==OPT_HELP);
    press(CHANGE);assert(g.option==OPT_DONE);
    press(BACK);assert(hud_style_read());
    load_run();g.hudAvailable=1;
    assert(modern_hud(&g));
    open_saved_stage();assert(modern_hud(&g));
    press(START);assert(g.scene==PAUSE && modern_hud(&g));
    press(BACK);assert(g.scene==PLAY && modern_hud(&g));
    load_run();g.hudAvailable=1;
    title_options();press(UP);press(UP);press(ACCEPT);
    assert(!modern_hud(&g));
    /* Home stages the change even if the options menu is still open. */
    assert(hud_style_read());
    assert(save_options(&g) && !hud_style_read());
    load_run();assert(!g.modernHud && profile.muteMusic && profile.muteEffects && profile.hideHelp);
    g.hudAvailable=1;assert(!modern_hud(&g));
    puts("PASS: Modern default, saved Classic choice, Windows-only fallback, stage entry, pause and Home");
}

static void check_writes(void){
    assert(progress_write((unsigned[]){18,1}));
    load_run();open_saved_stage();resume_tests();
    g.foodCaught=70;
    end_game(PLAY,0,0,4050);
    press(ACCEPT);assert(g.scene==ENTRY);
    press(UP);press(ACCEPT);
    assert(g.scene==SCORES);
    load_run();
    assert(!g.foodBank && g.unlocked[0]==18 && best[0]==4050);
    assert(profile.table[0][0].score==4050 && !strcmp(profile.defaultName,"PLAYER"));
    assert(profile.muteMusic && profile.muteEffects && profile.hideHelp && profile.sensitivity==3);
    const Scene phases[]={FLEE,MERMAID,CLEARING};
    for(int i=0;i<3;i++){
        g.stage=18+i;g.foodCaught=84;
        end_game(phases[i],0,0,5000+i);
        load_run();
        assert(g.foodBank==84*(i+1) && g.unlocked[0]==(unsigned)(19+i));
        assert(best[0]==(unsigned)(5000+i));
    }
    end_game(CLEARING,1,1,7100);
    load_run();
    assert(g.unlocked[1]==1 && best[1]==7100 && g.foodBank==252);
    end_game(CLEARING,1,0,8800);
    load_run();
    assert(g.unlocked[1]==2 && best[1]==8800 && g.foodBank==252);
    /* A lower score must leave the staged best intact. */
    g.scene=LOST;g.score=9900;
    assert(best[0]==5002 && save_transition(&g,PAUSE,best) && best[0]==9900);
    g.score=9500;
    assert(save_transition(&g,PAUSE,best));
    load_run();
    assert(best[0]==9900&&best[1]==8800);
    assert(profile.muteMusic && profile.muteEffects && profile.hideHelp && profile.sensitivity==3);
    open_saved_stage();
    g.scene=CLEARING;g.clearTimer=1;press(0);
    stage_dialog(CLEARED);
    assert(g.selected==g.stage+1);
    puts("PASS: saved preferences, End Game, score entry, stage results, unlocks and best scores");
}

static void check_award_saves(void){
    /* Infer earned awards from the staged record without replaying notices. */
    records_reset();
    profile_read(&profile);
    assert(progress_write((unsigned[]){24,40}));
    assert(records_write((unsigned[]){ACH_SCORE,1000}));
    profile.foodBank=ACH_FOOD;
    assert(profile_write(&profile));
    load_run();
    unsigned chapters=(1u<<ACH_ANDY)|(1u<<ACH_LEON)|(1u<<ACH_EDDIE)|(1u<<ACH_JD);
    unsigned earned=chapters|(1u<<ACH_POINTS)|(1u<<ACH_BANK)|(1u<<ACH_FANATIC);
    assert(g.awards.mask==earned && !g.newAwards);
    assert(!g.awards.ticks && !g.awards.sharks && !g.awards.stars);
    /* Selecting Stage 40 does not establish a win in either mode. */
    assert(progress_write((unsigned[]){40,40}));
    assert(records_write((unsigned[]){1000,1000}));
    load_run();
    assert(g.awards.mask==(earned&~(1u<<ACH_POINTS)));
    profile.table[1][0].score=ACH_SCORE;
    assert(profile_write(&profile));
    load_run();
    assert(g.awards.mask==earned && !g.newAwards);

    /* Pause checkpoints the counters. Opening Controls leaves them untouched. */
    g.scene=PLAY;
    g.awards.ticks=17;g.awards.sharks=4;g.awards.stars=9;
    press(START);
    assert(g.scene==PAUSE);
    load_run();
    assert(g.awards.ticks==17 && g.awards.sharks==4 && g.awards.stars==9);
    g.scene=PAUSE;g.awards.ticks=18;
    assert(save_transition(&g,CONTROLS,best));
    Awards staged;
    awards_read(&staged);
    assert(staged.ticks==17 && g.awards.ticks==18);
    assert(save_transition(&g,PLAY,best));
    awards_read(&staged);
    assert(staged.ticks==18);
    /* A later clear must save the actual win, including both chapter awards. */
    g.timed=1;g.stage=STAGES;g.level=stage_at(STAGES);
    g.scene=CLEARING;g.clearTimer=1;press(0);
    assert(g.scene==CLEARED && award_notice(&g)==ACH_ORVILLE);
    unsigned won=earned|(1u<<ACH_ORVILLE)|(1u<<ACH_TIMED);
    assert(g.awards.mask==won);
    dismiss_awards();
    load_run();
    assert(g.awards.mask==won && !g.newAwards && g.awards.ticks==18);
    g.awards.stars=10;
    end_game(PLAY,0,0,2500);
    load_run();
    assert(g.awards.mask==won && g.awards.stars==10 && !g.newAwards);
    assert(g.unlocked[0]==40 && g.unlocked[1]==40 && best[0]==2500);
    puts("PASS: earned awards, timed win, pause checkpoints and end saves");
}

int main(void){
    assert(levels_load("dist/FeedingFrenzy/levels.bin"));
    records_reset();
    check_options();
    check_hud_options();
    check_writes();
    check_award_saves();
}
