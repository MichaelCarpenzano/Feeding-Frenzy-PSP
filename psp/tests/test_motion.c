/* Exercise analog input and dash physics directly. */
#include "../src/game.c"
#include <assert.h>
#include <stdio.h>

static void test_stick(void){
    Stage s={.accel=550,.speed=345,.drag=7,.fluid=.0001f};
    Body p={.facing=-1};
    for(int raw=128;raw<=255;raw++){
        Pad stick=motion_stick(&s,pad_decode(raw,128,0,0,0));
        Body fresh={0};
        motion_velocity(&fresh,&s,stick,1.f/HZ,1.1f,s.speed,0);
        assert((fresh.vx>0)==(raw>=149));
        assert(fresh.vy==0&&fresh.vx>=p.vx);
        p.vx=fresh.vx;
    }
    /* Stage 1, first dash at rest. Last point is full drag. */
    static const float speeds[]={379.5f,368.0789f,357.1274f,346.6127f,
                                 336.5049f,326.777f,317.4039f,299.3219f};
    p.vx=0;
    motion_dash(&p,(Pad){0},s.speed);
    for(int i=0;i<8;i++){
        motion_velocity(&p,&s,(Pad){0},1.f/HZ,1.1f,s.speed,i<7);
        assert(fabsf(p.vx+speeds[i])<.001f);
    }
}

int main(void){
    test_stick();
    return 0;
}
