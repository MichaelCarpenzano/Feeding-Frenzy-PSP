#include "savedata.h"
#include <string.h>

void profile_defaults(Profile *p){
    *p=(Profile){.sensitivity=1};
    for(int mode=0;mode<2;mode++){
        for(int i=0;i<PROFILE_ROWS;i++){
            ScoreEntry *row=&p->table[mode][i];
            strcpy(row->name,mode?"Eddie":"Andy");
            row->score=3000-200*i;
        }
    }
}

int profile_rank(const Profile *p,int timed,unsigned score){
    if((unsigned)timed>1 || !score)return PROFILE_ROWS;
    for(int i=0;i<PROFILE_ROWS;i++)
        if(score>=p->table[timed][i].score)return i;
    return PROFILE_ROWS;
}

int profile_insert(Profile *p,int timed,unsigned score,const char *name){
    int rank=profile_rank(p,timed,score);
    if(rank==PROFILE_ROWS)return rank;
    ScoreEntry entry={.score=score};
    int n=0;
    if(name){
        for(;n<PROFILE_NAME-1 && name[n]>=' ' && name[n]<='~';n++)
            entry.name[n]=name[n];
    }
    while(n && entry.name[n-1]==' ')entry.name[--n]=0;
    if(!n)strcpy(entry.name,"PLAYER");
    ScoreEntry *rows=p->table[timed];
    for(int i=PROFILE_ROWS-1;i>rank;i--)rows[i]=rows[i-1];
    rows[rank]=entry;
    memcpy(p->defaultName,entry.name,PROFILE_NAME);
    return rank;
}

void profile_feed(Profile *p,unsigned amount){
    p->foodBank=amount>=FOOD_MAX-p->foodBank ? FOOD_MAX : p->foodBank+amount;
}

/* Indices of rankString0..20 in the PC strings. Saver unlocks have separate thresholds. */
int profile_food_rank(unsigned foodBank){
    static const unsigned minimum[]={
        0,100,300,500,800,1000,1250,1500,2000,2500,3000,3500,4000,4500,
        5000,5500,6000,6500,7000,8000,9000
    };
    int i=(int)(sizeof minimum/sizeof *minimum)-1;
    while(foodBank<minimum[i])i--;
    return i;
}

static int valid_name(const char *s){
    for(int i=0;i<PROFILE_NAME;i++){
        if(!s[i])return 1;
        if(s[i]<' ' || s[i]>'~')return 0;
    }
    return 0;
}

int profile_valid(const Profile *p){
    if(p->foodBank>FOOD_MAX || p->muteMusic>1 || p->muteEffects>1 || p->hideHelp>1 ||
       p->sensitivity>3 || !valid_name(p->defaultName))return 0;
    for(int mode=0;mode<2;mode++){
        const ScoreEntry *rows=p->table[mode];
        for(int i=0;i<PROFILE_ROWS;i++){
            if(!rows[i].name[0] || !valid_name(rows[i].name) || !rows[i].score)return 0;
            if(i && rows[i].score>rows[i-1].score)return 0;
        }
    }
    return 1;
}
