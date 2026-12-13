#pragma once
#include "sprites.h"
#include <stdint.h>

enum { STAGES=40, DC_STAGES=80, GROUPS=60, PLACEMENTS=19 };
enum { DC_GROWTH, DC_TIMED_BONUS, DC_CHALLENGE, DC_TICKETS, DC_SURVIVAL };
#define DC_PATH "DLC/Feeding Frenzy - Director's Cut.ffdlc"
typedef struct {
    int32_t mode,mapX,mapY,backdrop;
    signed char prey[4];
    unsigned char skins[GROUPS],player,ability,panel;
} DlcStage;
enum { DC_NONE, DC_PULL, DC_STING, DC_INFLATE, DC_LURE };
enum { DC_BG_BYTES=512*352*2, DC_NPC_BYTES=128*128*2+8, DC_HERO_BYTES=512*144*2+8,
       DC_PANEL_BYTES=512*272*2, DC_MAP_BYTES=((386+258)*480+244*140)*2 };
enum { SWIM, CHASE, FLYBY, TAIL, BOSS, PUFFER, GOLDEN, POISON, JELLY, MINE,
       OYSTER, FAST_OYSTER, POWERUP };
enum { SIDE, BOTTOM, TOP };

typedef struct {
    int32_t sprite, kind, food, pool, limited, school, edge, tint;
    float size, scale, slow, fast, sight, speedY, rx, ry;
    int32_t cap[3], delayMin[3], delayMax[3];
    int32_t fixed[PLACEMENTS][3]; /* x, y, respawn, or all zero for unused */
    float hot[4], stateTime[2], moveTime[2], accel, drag;
    float halfWidth, halfHeight, bodyX, bodyY;
} Group;

typedef struct {
    char title[32], name[8];
    int32_t width, height, track, background, sprite, seconds, bonus, goal, count, finale;
    float accel, speed, drag, fluid, rx, ry;
    int32_t threshold[3];
    float size[3], scale[3];
    Group groups[GROUPS];
    float hot[4], halfWidth, halfHeight, bodyX, bodyY;
    int32_t finishFrame, illustration;
    float mermaidMin, mermaidMax, mermaidAccel, mermaidScale, starAccel, starScale;
    int32_t starValue;
    char tagline[64], intro[256], advice[224], objective[2][64];
} Stage;

int levels_load(const char *path);
const Stage *stage_at(int number); /* 1-based */
int dlc_load(const char *path);
int levels_select(int expanded);
const DlcStage *stage_meta(int number);
int dlc_art_read(int type,int id,void *out);
int dlc_chart_read(int id,uint16_t *left,uint16_t *right);
