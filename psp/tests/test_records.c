#include "savedata.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void check_progress(unsigned adventure,unsigned timed){
    unsigned stages[2];
    progress_read(stages);
    assert(stages[0]==adventure && stages[1]==timed);
}

static void check_awards(Awards expected){
    Awards actual;
    awards_read(&actual);
    assert(!memcmp(&actual,&expected,sizeof actual));
}

static void test_awards(void){
    const Awards limit={1080000,1000,1000,4095};
    check_awards((Awards){0});
    assert(awards_write(&limit));
    check_awards(limit);
    const Awards invalid[]={
        {1080001,2,3,8},{90,1001,3,8},{90,2,1001,8},{90,2,3,4096}
    };
    for(size_t i=0;i<sizeof invalid/sizeof invalid[0];i++){
        assert(!awards_write(&invalid[i]));
        check_awards(limit);
        SaveData corrupt=save_slot;
        corrupt.awards=invalid[i];
        assert(!records_valid(&corrupt));
    }
}

static void test_options(void){
    assert(language_read()==-1);
    assert(!language_write(-1) && !language_write(LANGUAGE_COUNT));
    assert(language_write(0) && language_read()==0);
    assert(language_write(7) && language_read()==7);
    assert(hud_style_read()==1);
    assert(hud_style_write(0) && !hud_style_read());
    assert(hud_style_write(1) && hud_style_read()==1);
    assert(!hud_style_write(-1) && !hud_style_write(2) && hud_style_read()==1);
    assert(hud_style_write(0) && !hud_style_read());
    SaveData corrupt=save_slot;
    corrupt.language=LANGUAGE_COUNT;
    assert(!records_valid(&corrupt));
    corrupt.language=-2;
    assert(!records_valid(&corrupt));
    corrupt.language=-1;
    corrupt.modernHud=2;
    assert(!records_valid(&corrupt));
}

int main(void){
    records_reset();
    assert(records_valid(&save_slot));
    unsigned scores[2];
    records_read(scores);assert(scores[0]==0 && scores[1]==0);
    check_progress(1,1);
    assert(records_write((unsigned[]){120,560}));
    assert(progress_write((unsigned[]){9,1}));
    check_progress(9,1);
    assert(progress_write((unsigned[]){1,22}));
    assert(progress_write((unsigned[]){2,3}));
    check_progress(9,22);
    assert(!progress_write((unsigned[]){0,1}));
    assert(!progress_write((unsigned[]){40,41}));
    check_progress(9,22);
    assert(progress_write((unsigned[]){1,40}));
    assert(progress_write((unsigned[]){40,2}));
    assert(dc_progress_write((unsigned[]){80,55}));
    assert(!dc_progress_write((unsigned[]){0,80}));
    assert(!dc_progress_write((unsigned[]){81,1}));
    test_awards();
    test_options();
    check_progress(40,40);
    records_read(scores);assert(scores[0]==120 && scores[1]==560);
    assert(records_valid(&save_slot));
    SaveData corrupt=save_slot;
    corrupt.unlocked[0][1]=41;
    assert(!records_valid(&corrupt));
    corrupt=save_slot;
    corrupt.unlocked[1][0]=81;
    assert(!records_valid(&corrupt));
    puts("PASS: independent unlocks, replay, achievements, language, HUD and record validation");
}
