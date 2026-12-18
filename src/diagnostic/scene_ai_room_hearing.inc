#ifndef RF_SCENE_AI_ROOM_HEARING_INCLUDED
#define RF_SCENE_AI_ROOM_HEARING_INCLUDED
/* Room limits on hearing, from 408280 (4083a5..4083f4):
 *  - a listener holding the rail gun (entity+0x2a4 == 872124, set by 4c6570
 *    from "rail_gun") skips the room test;
 *  - otherwise the listener's room (entity+0, read by 40a490) must exist and
 *    have byte +0x160 set. That byte is the room-visible flag: 4d2f80 clears
 *    it before the player-view pass and the portal walk 4d4860 sets it on
 *    every room reached from the player's camera. So only characters in rooms
 *    the player's view currently reaches can hear;
 *  - with react set and a source entity, a listener in the source entity's
 *    room hears from up to 1000 (0x447a0000) instead of the given radius.
 * The visible flags come from the last rendered view (the original also reads
 * the previous render's flags). Without a view yet, no listener is refused. */
static const rf_level_visibility *scene_hearing_view;
uint32_t rf_scene_room_hearing[4]; /* admitted, refused: no room, refused: room not in view, same-room widened */
static void scene_hearing_view_set(const rf_level_visibility *view){scene_hearing_view=view;}
/* source_room is 1-based (rf_entity_room_state.room), 0 when the source is
 * not an entity or its room is unknown. Returns 1 and the radius to use. */
static uint32_t scene_hearing_admits(const campaign_npc_body *o,uint32_t source_room,uint32_t react,
    float radius,float *effective)
{
    uint32_t room=o->room.room;const rf_visibility *v;
    *effective=radius;
    if(campaign_rail_id<0||o->view.weapons[0]!=campaign_rail_id) {
        if(!room){++rf_scene_room_hearing[1];return 0;}
        v=scene_hearing_view?&scene_hearing_view->state:NULL;
        if(v&&v->rooms&&v->count&&(room-1>=v->count||!v->rooms[room-1].visible)){++rf_scene_room_hearing[2];return 0;}
    }
    if(react&&source_room&&room==source_room){*effective=1000.f;++rf_scene_room_hearing[3];}
    ++rf_scene_room_hearing[0];return 1;
}
static uint32_t scene_hearing_player_room(void)
{extern rf_entity_room_state rf_scene_actor_room_state;return rf_scene_actor_room_state.room;}
#endif
