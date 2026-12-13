#pragma once

enum { PROFILE_ROWS=10, PROFILE_NAME=16, FOOD_MAX=10000000 };
typedef struct {
    char name[PROFILE_NAME];
    unsigned score;
} ScoreEntry;
typedef struct Profile {
    ScoreEntry table[2][PROFILE_ROWS];
    unsigned foodBank,muteMusic,muteEffects,hideHelp,sensitivity;
    char defaultName[PROFILE_NAME];
} Profile;

void profile_defaults(Profile *p);
void profile_read(Profile *p);
int profile_write(const Profile *p);
void dc_profile_read(Profile *p);
int dc_profile_write(const Profile *p);

/* Zero-based rank in normal [0] or timed [1], PROFILE_ROWS if unqualified. */
int profile_rank(const Profile *p,int timed,unsigned score);
int profile_insert(Profile *p,int timed,unsigned score,const char *name);
void profile_feed(Profile *p,unsigned amount);
int profile_food_rank(unsigned foodBank);
