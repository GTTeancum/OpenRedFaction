#include "rf/weapon_scope.h"
#include "rf/weapon.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);return 1;}}while(0)
#define STEP(a,s,l) rf_weapon_scope_step(&state,a,s,l,0,1/60.f,90,&out)
int main(void)
{
    rf_weapon_scope state={0},before;rf_weapon_scope_result out,prior;uint32_t i;float kept;
    CHECK(!STEP(0,1,1));CHECK(!out.active && out.horizontal_fov==90 && out.projection_scale==1);
    CHECK(!STEP(1,1,1));CHECK(out.active && out.changed && out.sound==RF_WEAPON_SCOPE_START && state.zoom==1 && out.look_scale==1);
    for(i=0;i<20;i++)CHECK(!STEP(1,1,1) && out.active && !out.changed && !out.sound);
    CHECK(fabsf(state.zoom-6)<.001f && fabsf(out.horizontal_fov-15)<.01f && fabsf(out.look_scale-1/(5/11.f*30))<.0001f);
    CHECK(fabsf(out.projection_scale-7.5958f)<.01f);
    kept=state.zoom;CHECK(!STEP(0,1,1) && out.active && out.sound==RF_WEAPON_SCOPE_STOP && state.zoom==kept);
    CHECK(!STEP(1,1,1) && out.active && out.sound==RF_WEAPON_SCOPE_START && state.closing && state.zoom<kept); /* backs out */
    CHECK(!STEP(0,1,1) && out.active);CHECK(!STEP(0,1,1) && out.active);
    CHECK(!STEP(0,1,1) && !out.active && out.changed && out.sound==RF_WEAPON_SCOPE_STOP && state.zoom==0);
    CHECK(!STEP(1,1,1));for(i=0;i<100;i++)CHECK(!STEP(1,1,1));CHECK(state.zoom==12 && fabsf(out.horizontal_fov-7.5f)<.001f);
    CHECK(!STEP(1,0,1));CHECK(!out.active && out.changed && out.sound==RF_WEAPON_SCOPE_STOP);
    CHECK(!STEP(1,1,1));CHECK(!out.active);
    CHECK(!STEP(0,1,1));CHECK(!rf_weapon_scope_step(&state,1,1,1,1,1/60.f,90,&out) && !out.active); /* reloading */
    CHECK(!STEP(0,1,1));CHECK(!STEP(1,1,1));CHECK(out.active);
    CHECK(!STEP(1,1,0));CHECK(!out.active && out.changed);
    CHECK(!STEP(1,1,1));CHECK(!out.active);
    before=state;prior=out;
    CHECK(rf_weapon_scope_step(&state,0,1,1,0,NAN,90,&out)==RF_RANGE);
    CHECK(!memcmp(&state,&before,sizeof(state)) && !memcmp(&out,&prior,sizeof(out)));
    puts("scope closes in while held, stays, backs out and resets on switch/death");return 0;
}
