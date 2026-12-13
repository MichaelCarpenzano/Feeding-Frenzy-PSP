#include "savedata.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

static void test_tables(void){
    Profile p;
    profile_read(&p);
    assert(!p.foodBank && !p.muteMusic && !p.muteEffects && !p.hideHelp);
    assert(p.sensitivity==1 && !p.defaultName[0]);
    for(int mode=0;mode<2;mode++){
        for(int i=0;i<10;i++){
            ScoreEntry row=p.table[mode][i];
            assert(!strcmp(row.name,mode?"Eddie":"Andy"));
            assert(row.score==3000u-200u*i);
            assert(profile_rank(&p,mode,row.score)==i);
        }
    }
    Profile before=p;
    assert(profile_insert(&p,0,1199,"Low")==PROFILE_ROWS);
    assert(profile_insert(&p,-1,9000,"Bad")==PROFILE_ROWS);
    assert(profile_insert(&p,2,9000,"Bad")==PROFILE_ROWS);
    assert(!memcmp(&p,&before,sizeof p));
    assert(profile_insert(&p,0,1200,"First")==9);
    assert(profile_insert(&p,0,3000,"Second")==0);
    assert(!strcmp(p.table[0][0].name,"Second"));
    assert(!strcmp(p.table[0][1].name,"Andy") && p.table[0][1].score==3000);
    assert(p.table[0][9].score==1400);
    assert(!memcmp(p.table[1],before.table[1],sizeof p.table[1]));
    assert(profile_insert(&p,1,5000,"0123456789abcdef")==0);
    assert(!strcmp(p.defaultName,"0123456789abcde"));
    assert(profile_insert(&p,1,4000,p.defaultName)==1);
    assert(!strcmp(p.table[1][1].name,p.defaultName));
    assert(profile_insert(&p,1,3000,"\n")==2);
    assert(!strcmp(p.defaultName,"PLAYER"));
    assert(profile_insert(&p,0,UINT_MAX,NULL)==0);
}

static void test_bank(void){
    static const unsigned cuts[]={0,100,300,500,800,1000,1250,1500,2000,2500,3000,
                                  3500,4000,4500,5000,5500,6000,6500,7000,8000,9000};
    Profile p;
    profile_defaults(&p);
    for(int i=1;i<=20;i++){
        profile_feed(&p,cuts[i]-p.foodBank-1);
        assert(profile_food_rank(p.foodBank)==i-1);
        profile_feed(&p,1);
        assert(profile_food_rank(p.foodBank)==i);
    }
    profile_feed(&p,UINT_MAX);
    profile_feed(&p,1);
    assert(p.foodBank==FOOD_MAX && profile_food_rank(p.foodBank)==20);
}

static void expect_read(const Profile *expected){
    Profile p;
    profile_read(&p);
    assert(!memcmp(&p,expected,sizeof p));
}

static void test_save(void){
    Profile first,second;
    unsigned best[2];
    assert(records_write((unsigned[]){12345,500}));
    profile_read(&first);
    assert(first.table[0][0].score==3000 && !strcmp(first.table[0][0].name,"Andy"));
    assert(first.table[1][9].score==1200);
    first.foodBank=1500;
    first.muteMusic=first.muteEffects=first.hideHelp=1;
    first.sensitivity=3;
    assert(profile_insert(&first,1,1210,"Test")==9);
    assert(profile_write(&first));
    expect_read(&first);
    second=first;
    second.foodBank++;
    assert(profile_write(&second));
    expect_read(&second);
    assert(profile_write(&first));
    second=first;second.foodBank=FOOD_MAX+1;assert(!profile_write(&second));
    second=first;second.muteEffects=2;assert(!profile_write(&second));
    second=first;second.sensitivity=4;assert(!profile_write(&second));
    second=first;second.table[1][9].score=9000;assert(!profile_write(&second));
    second=first;memset(second.defaultName,'x',PROFILE_NAME);assert(!profile_write(&second));
    expect_read(&first);
    records_read(best);
    assert(best[0]==12345 && best[1]==500);
}

int main(void){
    records_reset();
    test_tables();
    test_bank();
    test_save();
    puts("PASS: ranked tables, Food Bank, settings and profile validation");
}
