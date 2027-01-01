#ifndef RF_SCENE_FOG_INCLUDED
#define RF_SCENE_FOG_INCLUDED
/* Distance fog of the view being drawn (431d1c..431f5b). A camera under the
 * surface of a liquid sees only as far as the liquid's visibility, in the
 * liquid's colour; otherwise the level's own fog applies, which Fog_State can
 * take away and bring back. The original fogs by view distance alone: near is
 * read and kept but its vertex fog (52fc70) starts at the eye. */
rf_scene_fog_state rf_scene_fog;
static rf_level_fog scene_fog_level;
static void scene_fog_command(void *context,uint32_t on)
{(void)context;rf_level_fog_state(&scene_fog_level,on);}
static void scene_fog_close(scene_stream *s)
{
    memset(&rf_scene_fog,0,sizeof(rf_scene_fog));memset(&scene_fog_level,0,sizeof(scene_fog_level));
    if(s){free(s->liquid_views);s->liquid_views=NULL;}
}
static int scene_fog_open(scene_stream *s,const rf_level *level)
{
    uint32_t i,wet=0;int status;
    scene_fog_close(s);
    if(level){status=rf_level_fog_read(level,&scene_fog_level);
        if(status==RF_NOT_FOUND||status==RF_RANGE||status==RF_FORMAT)memset(&scene_fog_level,0,sizeof(scene_fog_level));
        else if(status)return status;}
    for(i=0;s->liquid_rooms&&i<s->swim_room_count;i++)wet|=isfinite(s->liquid_rooms[i].depth);
    if(!wet)return RF_OK;
    s->liquid_views=calloc(s->swim_room_count,sizeof(*s->liquid_views));if(!s->liquid_views)return RF_RANGE;
    for(i=0;i<s->swim_room_count;i++)if(isfinite(s->liquid_rooms[i].depth)) {
        status=rf_liquid_view_read(s->geometry,i,s->liquid_views+i);if(status)return status;
    }
    return RF_OK;
}
static uint32_t scene_fog_room=UINT32_MAX; /* the eye's */
static void scene_fog_view(const scene_stream *s,uint32_t room,const float position[3])
{
    rf_scene_fog_state next={0};uint32_t wet=s->liquid_views&&room<s->swim_room_count;
    next.active=rf_view_fog_select(&scene_fog_level,wet?s->liquid_rooms+room:NULL,wet?s->liquid_views+room:NULL,
        position[1],next.color,&next.far_distance);
    rf_scene_fog=next;scene_fog_room=room;
}
#endif
