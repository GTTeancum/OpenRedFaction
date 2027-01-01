#ifndef RF_SCENE_DRILLER_VIEWS_INC
#define RF_SCENE_DRILLER_VIEWS_INC
/* The Driller has no second weapon. Each pull of alternate fire turns its
 * cameras on instead: left, rear, right and the front again (4a6453, 4a8630),
 * from the places view_left, view_rear and view_right of its own model
 * (4a8690). The cockpit goes along (4a8758). Getting out keeps the choice, a
 * new player starts at the front (4a8670). A model without the place keeps the
 * front view.
 * Include after scene_driller_player_adapter.inc; one driver. */
static struct {uint32_t view,held,shown;float pose[12];} scene_driller_views; /* player+10c4 */
uint32_t rf_scene_driller_views[2]; /* turns, current view */
static void scene_driller_views_reset(void)
{memset(&scene_driller_views,0,sizeof(scene_driller_views));memset(rf_scene_driller_views,0,sizeof(rf_scene_driller_views));}
static void scene_driller_views_tick(uint32_t driving,uint32_t held,const float position[3])
{
    if(driving && held && !scene_driller_views.held) {
        scene_driller_views.view=(scene_driller_views.view+1)&3;
        rf_scene_driller_views[1]=scene_driller_views.view;++rf_scene_driller_views[0];
        combat_sound("Camera Change",position);
    }
    scene_driller_views.held=held;
}
static int scene_driller_views_camera(const rf_static_model_tags *tags,const float body[3],const float basis[9],
    float position[3],float orientation[3][3])
{
    static const char *const names[4]={"","view_left","view_rear","view_right"};int32_t tag;int status;
    scene_driller_views.shown=0;
    if(!scene_driller_views.view || rf_static_model_tags_find(tags,
        (rf_model_name){names[scene_driller_views.view],(uint32_t)strlen(names[scene_driller_views.view])},&tag))return RF_OK;
    status=rf_static_model_tag_place(tags,tag,basis,body,scene_driller_views.pose);if(status)return status;
    memcpy(position,scene_driller_views.pose+9,12);memcpy(orientation,scene_driller_views.pose,36);
    scene_driller_views.shown=1;return RF_OK;
}
#endif
