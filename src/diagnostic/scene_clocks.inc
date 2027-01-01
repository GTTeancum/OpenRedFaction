#ifndef RF_SCENE_CLOCKS_INC
#define RF_SCENE_CLOCKS_INC
/* Clocks on walls and desks go: 40fca0 keeps the props whose class "is_clock",
 * 411160 draws three hands on each (4111a0). Include after scene_decals.inc,
 * whose pictures it shares. */
static uint32_t scene_clock_images[3]; /* index+1 in the decal pictures */
uint32_t rf_scene_clocks[2]; /* clocks in the level, hands drawn */
static void scene_clocks_open(rf_vpp *maps,uint32_t map_count)
{
    static const char *const names[3]={"clock_seconds.tga","clock_minutes.tga","clock_hours.tga"};uint32_t i;
    memset(scene_clock_images,0,sizeof(scene_clock_images));memset(rf_scene_clocks,0,sizeof(rf_scene_clocks));
    if(!scene_decals || !campaign_clutter_bodies)return;
    for(i=0;i<campaign_clutter_records.count;i++)if(campaign_clutter_bodies[i] && campaign_clutter_bodies[i]->state.definition &&
        (campaign_clutter_bodies[i]->state.definition->flags&0x100u))++rf_scene_clocks[0];
    if(rf_scene_clocks[0])for(i=0;i<3;i++)scene_clock_images[i]=scene_decal_image(names[i],maps,map_count);
}
static int scene_clocks_draw(scene_stream *s,rf_scene_particle_sink sink,void *context)
{
    rf_particle_vertex_environment e={0};uint32_t i,hand,k;int status;
    if(!rf_scene_clocks[0] || !scene_decals || !campaign_clutter_bodies || !sink)return RF_OK;
    e.rgba=0xffffffffu;e.vertex_color=e.vertex_alpha=1;e.depth_scale=e.reciprocal_scale=s->particle_camera.view.scale[2];e.uv_scale[0]=e.uv_scale[1]=1;
    for(i=0;i<campaign_clutter_records.count;i++) {
        const rf_clutter_base_owner *o=campaign_clutter_bodies[i];uint32_t room;
        if(!o || !o->state.definition || !(o->state.definition->flags&0x100u) || (o->state.flags&(2u|0x4000u)))continue;
        room=o->state.first_word?o->state.first_word-1:UINT32_MAX;
        if(room<s->visibility.state.count && !s->visibility.state.rooms[room].visible)continue; /* port: 411160 asks nothing */
        for(hand=0;hand<3;hand++)if(scene_clock_images[hand] && scene_clock_images[hand]<=scene_decals->image_count) {
            float points[4][3],uv[4][2];rf_particle_billboard_vertex q[4];rf_particle_screen_polygon polygon={0};rf_particle_draw_vertex vertices[12];
            status=rf_clutter_clock_hand(o->state.position,o->matrix,o->attachment.radius,(float)campaign_blackout_now*.001f,hand,points,uv);if(status)return status;
            for(k=0;k<4;k++){memcpy(q[k].position,points[k],12);memcpy(q[k].uv,uv[k],8);}
            status=rf_particle_world_quad(&s->particle_camera,q,&polygon);if(status)return status;if(polygon.count<3)continue;
            for(k=0;k<polygon.count;k++){status=rf_particle_vertex_encode(&e,polygon.vertices+k,vertices+k);if(status)return status;}
            status=sink(context,vertices,polygon.count,scene_decals->images+scene_clock_images[hand]-1,RF_PARTICLE_NORMAL_MODE);if(status)return status;
            ++rf_scene_clocks[1];
        }
    }
    return RF_OK;
}
#endif
