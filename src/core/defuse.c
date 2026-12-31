#include "rf/defuse.h"
#include <string.h>

const char *const rf_defuse_picture_names[RF_DEFUSE_PICTURES]={
    "BOMBBACKGROUND.tga","bomb_defuse_red_glow.tga","bomb_defuse_green_glow.tga","bomb_defuse_door.tga",
    "bomb_defuse_digit_small_0.tga","bomb_defuse_digit_small_1.tga","bomb_defuse_digit_small_2.tga",
    "bomb_defuse_digit_small_3.tga","bomb_defuse_digit_small_4.tga","bomb_defuse_digit_small_5.tga",
    "bomb_defuse_digit_small_6.tga","bomb_defuse_digit_small_7.tga","bomb_defuse_digit_small_8.tga",
    "bomb_defuse_digit_small_9.tga","bomb_defuse_digit_colon.tga","bomb_defuse_digit_period.tga",
    "updull.tga","rightdull.tga","leftdull.tga","downdull.tga",
    "upbright.tga","rightbright.tga","leftbright.tga","downbright.tga",
    "bomb_up.tga","bomb_right.tga","bomb_left.tga","bomb_down.tga"};
void rf_defuse_open(rf_defuse_state *state,uint32_t difficulty,uint32_t seed)
{
    static const float seconds[4]={62.34f,46.77f,41.03f,30.26f};uint32_t i;
    memset(state,0,sizeof(*state));
    state->seconds=seconds[difficulty<4?difficulty:1];state->door=193;
    for(i=0;i<RF_DEFUSE_SYMBOLS;i++) {
        seed=seed*UINT32_C(0x343fd)+UINT32_C(0x269ec3); /* 57312d */
        state->solution[i]=(uint8_t)(((seed>>16&0x7fffu)*100u>>15)%4u);
    }
}
uint32_t rf_defuse_step(rf_defuse_state *state,uint32_t pressed,float seconds)
{
    static const float cues[RF_DEFUSE_CUES]={30,10,.001f}; /* 597694, 5976a4, 5976b4 */
    uint32_t events=0,i;
    if(state->solved){}
    else if(state->expired) {
        if(state->whited) {
            state->white=(float)(state->white-(double)seconds*85);
            if(state->white<0){state->white=0;events|=RF_DEFUSE_EVENT_FADED;}
        } else {
            double white=(double)seconds*424.99997f+state->white;
            state->white=(float)white;
            if(state->white>255){state->white=255;state->whited=1;events|=RF_DEFUSE_EVENT_KILL;}
        }
    } else {
        if(!state->door_moving && pressed<RF_DEFUSE_NONE) {
            if(state->solution[(state->inner?4:0)+state->progress]==pressed) {
                events|=RF_DEFUSE_EVENT_RIGHT;++state->progress;
                if(!state->inner && state->progress==4) {
                    state->inner=state->door_moving=1;state->progress=0;events|=RF_DEFUSE_EVENT_DOOR;
                } else if(state->inner && state->progress==7){state->solved=1;events|=RF_DEFUSE_EVENT_SOLVED;}
            } else {state->progress=0;events|=RF_DEFUSE_EVENT_WRONG;}
        }
        state->seconds-=seconds;
        if(state->seconds<0){state->seconds=0;state->expired=1;events|=RF_DEFUSE_EVENT_EXPIRED;}
        for(i=0;i<RF_DEFUSE_CUES;i++)if(!(state->cued>>i&1u) && state->seconds<cues[i]) {
            state->cued|=1u<<i;events|=RF_DEFUSE_EVENT_CUE<<i;
        }
    }
    if(state->door_moving) {
        state->door=(float)((double)seconds*100+state->door);
        if(state->door>293){state->door=293;state->door_moving=0;}
    }
    return events;
}
/* 43bb34..43c84a at 640x480, where the panel was authored at 640x448. */
static void put(rf_defuse_item *item,uint32_t picture,uint32_t sized,const uint32_t sizes[RF_DEFUSE_PICTURES][2],float x,float y)
{
    const float tall=(float)(480*(double).0022321429f);
    item->picture=picture;item->x=(int32_t)x;item->y=(int32_t)((double)y*tall);
    item->source_width=(int32_t)sizes[sized][0];item->source_height=(int32_t)sizes[sized][1];
    item->width=item->source_width;item->height=(int32_t)((double)item->source_height*tall);
}
uint32_t rf_defuse_compose(const rf_defuse_state *state,uint32_t held,
    const uint32_t sizes[RF_DEFUSE_PICTURES][2],rf_defuse_item items[RF_DEFUSE_ITEMS])
{
    static const float outer[4]={271,346,419,492},digits[8]={292,317,348,373,405,430,463,488};
    static const float buttons[4][2]={{386,322},{426,344},{344,344},{387,366}};
    uint32_t n=0,i,value[8]={0};int32_t minutes,whole,hundredths;double left;
    if(state->whited)return 0;
    put(items+n,RF_DEFUSE_BACKGROUND,RF_DEFUSE_BACKGROUND,sizes,0,0);
    items[n].width=640;items[n].height=(int32_t)(448*(double)(float)(480*(double).0022321429f));
    items[n].source_width=640;items[n++].source_height=448;
    if(state->inner) {
        for(i=0;i<4;i++)put(items+n++,RF_DEFUSE_DULL+state->solution[i],RF_DEFUSE_DULL,sizes,outer[i],120);
        for(i=0;i<state->progress;i++)
            put(items+n++,RF_DEFUSE_BRIGHT+state->solution[4+i],RF_DEFUSE_BRIGHT,sizes,(float)(276+35*i),230);
    } else for(i=0;i<state->progress;i++)
        put(items+n++,RF_DEFUSE_BRIGHT+state->solution[i],RF_DEFUSE_BRIGHT,sizes,outer[i],120);
    i=state->progress?RF_DEFUSE_GREEN_GLOW:RF_DEFUSE_RED_GLOW;put(items+n++,i,i,sizes,78,130);
    minutes=(int32_t)state->seconds/60;left=state->seconds-(double)minutes*60;
    whole=(int32_t)left;hundredths=(int32_t)((left-whole)*100);
    value[2]=(uint32_t)minutes/10;value[3]=(uint32_t)minutes%10;value[4]=(uint32_t)whole/10;value[5]=(uint32_t)whole%10;
    value[6]=(uint32_t)hundredths/10;value[7]=(uint32_t)hundredths%10;
    for(i=0;i<8;i++)put(items+n++,RF_DEFUSE_DIGIT+value[i],RF_DEFUSE_DIGIT,sizes,digits[i],61);
    put(items+n++,RF_DEFUSE_COLON,RF_DEFUSE_COLON,sizes,341,61);
    put(items+n++,RF_DEFUSE_COLON,RF_DEFUSE_COLON,sizes,398,61);
    put(items+n++,RF_DEFUSE_PERIOD,RF_DEFUSE_COLON,sizes,455,61);
    if(held<RF_DEFUSE_NONE)put(items+n++,RF_DEFUSE_BUTTON+held,RF_DEFUSE_BUTTON,sizes,buttons[held][0],buttons[held][1]);
    put(items+n++,RF_DEFUSE_DOOR,RF_DEFUSE_DOOR,sizes,244,state->door);
    return n;
}
