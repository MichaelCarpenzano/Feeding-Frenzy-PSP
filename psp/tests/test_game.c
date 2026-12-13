/* Run from psp/ with a packed campaign. No PSP headers, graphics or audio device. */
#include "../src/game.c" /* private entry points for isolated state and RNG checks */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "%s:%d: %s failed\n", __func__, __LINE__, #test); \
    exit(EXIT_FAILURE); \
} } while (0)

static int near(float a, float b) { return fabsf(a - b) < 0.001f; }
static int heard(const Game *g, int cue) { return !!(g->sounds & (1u << cue)); }
static void press(Game *g, unsigned button) { game_step(g, (Pad){0, 0, button}); }
static void idle(Game *g, int n) { while (n-- > 0) press(g, 0); }
static unsigned bit(int index) { return 1u << index; }

static void dismiss_awards(Game *g)
{
    Scene scene = g->scene;
    while (award_notice(g) >= 0) {
        int notice = award_notice(g);
        unsigned pending = g->newAwards;
        press(g, ACCEPT);
        CHECK(g->scene == scene && g->newAwards == (pending & ~bit(notice)));
    }
}

/* Isolated fixtures begin at rest, leaving the full clock for timed checks. */
static void at_rest(Game *g)
{
    g->entering = 0;
    g->player = body(g->level->width * .5f, g->level->height * .5f, 1);
}

/* Disable ambient spawns to isolate motion tests and inject one contact at a time. */
static void empty_school(Game *g)
{
    at_rest(g);
    memset(g->fish, 0, sizeof g->fish);
    for (int i = 0; i < GROUPS; ++i) g->spawn[i] = 10000;
}

static void through_map(Game *g)
{
    CHECK(g->scene == MAP);
    idle(g, HZ - 1);
    CHECK(g->scene == MAP);
    press(g, 0);
    CHECK(g->scene == INTRO && heard(g, SND_INTRO));
    press(g, ACCEPT);
    CHECK(g->scene == PLAY && g->entering && heard(g, SND_SPAWN));
}

static void through_results(Game *g)
{
    for (int k = 0; (g->scene == FLEE || g->scene == MERMAID) && k < HZ * 20; ++k) press(g, 0);
    CHECK(g->scene == CLEARING && g->clearTimer == 4 * HZ);
    CHECK(heard(g, SND_CLEAR) == !g->failed);
    idle(g, 4 * HZ - 1);
    CHECK(g->scene == CLEARING);
    press(g, 0);
    CHECK(heard(g, g->failed ? SND_GAMEOVER : SND_OUTRO));
    dismiss_awards(g);
    if(g->scene==SAVER){
        CHECK(!g->timed&&g->saver>0&&g->saver<=5);
        press(g,ACCEPT);
    }
    CHECK(g->scene == (g->failed ? LOST : CLEARED));
}

/* Adventure allows saved stages. Isolated timed fixtures past stage one
   enter directly because the real Time Attack always starts at one. */
static void select_stage(Game *g, int timed, int stage)
{
    game_init(g, 1234);
    CHECK(g->scene == TITLE && !g->timed && g->sensitivity == 1);
    CHECK(g->unlocked[0] == 1 && g->unlocked[1] == 1);
    g->unlocked[timed] = stage;
    if (timed) press(g, CHANGE);
    if (timed && stage > 1) begin_stage(g, stage, 0);
    else {
        press(g, ACCEPT);
        if (stage > 1) {
            CHECK(g->scene == SELECT_STAGE && g->selected == stage);
            press(g, ACCEPT);
        }
        through_map(g);
    }
    CHECK(g->scene == PLAY && g->stage == stage && g->timed == timed);
    CHECK(g->level == stage_at(stage));
}

static void fixture(Game *g, int stage)
{
    select_stage(g, 0, stage);
    g->invuln = 0;
    empty_school(g);
}

static void begin(Game *g, int timed)
{
    select_stage(g, timed, 1);
    CHECK(g->lives == 3 && g->timeLeft == 70 * HZ && g->score == 0);
    CHECK(g->tier == 0 && g->food == 0 && g->caught == 0);
    CHECK(near(g->camera, (HEIGHT - VIEW_H) / 2.f));
    empty_school(g);
}

static int group_for(const Game *g, int kind)
{
    for (int i = 0; i < g->level->count; ++i)
        if (g->level->groups[i].kind == kind) return i;
    CHECK(0 && "missing kind");
    return -1;
}

static Body mouth_center(const Game *g)
{
    const Stage *s = g->level;
    float scale = scale_of_player(g);
    float x = s->halfWidth - (s->hot[0] + s->hot[2]) * .5f;
    float y = (s->hot[1] + s->hot[3]) * .5f;
    return body(g->player.x + g->player.facing * x * scale, g->player.y + y * scale, 1);
}

static Fish *place(Game *g, int slot, int group)
{
    CHECK(g->scene == PLAY && !g->dying);
    CHECK(group >= 0 && group < g->level->count);
    Fish *f = &g->fish[slot];
    *f = (Fish){.active = 1, .group = group,
                .pos = {.x = g->player.x, .y = g->player.y, .facing = 1}};
    const Group *a = &g->level->groups[group];
    if (shell(a->kind) || (a->kind <= GOLDEN && edible(g, f))) {
        f->pos = mouth_center(g);
        f->pos.x -= (shell(a->kind) ? 2.5f : a->bodyX) * a->scale;
        f->pos.y -= (shell(a->kind) ? 16.5f : a->bodyY) * a->scale;
    }
    return f;
}

/* Group indices for the opening pond. Bonus stage 2 also uses group 0. */
enum { SMALL = 0, MEDIUM = 1, LARGE = 2 };

/* Isolate scoring from elapsed time in repeated growth and frenzy fixtures.
   Bonus stages always run the full clock through the finish frame. */
static void contact_step(Game *g)
{
    press(g, 0);
    if (g->pending) {
        if (g->level->bonus) idle(g, g->biteWait);
        else swallow(g);
    }
}

static void collide(Game *g, int group)
{
    place(g, 0, group);
    contact_step(g);
}

/* The original opening has an empty playfield and the first minnow enters
   from a side after nine simulation ticks. */
static void test_arrivals(void)
{
    Game g;
    select_stage(&g, 0, 1);
    CHECK(g.spawn[SMALL] == 9 && g.spawn[MEDIUM] >= 60 && g.spawn[MEDIUM] <= 120);
    for (int tick = 0; tick < 45; ++tick) {
        int count = 0;
        for (int i = 0; i < MAX_FISH; ++i) {
            const Fish *f = &g.fish[i];
            if (!f->active) continue;
            ++count;
            CHECK(f->group == SMALL);
            if (!f->age) {
                CHECK(near(f->pos.x, f->pos.facing > 0 ? -21.125f : WIDTH + 21.125f));
                CHECK(f->pos.y >= 15.6f && f->pos.y <= HEIGHT - 15.6f);
            }
        }
        CHECK(count == tick / 9);
        press(&g, 0);
    }
}

static void test_entrance(void)
{
    Game g;
    select_stage(&g, 0, 1);
    CHECK(near(g.player.x, 425) && near(g.player.y, -92) && !g.player.vy);
    float camera = g.camera;
    for (int i = 1; i <= 23; ++i) {
        game_step(&g, (Pad){-1, 0, DASH});
        CHECK(!g.dash && !g.wait && !g.player.vx && near(g.player.x, 425));
        CHECK(g.entering == (i < 23));
        if (i < 23) CHECK(g.camera == camera && g.player.y <= 240);
        if (i == 1) CHECK(near(g.player.vy, 100) && near(g.player.oldy, -92));
        if (i == 2) CHECK(near(g.player.vy, 191.9f));
        if (i >= 6) CHECK(near(g.player.vy, 479.5f));
    }
    CHECK(near(g.player.y, 241.74754f) && g.invuln == 3 * HZ);
    CHECK(near(g.camera, g.player.y - 150));
    game_step(&g, (Pad){-1, 0, 0});
    CHECK(g.player.vx < 0 && g.player.vy > 0 && g.invuln == 3 * HZ - 1);

    fixture(&g, 1);
    collide(&g, MEDIUM);
    idle(&g, 44);
    CHECK(g.entering && near(g.player.y, -29) && !g.player.vy);
    idle(&g, 18);
    CHECK(g.entering && g.player.y < 240);
    press(&g, 0);
    CHECK(!g.entering && g.player.y > 240 && near(g.player.vy, 479.5f));
    idle(&g, 3 * HZ);
    CHECK(!g.invuln);

    select_stage(&g, 0, 9);
    CHECK(near(g.player.y, -114));
    idle(&g, 23);
    CHECK(!g.entering && near(g.player.vy, 540));
}

static void test_bite(void)
{
    Game g;
    for (int dir = -1; dir <= 1; dir += 2) {
        fixture(&g, 1);
        g.player.facing = dir;
        /* Andy's initial mouth covers x +13..31 in the facing direction,
           y -9.6..10. The minnow extends 21.125 and 15.6 from its center. */
        Fish *f = place(&g, 0, SMALL);
        f->pos = body(400 - dir * 10, 300, 1);
        press(&g, 0);
        CHECK(f->active && !g.pending);
        f->pos = body(400 + dir * 52.125f, 300, 1);
        press(&g, 0);
        CHECK(f->active && !g.pending); /* touching edges do not overlap */
        f->pos = body(400 + dir * 52, 325, 1);
        press(&g, 0);
        CHECK(!f->active && g.pending == 1 && g.streak == 1 && g.bite == 12);
        CHECK(g.biteWait == 6 && !heard(&g, SND_BITE) && !g.caught && !g.food);
        press(&g, START);
        idle(&g, HZ);
        CHECK(g.scene == PAUSE && g.biteWait == 6 && !g.score);
        press(&g, BACK);
        idle(&g, 5);
        CHECK(g.biteWait == 1 && !g.food && !g.score && !g.taken[SMALL] && !g.foodCaught);
        press(&g, 0);
        CHECK(!g.pending && !g.biteWait && g.bite == 6 && heard(&g, SND_BITE));
        CHECK(g.food == 10 && g.score == 10 && g.caught == 1 && g.taken[SMALL] == 1);
        idle(&g, 6);
        CHECK(!g.bite && g.foodCaught == 1 && g.score == 10 && !heard(&g, SND_BITE));
    }

    fixture(&g, 1);
    for (int i = 0; i < 6; ++i) place(&g, i, SMALL);
    press(&g, 0);
    CHECK(g.pending == 5 && g.streak == 5 && g.fish[5].active);
    idle(&g, 5);
    CHECK(g.pending == 5 && !g.caught && g.fish[5].active);
    press(&g, 0);
    CHECK(g.caught == 5 && g.score == 50 && g.pending == 1 && !g.fish[5].active);
    idle(&g, 6);
    CHECK(!g.pending && g.caught == 6 && g.food == 60 && g.score == 60);

    fixture(&g, 17);
    place(&g, 0, group_for(&g, SWIM));
    press(&g, 0);
    CHECK(g.pending && g.biteWait == 4); /* this player finishes on frame two */
    idle(&g, 3);
    CHECK(!g.food && !g.score);
    press(&g, 0);
    CHECK(g.food && g.score && !g.pending && heard(&g, SND_BITE));

    /* A final fish can be caught as it flees. Hold the mermaid until its
       finish frame, even when the playfield already looks empty. */
    fixture(&g, 1);
    g.tier = 2;
    g.food = 990;
    Fish *last = place(&g, 1, SMALL);
    last->pos.x += 50;
    collide(&g, SMALL);
    CHECK(g.scene == FLEE && last->active && g.caught == 1);
    last->pos = mouth_center(&g);
    press(&g, 0);
    CHECK(!last->active && g.pending == 1);
    idle(&g, 5);
    CHECK(g.scene == FLEE && !g.mermaidActive && g.score == 10);
    press(&g, 0);
    CHECK(g.scene == MERMAID && !g.pending && g.score == 20 && g.caught == 2);
}

static void test_pad(void)
{
    for (int y = 0; y < 256; ++y) {
        for (int x = 0; x < 256; ++x) {
            Pad p = pad_decode(x, y, 0, 0, DASH | ACCEPT);
            CHECK(p.press == (DASH | ACCEPT));
            CHECK(p.x * (x - 128) >= 0 && p.y * (y - 128) >= 0);
            CHECK(p.x * p.x + p.y * p.y <= 1.000001f);
        }
    }
    Pad dead = pad_decode(143, 117, 0, 0, 0);
    CHECK(dead.x == 0 && dead.y == 0);
    CHECK(near(pad_decode(0, 128, 0, 0, 0).x, -1));
    CHECK(near(pad_decode(128, 255, 0, 0, 0).y, 1));
    CHECK(pad_decode(149, 128, 0, 0, 0).x > 0);
    Pad diagonal = pad_decode(255, 0, -1, 1, 0);
    CHECK(near(diagonal.x, -0.707107f) && near(diagonal.y, 0.707107f));
}

static void test_motion(void)
{
    Game g;
    begin(&g, 0);
    Pad right = {1, 0, 0};
    game_step(&g, right);
    float raw = 550.f * 5 / HZ;
    CHECK(near(g.player.vx, raw - 7 - raw * raw * .00011f) && near(g.player.oldx, 400));
    CHECK(near(g.player.x, 400 + g.player.vx / HZ) && near(g.player.y, 300));
    float before = g.player.vx;
    press(&g, 0);
    CHECK(g.player.vx > 0 && g.player.vx < before);
    idle(&g, HZ);
    CHECK(near(g.player.vx, 0));
    for (int i = 0; i < HZ / 2; ++i) game_step(&g, right);
    CHECK(near(g.player.vx, 379.5f));
    game_step(&g, (Pad){-1, 0, 0});
    CHECK(g.player.facing == 1 && g.player.vx < 345 && g.player.vx > 0);
    for (int i = 0; i < 5; ++i) game_step(&g, (Pad){-1, 0, 0});
    CHECK(g.player.facing == -1 && g.player.vx < -15);
    for (int i = 0; i < HZ * 3; ++i) game_step(&g, (Pad){0, 1, 0});
    CHECK(near(g.camera, HEIGHT - VIEW_H) && near(g.player.vy, 0));
    for (int i = 0; i < HZ * 3; ++i) game_step(&g, (Pad){0, -1, 0});
    CHECK(near(g.camera, 0) && near(g.player.vy, 0));

    fixture(&g, 33);
    CHECK(g.level->width > WIDTH && near(g.camX, (g.level->width - WIDTH) / 2.f));
    for (int i = 0; i < HZ * 4; ++i) game_step(&g, right);
    CHECK(near(g.camX, g.level->width - WIDTH) && near(g.player.vx, 0));
    for (int i = 0; i < HZ * 5; ++i) game_step(&g, (Pad){-1, 0, 0});
    CHECK(near(g.camX, 0) && near(g.player.vx, 0));
}

static void test_scenes_and_dash(void)
{
    Game g;
    game_init(&g, 41);
    idle(&g, 90);
    CHECK(g.scene == TITLE && !g.score && !g.sounds);
    press(&g, CHANGE);
    press(&g, START);
    through_map(&g);
    CHECK(g.scene == PLAY && g.timed);
    empty_school(&g);
    game_step(&g, (Pad){-1, 0, DASH});
    CHECK(g.dash == 8 && g.wait == 12 && g.player.vx < -345 && heard(&g, SND_DASH));
    press(&g, DASH);
    CHECK(g.dash == 7 && g.wait == 11 && !heard(&g, SND_DASH));
    press(&g, START);
    CHECK(g.scene == PAUSE);
    Game frozen = g;
    for (int i = 0; i < HZ; ++i) game_step(&g, (Pad){1, 1, DASH});
    CHECK(g.scene == PAUSE && g.timeLeft == frozen.timeLeft && g.ticks == frozen.ticks);
    CHECK(g.player.x == frozen.player.x && g.wait == frozen.wait && g.dash == frozen.dash);
    press(&g, ACCEPT);
    CHECK(g.scene == PLAY);
    idle(&g, 10);
    CHECK(!g.dash && g.wait == 1);
    press(&g, ACCEPT);
    CHECK(heard(&g, SND_DASH) && g.player.vx < 0);
    press(&g, START);
    press(&g, BACK);
    CHECK(g.scene == PLAY && g.timed);
    press(&g, START);
    press(&g, PREV);
    press(&g, ACCEPT);
    CHECK(g.scene == LOST && !g.continues);
    press(&g, ACCEPT);
    CHECK(g.scene == TITLE && g.timed);
    press(&g, PREV);
    CHECK(!g.timed);
}

/* Each digit is the first eligible tier for one enemyFish in XML order.
   3 means never. Include species hidden from the HUD and out-of-order menus. */
static void test_prey_tiers(void)
{
    static const struct {
        int stage, first, second;
        const char *tiers;
    } cases[] = {
        {1, 230, 700, "012"}, {4, 230, 700, "012"},
        {10, 350, 1250, "0012"}, {11, 350, 950, "021"},
        {18, 800, 1800, "0012"}, {25, 600, 1400, "0122"},
        {27, 550, 1350, "00123"}, {29, 550, 1350, "001223"},
        {30, 550, 1200, "012233"}, {33, 600, 1500, "00112"},
        {34, 600, 1600, "00112"}, {35, 650, 1650, "01112"},
        {37, 700, 1700, "00112"}, {38, 650, 1600, "00112"},
        {40, 850, 2000, "0012"}
    };
    Game g;
    for (size_t n = 0; n < sizeof cases / sizeof cases[0]; ++n) {
        fixture(&g, cases[n].stage);
        const Stage *s = g.level;
        CHECK(s->threshold[0] == cases[n].first && s->threshold[1] == cases[n].second);
        for (int i = 0; cases[n].tiers[i]; ++i) {
            const Group *a = &s->groups[i];
            Fish f = {.active = 1, .group = i};
            int first = cases[n].tiers[i] - '0';
            CHECK(i < s->count && prey_tier(s, a) == first);
            for (g.tier = 0; g.tier < 3; ++g.tier) {
                int allowed = g.tier >= first;
                g.fury = 0;
                CHECK(can_eat_group(&g, a) == allowed && edible(&g, &f) == allowed);
                g.fury = HZ;
                CHECK(can_eat_group(&g, a) == allowed && edible(&g, &f) == allowed);
            }
        }
    }

    /* No ordinary campaign prey has exactly the player's size. Exercise
       equality independently so a <= regression is observable. */
    fixture(&g, 1);
    Group equal = g.level->groups[SMALL];
    for (g.tier = 0; g.tier < 3; ++g.tier) {
        equal.size = g.level->size[g.tier];
        CHECK(prey_tier(g.level, &equal) == g.tier + 1);
        CHECK(!can_eat_group(&g, &equal));
    }

    fixture(&g, 27);
    Fish *puff = place(&g, 0, group_for(&g, PUFFER));
    CHECK(edible(&g, puff));
    puff->inflated = 10;
    CHECK(!edible(&g, puff));
    g.fury = g.frozen = puff->dazed = 10;
    CHECK(!edible(&g, puff));
    puff->inflated = 0;
    CHECK(edible(&g, puff));
}

static void test_growth_contact(void)
{
    Game g;
    fixture(&g, 1);
    g.food = 220;
    Fish medium = {.active = 1, .group = MEDIUM};
    place(&g, 0, SMALL);
    press(&g, 0);
    idle(&g, 5);
    CHECK(g.pending == 1 && g.food == 220 && !edible(&g, &medium));
    press(&g, 0);
    CHECK(!g.pending && g.food == 230 && g.tier == 1 && g.grow && heard(&g, SND_GROW));
    CHECK(edible(&g, &medium)); /* size changes before the animation ends */
    Fish *lion = place(&g, 0, LARGE);
    press(&g, 0);
    CHECK(!g.dying && lion->active && !g.pending && !edible(&g, lion));
    idle(&g, 6);
    CHECK(!g.grow && g.dying && g.lives == 2);

    /* Stage 9 Windows trace, measured center height at each growth step.
       The sprite overshoots the final scale before settling. */
    fixture(&g, 9);
    static const float height[] = {32, 42.82f, 48.01f, 51.47f, 52.69f, 51.47f, 48};
    grow(&g, 300, 0);
    for (int i = 0; i <= 6; ++i) {
        CHECK(fabsf(scale_of_player(&g) * g.level->halfHeight - height[i]) < .02f);
        press(&g, 0);
    }
}

static void test_food_and_bonus(void)
{
    Game g;
    begin(&g, 0);
    CHECK(near(scale_of_player(&g), 0.4f));
    int score = 0;
    for (int n = 1; n <= 100; ++n) {
        collide(&g, SMALL);
        int multiplier = n < 7 ? 1 : n < 14 ? 2 : 3;
        CHECK(heard(&g, SND_FRENZY) == (n == 7));
        CHECK(heard(&g, SND_DOUBLE_FRENZY) == (n == 14));
        CHECK(heard(&g, SND_CHIME) == (n == 7 || n == 14));
        score += 10 * multiplier;
        CHECK(g.score == score && g.food == n * 10 && g.caught == n);
        CHECK(g.mult == multiplier && heard(&g, SND_BITE));
        CHECK(g.pops[(n - 1) % POPUPS].points == 10 * multiplier);
        CHECK(g.tier == (n < 23 ? 0 : n < 70 ? 1 : 2));
        CHECK(heard(&g, SND_GROW) == (n == 23 || n == 70));
        if (n == 23) CHECK(g.grow == 6 && near(scale_of_player(&g), 0.4f));
        if (n == 29) CHECK(!g.grow && near(scale_of_player(&g), 0.67f));
        if (n == 76) CHECK(near(scale_of_player(&g), 1));
        CHECK(g.scene == (n == 100 ? FLEE : PLAY));
    }
    through_results(&g);
    press(&g, ACCEPT);
    through_map(&g);
    CHECK(g.stage == 2 && g.timeLeft == 45 * HZ);
    CHECK(g.score >= score && !g.caught && !g.food && near(scale_of_player(&g), 0.67f));
    empty_school(&g);
    for (int n = 0; n < 38; ++n) collide(&g, SMALL);
    int elapsed = 38 * (1 + 2 * g.level->finishFrame);
    CHECK(g.caught == 38 && g.bonusPoints == (45 * HZ - elapsed) * 50 / HZ);
    through_results(&g);
    press(&g, START);
    through_map(&g);
    CHECK(g.stage == 3 && g.score > score);

    begin(&g, 0);
    g.tier = 1;
    for (int i = 0; i < 7; ++i) collide(&g, MEDIUM);
    CHECK(g.mult == 2 && g.score == 160 && g.food == 140);
    idle(&g, 49);
    CHECK(g.chain == 1 && g.mult == 2 && !g.pops[0].ticks);
    press(&g, 0);
    CHECK(g.chain == 11 && g.streak == 6 && g.mult == 1);
    idle(&g, 6 * 11);
    CHECK(!g.chain && !g.streak);
    g.doubleScore = 3;
    collide(&g, SMALL);
    CHECK(g.score == 180 && g.food == 160 && g.streak == 1);

    begin(&g, 1);
    g.food = 990;
    g.tier = 2;
    collide(&g, LARGE);
    CHECK(g.scene == FLEE && g.score == 50);
    int carried = g.timeLeft;
    through_results(&g);
    press(&g, ACCEPT);
    through_map(&g);
    CHECK(g.stage == 2 && g.timeLeft == 45 * HZ && g.banked == carried);
    g.timeLeft = 1;
    press(&g, 0);
    CHECK(g.scene == CLEARING && g.timeLeft == 0 && !g.bonusPoints);
    through_results(&g);
    CHECK(g.timeLeft == carried);
    press(&g, BACK);
    CHECK(g.scene == TITLE && g.selected == 3 && g.unlocked[1] == 3);

    /* A complete timed bonus returns both the saved clock and unused bonus
       seconds. Only the latter count towards the stage's score bonus. */
    select_stage(&g, 1, 20);
    empty_school(&g);
    g.banked = 11 * HZ;
    g.caught = g.level->goal - 1;
    Fish *last = place(&g, 0, group_for(&g, FAST_OYSTER));
    last->shellPhase = OPEN;
    last->timer = 10;
    last->pearl = PEARL;
    contact_step(&g);
    CHECK(g.scene == CLEARING && g.bonusPoints == (30 * HZ - 5) * 50 / HZ);
    CHECK(g.score == g.bonusPoints + 50 && !g.food);
    through_results(&g);
    CHECK(g.timeLeft == 41 * HZ - 5);
    press(&g, ACCEPT);
    through_map(&g);
    CHECK(g.stage == 21 && g.timeLeft == (41 + g.level->seconds) * HZ - 5);
}

static void test_lives_and_time(void)
{
    Game g;
    begin(&g, 0);
    g.timeLeft = 1;
    press(&g, 0);
    CHECK(!g.timeLeft && g.scene == PLAY); /* ordinary Adventure has no timeout */
    collide(&g, MEDIUM);
    CHECK(!g.dying && g.lives == 3 && !g.score);
    for (int left = 2; left >= 0; --left) {
        at_rest(&g);
        g.invuln = 0;
        collide(&g, MEDIUM);
        CHECK(g.dying == 44 && g.lives == left && heard(&g, SND_EATEN));
        idle(&g, 44);
        CHECK(g.scene == (left ? PLAY : LOST) && g.lives == left);
        if (left) CHECK(g.invuln == 3 * HZ && !g.dying);
    }
    CHECK(g.continues == 2 && heard(&g, SND_GAMEOVER));
    for (int i = 1; i >= 0; --i) {
        press(&g, ACCEPT);
        CHECK(g.scene == PLAY && g.lives == 3 && g.continues == i);
        CHECK(g.deaths == 4 - i && g.invuln == 3 * HZ && heard(&g, SND_SPAWN));
        CHECK(g.entering);
        at_rest(&g);
        g.lives = 1;
        g.invuln = 0;
        collide(&g, MEDIUM);
        idle(&g, 44);
        CHECK(g.scene == LOST);
    }
    press(&g, ACCEPT);
    CHECK(g.scene == TITLE);
    begin(&g, 1);
    g.invuln = 0;
    collide(&g, MEDIUM);
    CHECK(g.dying && g.lives == 3);
    idle(&g, g.timeLeft - 10 * HZ);
    CHECK(heard(&g, SND_TIMER));
    idle(&g, g.timeLeft - 1);
    CHECK(g.scene == PLAY && g.timeLeft == 1);
    press(&g, 0);
    CHECK(g.scene == CLEARING && g.failed && !g.timeLeft && g.lives == 3);
    through_results(&g);
    press(&g, ACCEPT);
    CHECK(g.scene == TITLE && g.timed);
}

static void test_navigation(void)
{
    Game g;
    game_init(&g, 502);
    g.unlocked[0] = 5;
    g.unlocked[1] = 9;
    press(&g, ACCEPT);
    CHECK(g.scene == SELECT_STAGE && g.selected == 5);
    press(&g, NEXT);
    CHECK(g.selected == 1 && heard(&g, SND_HOVER));
    press(&g, PREV);
    CHECK(g.selected == 5);
    press(&g, BACK);
    CHECK(g.scene == TITLE && heard(&g, SND_CLICK));
    press(&g, CHANGE);
    CHECK(g.menu == 1 && g.timed);
    press(&g, ACCEPT);
    through_map(&g);
    CHECK(g.stage == 1 && g.timed && g.unlocked[1] == 9);
    press(&g, START);
    press(&g, NEXT);
    CHECK(g.scene == PAUSE && g.choice == 1);
    press(&g, ACCEPT);
    CHECK(g.scene == LOST && !g.continues);
    press(&g, ACCEPT);
    CHECK(g.scene == TITLE && g.menu == 1);
    press(&g, PREV);
    press(&g, ACCEPT);
    press(&g, ACCEPT);
    through_map(&g);
    CHECK(!g.timed && g.stage == 5);
    game_init(&g, 502);
    press(&g, PREV);
    CHECK(g.menu == 6);
    press(&g, ACCEPT);
    CHECK(g.scene == CREDITS);
    press(&g, BACK);
    CHECK(g.scene == TITLE && g.menu == 6);
    press(&g, PREV);
    CHECK(g.menu == 5);
    press(&g, ACCEPT);
    CHECK(g.scene == ACHIEVEMENTS && g.awardPage == 0 && ACH_COUNT == 12);
    for (int i = 1; i <= ACH_COUNT; i++) {
        press(&g, NEXT);
        CHECK(g.awardPage == i % ACH_COUNT);
    }
    press(&g, PREV);
    CHECK(g.awardPage == 11);
    press(&g, CHANGE);
    CHECK(g.awardPage == 0);
    press(&g, UP);
    CHECK(g.awardPage == 11);
    press(&g, BACK);
    CHECK(g.scene == TITLE && g.menu == 5);
    press(&g, PREV);
    CHECK(g.menu == 4);
    press(&g, ACCEPT);
    CHECK(g.scene == CONTROLS && g.returnScene == TITLE);
    press(&g, BACK);
    CHECK(g.scene == TITLE && g.menu == 4);
    press(&g, PREV);
    CHECK(g.menu == 3);
    press(&g, ACCEPT);
    CHECK(g.scene == SCORES);
    int page = g.scorePage;
    press(&g, NEXT);
    CHECK(g.scorePage != page);
    press(&g, BACK);
    CHECK(g.scene == TITLE && g.menu == 3);
    press(&g, NEXT);
    CHECK(g.menu == 4);
    press(&g, NEXT);
    CHECK(g.menu == 5);
    press(&g, NEXT);
    CHECK(g.menu == 6);
    press(&g, NEXT);
    CHECK(g.scene == TITLE && g.menu == 0 && !g.timed);
    press(&g, NEXT);
    press(&g, NEXT);
    press(&g, NEXT);
    press(&g, ACCEPT);
    CHECK(g.scene == SCORES);
    press(&g, ACCEPT);
    CHECK(g.scene == TITLE && g.menu == 3);
    press(&g, NEXT);
    press(&g, START);
    CHECK(g.scene == CONTROLS && g.returnScene == TITLE);
    press(&g, ACCEPT);
    CHECK(g.scene == TITLE && g.menu == 4);
    press(&g, NEXT);
    press(&g, ACCEPT);
    CHECK(g.scene == ACHIEVEMENTS && g.awardPage == 0);
    press(&g, ACCEPT);
    CHECK(g.scene == TITLE && g.menu == 5);
    press(&g, NEXT);
    press(&g, ACCEPT);
    CHECK(g.scene == CREDITS);
    press(&g, ACCEPT);
    CHECK(g.scene == TITLE && g.menu == 6);
}

static void test_title_options(void)
{
    Game g;
    game_init(&g, 502);
    press(&g, NEXT);
    press(&g, NEXT);
    CHECK(g.scene == TITLE && g.menu == 2);
    press(&g, ACCEPT);
    CHECK(g.scene == OPTIONS && g.option == 0);
    CHECK(!g.muteEffects && !g.muteMusic && !g.hideHelp);
    press(&g, UP);
    CHECK(g.option == OPT_DONE);
    press(&g, CHANGE);
    CHECK(g.option == 0);
    press(&g, ACCEPT);
    CHECK(g.muteEffects && !g.muteMusic && !g.hideHelp);
    press(&g, CHANGE);
    CHECK(g.option == 1);
    press(&g, ACCEPT);
    CHECK(g.muteEffects && g.muteMusic && !g.hideHelp);
    press(&g, CHANGE);
    CHECK(g.option == 2);
    press(&g, ACCEPT);
    CHECK(g.muteEffects && g.muteMusic && g.hideHelp);
    press(&g, CHANGE);
    CHECK(g.option == OPT_DONE);
    press(&g, NEXT);
    CHECK(g.scene == OPTIONS && g.option == OPT_DONE && g.muteEffects && g.muteMusic && g.hideHelp);
    press(&g, ACCEPT);
    CHECK(g.scene == TITLE && g.menu == 2);
    press(&g, ACCEPT);
    CHECK(g.scene == OPTIONS && g.option == 0);
    press(&g, PREV);
    CHECK(!g.muteEffects && g.muteMusic && g.hideHelp);
    press(&g, NEXT);
    CHECK(g.muteEffects && g.muteMusic && g.hideHelp);
    press(&g, BACK);
    CHECK(g.scene == TITLE && g.menu == 2);
    press(&g, PREV);
    press(&g, PREV);
    press(&g, ACCEPT);
    through_map(&g);
    CHECK(!g.timed && g.muteEffects && g.muteMusic && g.hideHelp && g.sensitivity == 1);
}

/* Start and Circle always resume, including with End Game selected. */
static void test_pause_choices(void)
{
    Game g;
    fixture(&g, 1);
    const Scene scenes[] = {PLAY, FLEE, MERMAID, CLEARING};
    const unsigned resume[] = {START, BACK};
    for (size_t i = 0; i < sizeof scenes / sizeof scenes[0]; ++i) {
        g.scene = scenes[i];
        int time = g.timeLeft, ticks = g.ticks;
        for (int key = 0; key < 2; ++key) {
            for (int choice = 0; choice < 2; ++choice) {
                press(&g, START);
                CHECK(g.scene == PAUSE && !g.choice && g.pausedFrom == scenes[i]);
                press(&g, NEXT);
                CHECK(g.choice == 1);
                press(&g, NEXT);
                CHECK(g.choice == 0);
                if (choice) press(&g, PREV);
                CHECK(g.choice == choice);
                press(&g, resume[key]);
                CHECK(g.scene == scenes[i] && g.ticks == ticks && g.timeLeft == time);
            }
        }
        press(&g, START);
        Game ending = g;
        press(&ending, NEXT);
        press(&ending, ACCEPT);
        CHECK(ending.scene == LOST && !ending.continues);
        CHECK(ending.unlocked[0] == (scenes[i] == PLAY ? 1u : 2u));
        press(&g, ACCEPT);
        CHECK(g.scene == scenes[i] && g.ticks == ticks);
    }
}

static void test_stage_choices(void)
{
    Game g;
    game_init(&g, 502);
    press(&g, ACCEPT);
    idle(&g, HZ);
    for (int pass = 0; pass < 2; ++pass) {
        Scene scene = pass ? CLEARED : INTRO;
        CHECK(g.scene == scene && g.choice == 0);
        press(&g, NEXT | ACCEPT);
        CHECK(g.scene == scene && g.choice == 1 && !heard(&g, SND_CLICK));
        press(&g, PREV | START);
        CHECK(g.scene == scene && g.choice == 0);
        Game ending = g;
        press(&ending, BACK);
        CHECK(ending.scene == TITLE && ending.selected == (pass ? 2 : 1));
        /* Horizontal navigation stops at each end of the row. */
        press(&g, PREV);
        CHECK(g.choice == 0);
        press(&g, NEXT);
        CHECK(g.choice == 1);
        press(&g, NEXT);
        CHECK(g.choice == 1);
        ending = g;
        press(&ending, ACCEPT);
        CHECK(ending.scene == TITLE && ending.selected == (pass ? 2 : 1));
        press(&g, PREV);
        CHECK(g.choice == 0);
        for (int i = 0; i < 2; ++i) {
            unsigned key = i ? UP : CHANGE;
            press(&g, key);
            CHECK(g.choice == 1);
            press(&g, key);
            CHECK(g.choice == 0);
        }
        press(&g, ACCEPT);
        if (!pass) {
            CHECK(g.scene == PLAY);
            empty_school(&g);
            g.deaths = 1;
            finish(&g);
            through_results(&g);
        }
    }
    through_map(&g);
    CHECK(g.stage == 2);
}

static void test_game_over_choices(void)
{
    Game g;
    fixture(&g, 1);
    g.scene = LOST;
    g.continues = 2;
    press(&g, NEXT);
    CHECK(g.choice == 0); /* Continue is already on the right. */
    press(&g, PREV | ACCEPT);
    CHECK(g.scene == LOST && g.choice == 1);
    press(&g, PREV);
    CHECK(g.choice == 1);
    Game ending = g;
    press(&ending, ACCEPT);
    CHECK(ending.scene == TITLE);
    press(&g, NEXT);
    CHECK(g.choice == 0);
    press(&g, ACCEPT);
    CHECK(g.scene == PLAY && g.continues == 1 && g.lives == 3);
}

static void test_special(void)
{
    Game g;
    fixture(&g, 8);
    press(&g, SPECIAL);
    CHECK(!g.special && g.charge == MAX_CHARGE && !heard(&g, SND_SUCTION));
    fixture(&g, 9);
    Fish *front = place(&g, 0, group_for(&g, SWIM));
    Fish *rear = place(&g, 1, front->group);
    front->pos.x += 180;
    rear->pos.x -= 180;
    press(&g, SPECIAL);
    CHECK(g.special == 32 && !g.charge && heard(&g, SND_SUCTION));
    CHECK(front->pos.vx < -500 && near(rear->pos.vx, 0));
    press(&g, DASH);
    CHECK(!g.dash && !heard(&g, SND_DASH));
    idle(&g, 31);
    CHECK(!front->active && rear->active && !g.special && !g.charge);
    press(&g, SPECIAL);
    CHECK(!g.special && g.charge == 1);
    idle(&g, MAX_CHARGE);
    CHECK(g.charge == MAX_CHARGE);
}

static void test_hazards(void)
{
    Game g;
    fixture(&g, 6);
    int tail = group_for(&g, TAIL);
    Fish *f = place(&g, 0, tail);
    const Group *a = &g.level->groups[tail];
    f->pos.x += .75f * a->rx * a->scale;
    press(&g, 0);
    CHECK(f->tail && f->active && !g.dying && g.score == 100 && !g.food);
    collide(&g, tail);
    CHECK(g.dying && g.lives == 2);

    fixture(&g, 7);
    collide(&g, group_for(&g, JELLY));
    CHECK(g.stun && g.invuln > g.stun && !g.dying && g.lives == 3);
    CHECK(fabsf(g.player.vx) > 0 && fabsf(g.player.vy) > 0);

    fixture(&g, 10);
    g.tier = 1;
    g.score = 30;
    int puffer = group_for(&g, PUFFER);
    f = place(&g, 0, puffer);
    CHECK(edible(&g, f));
    press(&g, 0);
    CHECK(f->inflated && !edible(&g, f) && g.stun && !g.dying && g.score == 20);

    fixture(&g, 14);
    g.lives = 1;
    collide(&g, group_for(&g, MINE));
    CHECK(heard(&g, SND_MINE) && g.dying && !g.lives);
    idle(&g, g.dying);
    CHECK(g.scene == LOST && !g.fish[0].active);
    press(&g, START);
    CHECK(g.scene == PLAY && g.stage == 14 && g.lives == 3 && g.unlocked[0] == 14);

    fixture(&g, 16);
    collide(&g, group_for(&g, MINE));
    CHECK(g.stun && g.lives == 3 && !g.dying && !g.caught);

    fixture(&g, 15);
    g.score = 40;
    collide(&g, group_for(&g, POISON));
    CHECK(g.score == 30 && g.confused && heard(&g, SND_POISON));
    game_step(&g, (Pad){1, 0, 0});
    CHECK(g.player.vx < 0 && g.player.facing < 0);
    g.score = 5;
    collide(&g, group_for(&g, POISON));
    CHECK(!g.score && !g.food);
    int confusion = g.confused;
    press(&g, DASH);
    CHECK(g.confused == confusion - 19 && !heard(&g, SND_DASH) && !g.dash);

    fixture(&g, STAGES);
    collide(&g, group_for(&g, BOSS));
    CHECK(g.dying && !g.food && g.lives == 2);
}

static void test_fish_hazards(void)
{
    Game g;
    fixture(&g, 7);
    Fish *jelly = place(&g, 0, group_for(&g, JELLY));
    Fish *predator = place(&g, 1, group_for(&g, CHASE));
    jelly->pos.x += 170;
    predator->pos.x += 170;
    press(&g, 0);
    CHECK(predator->dazed && jelly->cooldown && !g.stun);
    predator->pos.x = g.player.x;
    press(&g, 0);
    CHECK(!g.dying && g.lives == 3 && predator->active);

    fixture(&g, 16);
    int group = group_for(&g, SWIM);
    CHECK(g.level->groups[group].limited);
    Fish *mine = place(&g, 0, group_for(&g, MINE));
    Fish *prey = place(&g, 1, group);
    mine->pos.x += 180;
    prey->pos.x = mine->pos.x - 27;
    prey->pos.y = mine->pos.y;
    press(&g, SPECIAL);
    CHECK(mine->pos.vx < 0 && mine->cooldown && heard(&g, SND_MINE));
    CHECK(!prey->active && !g.taken[group] && !g.caught && !g.score);
    g.spawn[group] = 0;
    press(&g, 0);
    CHECK(prey->active && prey->group == group); /* replacement is still allowed */
}

static Fish *open_shell(Game *g, int prize)
{
    int i = group_for(g, g->stage == 20 ? FAST_OYSTER : OYSTER);
    Fish *f = place(g, 0, i);
    f->pearl = prize;
    f->timer = 2 + 2 * g->level->finishFrame;
    f->shellPhase = OPEN;
    return f;
}

static void test_chomps(void)
{
    Game g;
    fixture(&g, 1);
    unsigned seed = g.seed;
    /* Sweep all possible first rolls. Vary just the upper word of the LCG:
       the odd multiplier permutes it, and the output uses its low 15 bits. */
    for (int tier = 0; tier < 3; ++tier) {
        int shown = 0, seen = 0;
        for (unsigned roll = 0; roll < 32768; ++roll) {
            g.chompSeed = roll << 16;
            g.chompCount = 0;
            chomp_bite(&g, 1, g.level->groups[tier].size);
            if (!g.chompCount) continue;
            const Chomp *c = &g.chomps[0];
            CHECK(g.chompCount == 1 && c->frame / 3 == tier);
            CHECK(c->drift >= 0 && c->drift < 1 && fabsf(c->y - g.player.y) <= 15);
            ++shown;
            seen |= 1 << (c->frame % 3);
        }
        CHECK(seen == 7 && shown == (tier == 0 ? 16384 : tier == 1 ? 21300 : 32768));
    }
    CHECK(g.seed == seed);
    /* Three prey in one mouthful force one effect. The largest wins even
       if the player is already fully grown and the last fish is tiny. */
    for (int rank = 0; rank < 3; ++rank) {
        fixture(&g, 1);
        g.tier = 2;
        g.hideHelp = g.muteEffects = 1;
        place(&g, 0, SMALL); place(&g, 1, rank); place(&g, 2, SMALL);
        press(&g, 0);
        CHECK(g.pending == 3 && !g.chompCount);
        idle(&g, g.biteWait - 1);
        CHECK(!g.chompCount);
        press(&g, 0);
        CHECK(g.chompCount == 1 && g.chomps[0].frame / 3 == rank);
        CHECK(g.chomps[0].tick == g.ticks && heard(&g, SND_BITE));
        press(&g, START);
        idle(&g, HZ);
        CHECK(g.scene == PAUSE && g.chomps[0].tick == g.ticks);
        begin_stage(&g, 2, 1);
        CHECK(!g.chompCount);
    }
    fixture(&g, 4);
    Fish *oyster = open_shell(&g, PEARL);
    oyster->timer = HZ;
    /* Include the shell in a fish bite. It must not raise the size rank. */
    for (int i = 1; i < 4; i++) place(&g, i, SMALL);
    idle(&g, 7);
    CHECK(g.pearls == 1 && g.chompCount == 1 && g.chomps[0].frame < 3);
    puts("PASS: nine bite words, 98304 chance rolls, mixed mouthfuls, finish frame, pause and stage reset");
}

static void test_interrupted_bite(void)
{
    Game g;
    /* A shark interrupts the winning bite on the last life. No late award
       may advance the stage or carry zero lives into the next one. */
    fixture(&g, 3);
    g.tier = 2;
    g.food = g.level->goal - 10;
    g.lives = 1;
    place(&g, 0, SMALL);
    press(&g, 0);
    CHECK(g.pending == 1);
    place(&g, 1, group_for(&g, FLYBY))->pos.facing = -1;
    press(&g, 0);
    CHECK(g.dying && !g.lives && !g.pending && !g.biteWait && !g.bite);
    CHECK(g.chompCount == 1 && g.chomps[0].frame / 3 == 2);
    idle(&g, 44);
    CHECK(g.chompCount == 1); /* predator only, no late minnow splat */
    CHECK(g.scene == LOST && g.food == g.level->goal - 10 && !g.caught && !g.score);
    press(&g, ACCEPT);
    CHECK(g.scene == PLAY && g.stage == 3 && g.lives == 3 && !g.pending);

    /* A nonfinal death cancels both a minnow and a pearl. A second attempt
       at the same open shell must give exactly one prize. */
    fixture(&g, 4);
    Fish *shell = open_shell(&g, PEARL);
    shell->timer = 2 * HZ;
    place(&g, 1, SMALL);
    press(&g, 0);
    CHECK(g.pending == 2 && shell->cooldown && !edible(&g, shell));
    place(&g, 2, MEDIUM);
    press(&g, 0);
    CHECK(g.dying && g.lives == 2 && !g.pending && !g.streak);
    CHECK(shell->pearl == PEARL && !shell->cooldown && edible(&g, shell));
    idle(&g, 44);
    CHECK(g.entering && !g.score && !g.food && !g.foodCaught && !g.taken[SMALL]);
    at_rest(&g);
    idle(&g, 7);
    CHECK(!shell->pearl && !g.pending && heard(&g, SND_PEARL));
    idle(&g, 7);
    CHECK(g.score == 50 && g.food == 50 && g.pearls == 1 && g.foodCaught == 1);
    CHECK(g.taken[shell->group] == 1 && !g.caught);
}

static void test_oysters(void)
{
    Game g;
    fixture(&g, 4);
    Fish *f = open_shell(&g, BLACK_PEARL);
    const Group *a = &g.level->groups[f->group];
    CHECK(a->fixed[0][2] && edible(&g, f) && oyster_frame(f) == 4);
    press(&g, 0);
    CHECK(g.pending == 1 && !g.streak && f->cooldown && !edible(&g, f));
    idle(&g, 5);
    CHECK(g.pending == 1 && f->pearl == BLACK_PEARL && !g.score && !g.pearls);
    press(&g, 0);
    CHECK(!g.pending && !f->cooldown && !g.streak && !g.caught);
    CHECK(g.score == 250 && g.food == 250 && g.pearls == 1 && g.tier == 1);
    CHECK(!g.chompCount);
    CHECK(!f->pearl && f->timer == 1 && heard(&g, SND_PEARL) && heard(&g, SND_GROW));
    /* Growth protects against the snap that follows the black pearl. */
    CHECK(!g.dying && g.grow);
    press(&g, 0);
    CHECK(!g.dying && heard(&g, SND_OYSTER) && f->shellPhase == CLOSING);

    /* A regular pearl leaves this player vulnerable to the empty jaws. */
    fixture(&g, 4);
    f = open_shell(&g, PEARL);
    idle(&g, 7);
    CHECK(!g.dying && !g.grow && !f->pearl && f->timer == 1);
    press(&g, 0);
    CHECK(g.dying && heard(&g, SND_OYSTER) && f->shellPhase == CLOSING);
    idle(&g, 3);
    CHECK(f->shellPhase == CLOSED && f->timer >= 2 * HZ && f->timer <= 195);

    fixture(&g, 4);
    f = open_shell(&g, EXTRA_LIFE);
    idle(&g, 7);
    CHECK(g.lives == 4 && !g.pearls && !g.food && !g.score && heard(&g, SND_LIFE));
    /* A larger fish overlapping the jaws holds them open for half a second. */
    Fish *blocker = place(&g, 1, MEDIUM);
    blocker->pos.x += 40;
    oyster_update(&g, f, a);
    CHECK(f->shellPhase == OPEN && f->timer == HZ / 2 && !g.dying);
    blocker->active = 0;
    g.invuln = HZ;
    idle(&g, HZ / 2 - 1);
    Fish *minnow = place(&g, 1, SMALL);
    minnow->pos = body(f->pos.x, f->pos.y + 25, 1);
    press(&g, 0);
    CHECK(f->shellPhase == CLOSING && !g.dying && heard(&g, SND_OYSTER));
    CHECK(!minnow->active && !g.pending && !g.caught && !g.taken[SMALL]);

    for (int stage = 20; stage <= 32; stage += 12) {
        select_stage(&g, 1, stage);
        empty_school(&g);
        g.invuln = 0;
        f = open_shell(&g, PEARL);
        a = &g.level->groups[f->group];
        CHECK(a->limited && !a->fixed[0][2]);
        f->shellPhase = CLOSED;
        f->timer = 1;
        press(&g, 0);
        CHECK(f->shellPhase == OPENING && f->timer == 12 && !g.stun && !g.caught);
        idle(&g, 11);
        CHECK(oyster_frame(f) == 3 && !g.caught);
        press(&g, 0);
        CHECK(f->shellPhase == OPEN && f->timer == (stage == 20 ? 39 : 60));
        CHECK(g.pending == 1 && f->pearl == PEARL && !g.caught && !g.pearls);
        idle(&g, stage == 20 ? 4 : 6);
        CHECK(g.pearls == 1 && !g.food && g.caught == 1 && g.score == 50);
        CHECK(!g.pending && !f->pearl && !f->cooldown && heard(&g, SND_PEARL));
        idle(&g, f->timer - 1);
        CHECK(!g.stun && !g.dying && g.caught == 1);
        press(&g, 0);
        CHECK(f->shellPhase == CLOSING && g.stun && !g.dying && g.lives == 3);
        CHECK(heard(&g, SND_OYSTER));
        idle(&g, 3);
        CHECK(f->shellPhase == EMPTY_SHELL && !edible(&g, f));
    }
}

/* The LCG emits 15-bit fractions. These seeds exercise the samples directly
   below and above the prize thresholds, including the largest possible roll. */
static void test_rewards(void)
{
    Game g;
    fixture(&g, 4);
    g.seed = 20659; CHECK(treasure(&g) == EXTRA_LIFE);  /* 1966 / 32768 */
    g.seed = 10625; CHECK(treasure(&g) == BLACK_PEARL);
    g.seed = 21562; CHECK(treasure(&g) == BLACK_PEARL); /* 4915 / 32768 */
    g.seed = 11528; CHECK(treasure(&g) == PEARL);
    Fish *f = open_shell(&g, NO_PRIZE);
    const Group *a = &g.level->groups[f->group];
    for (int empty = 0; empty <= 1; ++empty) {
        f->shellPhase = CLOSED;
        f->timer = 1;
        g.seed = empty ? 6009 : 16043; /* 19661 or 19660 / 32768 */
        oyster_update(&g, f, a);
        CHECK((f->pearl == NO_PRIZE) == empty);
    }
    g.timed = 1;
    g.seed = 20057; CHECK(treasure(&g) == BLACK_PEARL); /* no lives in timed play */
    begin(&g, 0);
    g.seed = 10022;
    take_star(&g, &g.player, 2);
    CHECK(g.score == 80 && g.stars == 1);
    g.seed = 30091; /* sole jackpot roll, 32767 / 32768 */
    take_star(&g, &g.player, 2);
    CHECK(g.score == 180 && g.stars == 2 && heard(&g, SND_STAR));
    award(&g, NULL, 6000 - g.score);
    CHECK(g.lives == 3 && g.nextLife == 6000);
    award(&g, NULL, 1);
    CHECK(g.lives == 4 && g.nextLife == 12000 && heard(&g, SND_LIFE));
    award(&g, NULL, 6000);
    CHECK(g.lives == 5 && g.nextLife == 24000);
    g.lives = 99;
    award(&g, NULL, 10000000);
    CHECK(g.lives == 99 && g.score == 9999999);
}

static void test_mermaid(void)
{
    Game g;
    for (int run = 0; run < 3; ++run) {
        begin(&g, run == 2);
        g.deaths = run == 1;
        g.food = 990;
        g.tier = 2;
        g.player.x = 200;
        /* The last side swimmer must leave before the bonus can begin. */
        Fish *last = place(&g, 1, SMALL);
        last->pos.x = 610;
        collide(&g, SMALL);
        CHECK(g.scene == FLEE && g.food == g.level->goal);
        press(&g, 0);
        CHECK(g.scene == FLEE && last->pos.x > 610 && !g.mermaidActive);
        for (int i = 0; g.scene == FLEE && i < 3 * HZ; ++i) press(&g, 0);
        CHECK(!last->active);
        if (run) {
            CHECK(g.scene == CLEARING && !g.mermaidActive && !heard(&g, SND_MERMAID));
            continue;
        }
        CHECK(g.scene == MERMAID && heard(&g, SND_MERMAID) && g.mermaidActive);
        CHECK(g.mermaid.x == -150 && g.mermaid.vx == 100 && g.mermaid.y == 250);
        CHECK(g.mermaidSpeed >= 180 && g.mermaidSpeed <= 210);
        press(&g, START);
        idle(&g, HZ);
        CHECK(g.scene == PAUSE && g.mermaidTime == 0);
        press(&g, BACK);
        CHECK(g.scene == MERMAID);
        Body *star = &g.drop[0];
        for (int i = 0; !star->facing && i < 3 * HZ; ++i) {
            CHECK(g.mermaid.x <= 100);
            press(&g, 0);
        }
        CHECK(star->facing && g.mermaid.x > 100 && g.dropTimer == HZ / 2);
        CHECK(near(star->oldx, g.mermaid.x - 30) && g.dropAge[0] == 1);
        CHECK(g.dropMax[0] >= 170 && g.dropMax[0] <= 220);
        CHECK(star->vx <= -.3f * g.mermaid.vx && star->vx >= -.6f * g.mermaid.vx);
        CHECK(near(star->vy, -140 + 280.f / HZ));
        int before = g.score;
        g.player.facing = -1;
        Body mouth = mouth_center(&g);
        g.player.x += star->x - mouth.x;
        g.player.y += star->y - mouth.y;
        press(&g, 0);
        CHECK(!star->facing && g.stars == 1 && heard(&g, SND_STAR));
        CHECK(g.awards.stars == 1);
        CHECK(g.score > before && g.food == g.level->goal && g.bite == 9);
        g.player.x = 600;
        idle(&g, HZ / 2 - 2);
        CHECK(!star->facing);
        press(&g, 0);
        CHECK(star->facing && g.dropTimer == HZ / 2);
        idle(&g, 40);
        CHECK(star->facing && near(star->vy, g.dropMax[0]));
        through_results(&g);
        CHECK(!g.mermaidActive && g.unlocked[0] == 2);
        for (int i = 0; i < MAX_STARS; ++i) CHECK(!g.drop[i].facing);
    }
}

static void test_schools(void)
{
    Game g;
    Fish *f;
    fixture(&g, 5);
    CHECK(g.level->groups[0].school);
    place(&g, 0, 0)->wave = 1;
    place(&g, 1, 0)->wave = 1;
    contact_step(&g);
    CHECK(g.caught == 2 && g.food == 10 && g.score == 510);
    f = place(&g, 0, 0);
    f->wave = 2;
    f->pos.x = g.level->width + 500;
    place(&g, 1, 0)->wave = 2;
    contact_step(&g);
    CHECK(g.caught == 3 && g.score == 515); /* escaped member cancels bonus */

    /* An escape after contact also disqualifies the five queued members. */
    fixture(&g, 5);
    for (int i = 0; i < 6; ++i) place(&g, i, 0)->wave = 1;
    Fish *last = &g.fish[5];
    last->pos.x = WIDTH + 12;
    last->cruise = last->pos.vx = 110;
    press(&g, 0);
    CHECK(g.pending == 5 && last->active);
    idle(&g, 5);
    CHECK(g.pending == 5 && !last->active);
    press(&g, 0);
    CHECK(g.caught == 5 && g.score == 25 && !heard(&g, SND_SCHOOL));

    /* Fleeing fish leave via a separate movement loop after the goal. */
    fixture(&g, 5);
    g.tier = 2;
    g.food = g.level->goal - 10;
    Fish *bite = place(&g, 1, 0);
    bite->wave = 4;
    bite->pos.x += 110;
    last = place(&g, 2, 0);
    last->wave = 4;
    last->pos.x = WIDTH - 5;
    collide(&g, 1);
    CHECK(g.scene == FLEE);
    bite->pos = mouth_center(&g);
    press(&g, 0);
    CHECK(g.pending == 1 && last->active);
    idle(&g, 5);
    CHECK(!last->active);
    press(&g, 0);
    CHECK(g.caught == 2 && g.score == 15 && !heard(&g, SND_SCHOOL));

    fixture(&g, 7);
    int gold = group_for(&g, GOLDEN);
    collide(&g, gold);
    CHECK(g.score == 300 && g.food == 300 && g.tier == 1);
    g.spawn[gold] = 0;
    press(&g, 0);
    CHECK(!g.fish[0].active && g.taken[gold] == 1);
}

static void pickup(Game *g, int sprite)
{
    for (int i = 0; i < g->level->count; ++i) {
        const Group *a = &g->level->groups[i];
        if (a->kind == POWERUP && a->sprite == sprite) {
            collide(g, i);
            CHECK(heard(g, sprite == SPR_LIFE ? SND_LIFE : SND_STAR));
            return;
        }
    }
    CHECK(0 && "missing powerup");
}

static void test_powerups(void)
{
    Game g;
    /* Immediate pickups must not restart the animation of a queued bite. */
    fixture(&g, 3);
    place(&g, 0, SMALL);
    idle(&g, 5);
    CHECK(g.pending == 1 && g.bite == 8 && g.biteWait == 2);
    place(&g, 1, group_for(&g, POWERUP));
    press(&g, 0);
    CHECK(g.stars == 1 && g.bite == 7 && g.biteWait == 1 && !g.food);
    int star_score = g.score;
    press(&g, 0);
    CHECK(g.bite == 6 && g.food == 10 && !g.pending && heard(&g, SND_BITE));
    idle(&g, 6);
    CHECK(g.score == star_score + 10 && g.caught == 1 && g.stars == 1);

    fixture(&g, 8);
    pickup(&g, SPR_LIFE);
    CHECK(g.lives == 4 && !g.caught);
    pickup(&g, SPR_2X);
    CHECK(g.doubleScore && !g.caught);
    pickup(&g, SPR_STAR);
    CHECK(g.score >= 40 && g.score <= 200 && g.score % 40 == 0 && g.caught == 1 && !g.food);
    select_stage(&g, 1, 8);
    empty_school(&g);
    int remaining = g.timeLeft;
    pickup(&g, SPR_LIFE);
    CHECK(g.timeLeft == remaining - 1 + 10 * HZ && g.lives == 3);

    int before = g.timeLeft;
    pickup(&g, SPR_STAR);
    CHECK(g.timeLeft == before - 1 && g.stars == 1 && g.score >= 20);
    select_stage(&g, 1, 4);
    empty_school(&g);
    before = g.timeLeft;
    pickup(&g, SPR_STAR);
    CHECK(g.timeLeft == before - 1 + 3 * HZ && g.stars == 1 && !g.score);

    fixture(&g, 34);
    pickup(&g, SPR_SPEED);
    CHECK(g.boost);
    pickup(&g, SPR_SHIELD);
    CHECK(g.shield && !g.invuln);
    collide(&g, group_for(&g, MINE));
    CHECK(!g.shield && g.invuln && !g.dying && g.lives == 3);
    pickup(&g, SPR_FURY);
    CHECK(g.fury);
    g.invuln = 0; /* isolate Fury from the earlier shield */
    collide(&g, group_for(&g, CHASE));
    CHECK(!g.caught && !g.pending && !g.food && !g.dying && g.fish[0].active);
    collide(&g, group_for(&g, SWIM));
    CHECK(g.caught == 1 && g.food > 0);
    Fish *mine = place(&g, 1, group_for(&g, MINE));
    mine->pos.x -= 200;
    pickup(&g, SPR_STUN);
    CHECK(g.frozen && mine->cooldown && heard(&g, SND_MINE));
    Fish *f = place(&g, 0, group_for(&g, SWIM));
    f->pos.x += 180;
    f->pos.vx = 100;
    float x = f->pos.x;
    idle(&g, g.frozen - 1);
    CHECK(near(f->pos.x, x));
    press(&g, 0);
    CHECK(f->pos.x > x);
    idle(&g, 10 * HZ);
    CHECK(!g.boost && !g.invuln && !g.frozen && !g.fury);
}

/* Supply real stage groups at the mouth. These deterministic checks exercise
   collision, growth, goals and progression independently of steering and AI. */
static void test_achievements(void)
{
    Game g;
    game_init(&g, 77);
    idle(&g, HZ);
    CHECK(!g.awards.ticks && !g.awards.mask && !g.newAwards);
    press(&g, ACCEPT);
    through_map(&g);
    CHECK(!g.awards.ticks);
    empty_school(&g);
    g.awards.ticks = ACH_PLAY_TICKS - 2;
    press(&g, 0);
    press(&g, START);
    idle(&g, HZ);
    CHECK(g.scene == PAUSE && g.awards.ticks == 1079999 && !g.newAwards);
    press(&g, BACK);
    idle(&g, HZ);
    CHECK(g.awards.ticks == 1080000 && g.newAwards == bit(ACH_HOURS));
    CHECK(award_notice(&g) == -1);

    /* Score is a single-run target. Crossing the threshold twice must not
       open a second notification or block the underlying loss dialog. */
    award(&g, NULL, 299999);
    CHECK(!(g.awards.mask & bit(ACH_POINTS)));
    award(&g, NULL, 1);
    CHECK(g.newAwards == (bit(ACH_HOURS) | bit(ACH_POINTS)) && award_notice(&g) == -1);
    press(&g, START);
    CHECK(award_notice(&g) == -1);
    press(&g, NEXT);
    press(&g, ACCEPT);
    CHECK(g.scene == LOST && award_notice(&g) == ACH_HOURS);
    press(&g, NEXT);
    CHECK(award_notice(&g) == ACH_HOURS && !g.choice);
    press(&g, BACK);
    CHECK(g.scene == LOST && award_notice(&g) == ACH_POINTS);
    press(&g, START);
    CHECK(g.scene == LOST && award_notice(&g) == -1);
    press(&g, ACCEPT);
    CHECK(g.scene == TITLE);
    begin_stage(&g, 1, 0);
    CHECK(!g.score && g.awards.ticks == ACH_PLAY_TICKS);
    award(&g, NULL, 300000);
    CHECK(!g.newAwards && (g.awards.mask & bit(ACH_POINTS)));
    fixture(&g, 1);
    award(&g, NULL, 200000);
    begin_stage(&g, 1, 0);
    award(&g, NULL, 100000);
    CHECK(!g.awards.mask);

    /* A real shark only counts at the finish frame. Other prey and bonus
       items must not increment the wrong counter. */
    fixture(&g, 33);
    g.tier = 2;
    g.awards.sharks = g.awards.stars = 999;
    collide(&g, 0);
    CHECK(!g.awards.mask && g.awards.sharks == 999 && g.awards.stars == 999);
    int shark = 4;
    CHECK(g.level->groups[shark].sprite == SPR_SHARK);
    place(&g, 0, shark);
    press(&g, 0);
    CHECK(g.pending && g.awards.sharks == 999);
    idle(&g, g.biteWait);
    CHECK(g.awards.sharks == 1000 && g.newAwards == bit(ACH_SHARKS));
    collide(&g, shark);
    pickup(&g, SPR_STAR);
    pickup(&g, SPR_STAR);
    CHECK(g.awards.sharks == 1000 && g.awards.stars == 1000);
    CHECK(g.newAwards == (bit(ACH_SHARKS) | bit(ACH_STARS)) && award_notice(&g) == -1);
    g.foodBank = 9999;g.foodCaught = 1;
    stage_clear(&g);
    unsigned ticks = g.awards.ticks;
    idle(&g, 4 * HZ);
    CHECK(g.awards.ticks == ticks && g.scene == SAVER && award_notice(&g) == ACH_SHARKS);
    dismiss_awards(&g);
    CHECK(g.scene == SAVER && !g.newAwards && (g.awards.mask & bit(ACH_FANATIC)));
    press(&g, ACCEPT);
    CHECK(g.scene == CLEARED);

    fixture(&g, 1);
    g.foodBank = 8999;
    bank_awards(&g);
    CHECK(!g.newAwards);
    g.foodCaught = 1;
    results(&g);
    CHECK(g.foodBank == 9000 && award_notice(&g) == ACH_FANATIC);
    dismiss_awards(&g);
    begin_stage(&g, 2, 1);
    g.foodBank = 39999;
    bank_awards(&g);
    CHECK(!g.newAwards);
    g.foodCaught = 1;
    results(&g);
    CHECK(g.foodBank == 40000 && g.newAwards == bit(ACH_BANK));
    dismiss_awards(&g);

    /* Reaching the final stage, then timing out, earns neither final award. */
    select_stage(&g, 1, STAGES);
    g.timeLeft = 1;
    press(&g, 0);
    through_results(&g);
    CHECK(g.scene == LOST && !g.awards.mask && !g.newAwards);
    puts("PASS: achievements gallery, play clock, single-run score, sharks, stars, Food Bank and queued notices");
}

static void clear_bonus(Game *g)
{
    const Stage *s = g->level;
    int caught = 0;
    for (int i = 0; i < s->count; ++i) {
        const Group *a = &s->groups[i];
        if (!a->limited) continue;
        for (int j = 0; j < a->pool; ++j) {
            Fish *f = place(g, 0, i);
            if (a->kind == OYSTER || a->kind == FAST_OYSTER) {
                CHECK(j < PLACEMENTS && a->fixed[j][0] && !a->fixed[j][2]);
                f->shellPhase = OPEN;
                f->timer = 9;
                f->pearl = PEARL;
                f->wave = j;
            }
            if (a->kind == PUFFER) f->cooldown = 20; /* between inflations */
            CHECK(edible(g, f));
            contact_step(g);
            ++caught;
            CHECK(g->caught == caught && g->taken[i] == j + 1);
            CHECK(g->scene == (caught < s->goal ? PLAY : CLEARING));
        }
    }
    CHECK(caught == s->goal && !g->food && !g->tier);
    CHECK(g->bonusPoints == g->timeLeft * 50 / HZ);
}

static void clear_normal(Game *g)
{
    const Stage *s = g->level;
    int prey = -1;
    for (int tier = 0; tier < 3; ++tier) {
        CHECK(g->tier == tier && g->scene == PLAY);
        prey = -1;
        for (int i = 0; i < s->count; ++i) {
            const Group *a = &s->groups[i];
            if (a->kind <= FLYBY && a->size < s->size[tier] &&
                a->cap[tier] && !a->limited && a->food > 0) {
                prey = i;
                break;
            }
        }
        CHECK(prey >= 0);
        if (s->finale) {
            Fish boss = {.group = group_for(g, BOSS)};
            CHECK(edible(g, &boss) == (tier == 2));
        }
        while (g->food < s->threshold[tier]) {
            int previous = g->food;
            collide(g, prey);
            CHECK(g->food > previous && g->timeLeft > 0);
        }
        if (tier < 2) CHECK(heard(g, SND_GROW));
    }
    if (s->finale) {
        CHECK(g->scene == PLAY && g->food == s->goal);
        collide(g, group_for(g, BOSS));
    }
    CHECK(g->scene == FLEE);
}

static void test_campaign(int timed)
{
    static const int goals[] = {38, 40, 40, 54, 6, 48, 25, 16, 60, 40};
    int bonus = 0, groups = 0, fixed = 0, score = 0, carry = 0;
    Game g;
    select_stage(&g, timed, 1);
    for (int n = 1; n <= STAGES; ++n) {
        const Stage *s = stage_at(n);
        CHECK(g.scene == PLAY && g.stage == n && g.level == s && s->finale == (n == STAGES));
        CHECK(g.timeLeft == (s->bonus ? 0 : carry) + s->seconds * HZ && g.timed == timed);
        CHECK(g.banked == (s->bonus ? carry : 0));
        CHECK(g.score == score && !g.caught && !g.food && !g.tier);
        CHECK(g.unlocked[timed] == (unsigned)n && g.unlocked[!timed] == 1);
        groups += s->count;
        for (int i = 0; i < MAX_FISH; ++i) {
            Fish *f = &g.fish[i];
            if (!f->active) continue;
            const Group *a = &s->groups[f->group];
            if (a->kind == OYSTER || a->kind == FAST_OYSTER) {
                CHECK(f->wave >= 0 && f->wave < PLACEMENTS);
                CHECK(f->pos.x == a->fixed[f->wave][0] && f->pos.y == a->fixed[f->wave][1]);
                ++fixed;
            }
        }
        empty_school(&g);
        if (s->bonus) {
            CHECK(bonus < 10 && s->goal == goals[bonus]);
            ++bonus;
            clear_bonus(&g);
        } else clear_normal(&g);
        through_results(&g);
        for (int chapter = 0; chapter < 5; chapter++)
            CHECK(!!(g.awards.mask & bit(ACH_ANDY + chapter)) == (n >= (chapter + 1) * 8));
        CHECK(!!(g.awards.mask & bit(ACH_TIMED)) == (timed && n == STAGES));
        CHECK(g.score > score);
        CHECK(g.unlocked[timed] == (unsigned)(n == STAGES ? n : n + 1));
        CHECK(g.unlocked[!timed] == 1);
        score = g.score;
        carry = timed ? g.timeLeft : 0;
        press(&g, ACCEPT);
        if (n < STAGES) through_map(&g);
        else { CHECK(g.scene == DONE); press(&g,ACCEPT); }
    }
    CHECK(bonus == 10 && groups == 343 && fixed == 45);
    CHECK(g.scene == TITLE && g.unlocked[timed] == STAGES);
    printf("%s: 40 fixture clears, 10 bonuses, score %d\n", timed ? "Time Attack" : "Adventure", score);
}

static void test_random(void)
{
    Game g;
    uint32_t state = 781;
    for (int run = 0; run < 2 * STAGES; ++run) {
        select_stage(&g, run / STAGES, run % STAGES + 1);
        for (int i = 0; i < 1250; ++i) {
            state = state * 1664525u + 1013904223u;
            unsigned key = (state & 31) == 0 ? DASH : (state & 63) == 1 ? SPECIAL : 0;
            if (g.scene != PLAY) key = ACCEPT;
            game_step(&g, pad_decode((state >> 16) & 255, state >> 24, 0, 0, key));
            const Stage *s = g.level;
            CHECK(g.tier >= 0 && g.tier <= 2 && g.lives >= 0 && g.lives <= 99);
            CHECK(g.score >= 0 && g.score <= 9999999 && g.food >= 0 && g.timeLeft >= 0);
            CHECK(g.camera >= 0 && g.camera <= s->height - VIEW_H);
            CHECK(g.camX >= 0 && g.camX <= s->width - WIDTH);
            CHECK(g.player.x >= 0 && g.player.x <= s->width && g.player.y <= s->height);
            CHECK(g.player.y >= 0 || (g.entering && g.player.y >= -50 - 1.2f * s->halfHeight));
            CHECK(isfinite(g.player.vx) && isfinite(g.player.vy));
            for (int j = 0; j < MAX_FISH; ++j) {
                const Fish *f = &g.fish[j];
                if (!f->active) continue;
                CHECK(f->group >= 0 && f->group < s->count);
                CHECK(isfinite(f->pos.x) && isfinite(f->pos.y));
                CHECK(isfinite(f->pos.vx) && isfinite(f->pos.vy));
            }
        }
    }
}

int main(int argc, char **argv)
{
    CHECK(levels_load(argc > 1 ? argv[1] : "dist/FeedingFrenzy/levels.bin"));
    CHECK(!stage_at(0) && !stage_at(41));
    test_pad();
    test_motion();
    test_scenes_and_dash();
    test_arrivals();
    test_entrance();
    test_bite();
    test_chomps();
    test_prey_tiers();
    test_growth_contact();
    test_food_and_bonus();
    test_lives_and_time();
    test_navigation();
    test_title_options();
    test_pause_choices();
    test_stage_choices();
    test_game_over_choices();
    test_special();
    test_hazards();
    test_fish_hazards();
    test_interrupted_bite();
    test_oysters();
    test_rewards();
    test_mermaid();
    test_schools();
    test_powerups();
    test_achievements();
    test_campaign(0);
    test_campaign(1);
    test_random();
    puts("PASS: 65536 stick pairs, motion, menus, arrivals, bite timing, prey tiers, growth, scoring, retries, hazards, powers, oysters, mermaid, bonuses and 100000 random steps");
    return 0;
}
