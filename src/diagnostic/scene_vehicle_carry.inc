#ifndef RF_SCENE_VEHICLE_CARRY_INCLUDED
#define RF_SCENE_VEHICLE_CARRY_INCLUDED
/* Runtime half of scene_vehicle_carry_level.inc: export on the way out, seat
 * the player on arrival, and the save wrapper. Include after the runtime. */
static void scene_vehicle_ai_player_sync(scene_stream *,uint32_t);
static int32_t *scene_vehicle_carry_reserve(scene_stream *s,uint32_t profile,uint32_t secondary)
{
    if(profile==5)return secondary?&s->fighter_weapon.rocket_reserve:&s->fighter_weapon.primary_reserve;
    if(profile==4)return secondary?NULL:&s->submarine_weapon.reserve;
    if(profile==2||profile==3)return secondary?(profile==2?&s->apc_secondary.reserve:NULL):&s->apc_primary.reserve;
    return NULL;
}
static void scene_vehicle_carry_export(scene_stream *s)
{
    scene_driller_runtime *r=s?s->driller_runtime:NULL;scene_vehicle_carry_state v={0};int32_t *ammo;
    scene_vehicle_carry_exported=0;
    if(!r||!r->entry.session.active||!r->entry.host.alive||scene_jeep_npc_gunner_active(&r->entry)||
       r->damage.damage.destroyed||campaign_player_damage.state.effects.health<=0)return;
    v.profile=rf_scene_vehicle_enabled;if(!scene_vehicle_carry_class(v.profile))return;
    v.locked=!!(r->entry.view.flags_814&0x80u);
    memcpy(v.position,r->physics.state.position,12);memcpy(v.basis,r->physics.state.orientation,36);
    memcpy(v.velocity,r->physics.state.velocity,12);
    v.health=r->damage.damage.state.effects.health;v.armor=r->damage.damage.state.effects.armor;
    ammo=scene_vehicle_carry_reserve(s,v.profile,0);v.primary=ammo?*ammo:0;
    ammo=scene_vehicle_carry_reserve(s,v.profile,1);v.secondary=ammo?*ammo:0;
    scene_vehicle_carry=v;scene_vehicle_carry_exported=1;++rf_scene_vehicle_carry[0];
}
static int scene_vehicle_carry_allowed(void *context,uint32_t player,uint32_t host,uint32_t *allowed)
{(void)context;(void)player;(void)host;*allowed=1;return RF_OK;}
static int scene_vehicle_carry_board(scene_stream *s,uint32_t *changed)
{
    scene_driller_runtime *r=s->driller_runtime;scene_driller_entry_exit *e=&r->entry;int32_t *ammo;int status;
    scene_vehicle_possession_ops ops={scene_vehicle_carry_allowed,scene_driller_entry_seat,scene_driller_exit_pose,e};
    scene_vehicle_carry_pending=0;
    if((uint32_t)campaign_authored_vehicle_uid!=SCENE_VEHICLE_CARRY_UID||e->session.active)return RF_OK;
    memcpy(e->player.pose.position,e->player_body->state.position,12);
    memcpy(e->player.pose.basis,e->player_body->state.orientation,36);
    e->player.weapon=e->player_view->weapons[0];e->player.control_flags=e->player_view->flags_810;
    status=scene_vehicle_possess(&e->session,&e->player,&e->host,1,&ops,changed);if(status||!*changed)return status;
    e->player_view->linked_handle=(int32_t)e->host.handle;e->occupant=(int32_t)e->player.handle;e->held=1;
    memcpy(r->physics.state.velocity,scene_vehicle_carry.velocity,12);
    r->damage.damage.state.effects.health=scene_vehicle_carry.health;
    r->damage.damage.state.effects.armor=scene_vehicle_carry.armor;
    ammo=scene_vehicle_carry_reserve(s,scene_vehicle_carry.profile,0);if(ammo)*ammo=scene_vehicle_carry.primary;
    ammo=scene_vehicle_carry_reserve(s,scene_vehicle_carry.profile,1);if(ammo)*ammo=scene_vehicle_carry.secondary;
    scene_vehicle_ai_player_sync(s,1);++rf_scene_vehicle_carry[3];return RF_OK;
}
/* RFCV1, outermost in RF_WORLD_VEHICLE and only while the level holds the
 * extra vehicle: version, inner bytes, profile, exit lock, pose. */
enum {SCENE_VEHICLE_CARRY_HEADER=68};
static int scene_vehicle_carry_checkpoint_capture(unsigned char *p,uint32_t cap,uint32_t inner,uint32_t *written)
{
    uint32_t i;
    if(!p||!written||inner>cap)return RF_RANGE;*written=inner;
    if(!scene_vehicle_carry_present)return RF_OK;
    if(cap-inner<SCENE_VEHICLE_CARRY_HEADER)return RF_RANGE;
    memmove(p+SCENE_VEHICLE_CARRY_HEADER,p,inner);memcpy(p,"RFCV",4);
    scene_history_put(p+4,1);scene_history_put(p+8,inner);scene_history_put(p+12,scene_vehicle_carry.profile);
    scene_history_put(p+16,scene_vehicle_carry.locked);
    for(i=0;i<3;i++)scene_history_put_float(p+20+i*4,scene_vehicle_carry.position[i]);
    for(i=0;i<9;i++)scene_history_put_float(p+32+i*4,scene_vehicle_carry.basis[i]);
    *written=inner+SCENE_VEHICLE_CARRY_HEADER;return RF_OK;
}
static int scene_vehicle_carry_checkpoint_strip(rf_world_checkpoint_slice *slice,scene_vehicle_carry_state *out)
{
    scene_vehicle_carry_state v={0};uint32_t i,word;const unsigned char *p;uint32_t n;
    if(!slice||(!slice->data&&slice->bytes))return RF_RANGE;p=slice->data;n=slice->bytes;
    if(n<4||memcmp(p,"RFCV",4)){if(out)*out=v;return RF_OK;}
    if(n<SCENE_VEHICLE_CARRY_HEADER||scene_history_word(p+4)!=1||
       scene_history_word(p+8)!=n-SCENE_VEHICLE_CARRY_HEADER)return RF_FORMAT;
    v.profile=scene_history_word(p+12);v.locked=scene_history_word(p+16);
    if(!v.profile||!scene_vehicle_carry_class(v.profile)||v.locked>1)return RF_FORMAT;
    for(i=0;i<12;i++){float *f=i<3?v.position+i:v.basis+i-3;word=scene_history_word(p+20+i*4);
        memcpy(f,&word,4);if(!isfinite(*f))return RF_FORMAT;}
    slice->data=p+SCENE_VEHICLE_CARRY_HEADER;slice->bytes=n-SCENE_VEHICLE_CARRY_HEADER;if(out)*out=v;return RF_OK;
}
#endif
