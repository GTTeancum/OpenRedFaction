/* Original-versus-port check for distance and underwater fog (tools/verify_view_fog.py). */
#include "rf/level.h"
#include "rf/liquid_damage.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
int main(void)
{
    struct {unsigned char level_color[4];float level_near,level_far;uint32_t switches,count;
        uint32_t wet;unsigned char room_color[4];float visibility,minimum_y,depth,eye_y;} in;
    struct {uint32_t kind;unsigned char color[4];float distance;} out;
#ifdef _WIN32
    _setmode(_fileno(stdin),_O_BINARY);_setmode(_fileno(stdout),_O_BINARY);
#endif
    while(fread(&in,sizeof(in),1,stdin)==1) {
        /* The settings section as in a level file: name, hardness, light, fog. */
        unsigned char section[64]={5,0,'a','.','t','g','a',55,0,0,0,1,2,3,255,1},rooms[128]={0};uint32_t i,at=0;
        static rf_level level;static rf_vpp unread;rf_level_fog fog;rf_geometry g={0};rf_liquid_rooms list={0};rf_liquid_view view;const rf_liquid_view *seen=NULL;
        memcpy(section+16,in.level_color,4);memcpy(section+20,&in.level_near,4);memcpy(section+24,&in.level_far,4);
        memset(&level,0,sizeof(level));level.version=180;level.archive=&unread;
        if(rf_level_override_section(&level,0x900,section,28)||rf_level_fog_read(&level,&fog))return 1;
        if(fog.near_distance!=in.level_near)return 2;
        for(i=0;i<in.count;i++)rf_level_fog_state(&fog,in.switches>>i&1u);
        memcpy(rooms+8,&in.minimum_y,4);rooms[32]=(unsigned char)in.wet;rooms[40]=3;
        memcpy(rooms+45,&in.depth,4);memcpy(rooms+49,in.room_color,4);rooms[53]=4;memcpy(rooms+59,&in.visibility,4);
        g.data=rooms;g.bytes=sizeof(rooms);g.rooms=1;g.room_offsets=&at;
        if(rf_liquid_rooms_open(&g,64,&list))return 3;
        if(in.wet){if(rf_liquid_view_read(&g,0,&view))return 4;seen=&view;}
        else if(rf_liquid_view_read(&g,0,&view)!=RF_NOT_FOUND)return 5;
        memset(&out,0,sizeof(out));
        out.kind=rf_view_fog_select(&fog,list.items,seen,in.eye_y,out.color,&out.distance);
        rf_liquid_rooms_close(&list);
        if(fwrite(&out,sizeof(out),1,stdout)!=1)return 6;
    }
    return 0;
}
