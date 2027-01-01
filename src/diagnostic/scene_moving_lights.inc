/* Moving lights. Projectiles and the player's shots own lights that shine on
 * the walls and on models around them:
 *   4c7b23 a projectile whose weapon has a "$Glow:" carries it, 4c7146 moving
 *          it along and, for the flickering kinds (info+264 bits 8 and 10),
 *          stepping its size through a table fifteen times a second;
 *   418ce0 a shot of the player's lights them with the weapon's "$Muzzle Flash
 *          Light:" while the 50 ms muzzle timer runs (41e800), not under water.
 * The lights of a tick are collected, then laid over those of the last one:
 * only what came, went or changed marks the walls it left and reached (4d8ed0,
 * 4d91d0, 4d9350, 4d9130 -> 4d8660).
 * 4a68e0 lights the wall ahead of a player whose entity has the headlamp bit
 * (810, 4000) or under debug flag 7c7648; Headlamp_State reaches vehicles only,
 * so nothing here can set it. */
enum {SCENE_MOVING_LIGHTS=32};
typedef struct scene_light_spec {uint32_t lit;float radius,color[3];} scene_light_spec;
typedef struct scene_moving_light {const void *key;float position[3],radius,color[3],clock;} scene_moving_light;
/* lights now, most at once, left out, wall updates, weapons with a glow, with a flash light */
uint32_t rf_scene_moving_lights[6];
static struct {
    scene_light_spec weapon[64][2];uint32_t reading; /* glow, flash light; 1+index being read */
    scene_moving_light next[SCENE_MOVING_LIGHTS],shown[SCENE_MOVING_LIGHTS];
    uint32_t id[SCENE_MOVING_LIGHTS],count,shown_count;float seconds,shot[2][3],shot_left[2];int32_t shot_weapon[2];
} scene_lights_moving;
static void scene_light_weapons_reset(void)
{
    memset(scene_lights_moving.weapon,0,sizeof(scene_lights_moving.weapon));scene_lights_moving.reading=0;
    rf_scene_moving_lights[4]=rf_scene_moving_lights[5]=0;
}
/* 4c41d8..4c423a and 4c4790; the intensity is always 1. */
static int scene_light_weapon_line(int32_t weapon,const char *line,const char *value)
{
    scene_light_spec *l;uint32_t which=0,i;
    if(!strncmp(line,"$Glow:",6))which=1;else if(!strncmp(line,"$Muzzle Flash Light:",20))which=2;
    if(which) {
        scene_lights_moving.reading=0;if(strncmp(value,"true",4))return 1;
        scene_lights_moving.reading=which;scene_lights_moving.weapon[weapon][which-1].lit=1;++rf_scene_moving_lights[3+which];return 1;
    }
    if(line[0]=='$')scene_lights_moving.reading=0;
    if(!scene_lights_moving.reading)return 0;
    l=&scene_lights_moving.weapon[weapon][scene_lights_moving.reading-1];
    if(!strncmp(line,"+Inner Radius:",14))return 1;
    if(!strncmp(line,"+Outer Radius:",14)){l->radius=scene_tracer_number(value);return 1;}
    if(strncmp(line,"+Color:",7))return 0;
    for(i=0;i<3;i++) {
        uint32_t byte=0;
        while(*value && (*value<'0' || *value>'9'))++value;
        while(*value>='0' && *value<='9')byte=byte*10+(uint32_t)(*value++-'0');
        l->color[i]=(float)((double)(byte&255u)*0.003921568859368563);
    }
    return 1;
}
static void scene_moving_light_add(const void *key,const float position[3],float radius,const float color[3],float clock)
{
    scene_moving_light *l;uint32_t i;
    if(!(radius>0) || !isfinite(radius) || !(color[0]>0 || color[1]>0 || color[2]>0))return;
    for(i=0;i<3;i++)if(!isfinite(position[i]))return;
    if(scene_lights_moving.count==SCENE_MOVING_LIGHTS){++rf_scene_moving_lights[2];return;}
    l=scene_lights_moving.next+scene_lights_moving.count++;
    l->key=key;memcpy(l->position,position,12);memcpy(l->color,color,12);l->radius=radius;l->clock=clock;
}
static float scene_moving_light_flicker(uint32_t flags_264,float clock)
{
    static const float dim[15]={0.468225f,0.168765f,0.318945f,0.292866f,0.553357f,0.468225f,0.180456f,0.418465f,
        0.489958f,1.f,0.468225f,0.59982f,0.664718f,0.294215f,0.f}; /* 5969d0 */
    static const float bright[15]={0.768225f,0.968765f,0.818945f,0.892866f,0.853357f,0.968225f,0.780456f,0.818465f,
        0.989958f,1.f,0.768225f,0.99982f,0.664718f,0.794215f,0.8f}; /* 596a0c */
    uint32_t step=(uint32_t)clock;if(step>14)step=14;
    return !(flags_264&8u)?1:flags_264&0x10u?dim[step]:bright[step];
}
static void scene_moving_light_flight(int32_t weapon,const void *key,const float position[3])
{
    const scene_light_spec *l;int32_t reset;uint32_t flags=0,i;float clock=0,radius;
    if(weapon<0 || weapon>=64)return;l=&scene_lights_moving.weapon[weapon][0];if(!l->lit)return;
    if((uint32_t)weapon<campaign_weapon_supply.names.count) {
        reset=rf_weapon_name_find(&campaign_weapon_reset.names,campaign_weapon_supply.names.names[weapon]);
        if(reset>=0 && reset<64)flags=campaign_weapon_reset.definitions[reset].flags_264;
    }
    /* Each keeps its own clock, from 0 at launch (4c7b91). The last step of the
     * dim table puts the light out; the pool wants a radius. */
    if(flags&8u)for(i=0;i<scene_lights_moving.shown_count;i++)if(scene_lights_moving.shown[i].key==key) {
        clock=scene_lights_moving.shown[i].clock+scene_lights_moving.seconds*15;if(!(clock<15))clock=0;break;
    }
    radius=l->radius*scene_moving_light_flicker(flags,clock);
    scene_moving_light_add(key,position,radius>.001f?radius:.001f,l->color,clock);
}
/* Every projectile in the air, whoever fired it. */
static void scene_moving_lights_collect(const scene_stream *s)
{
    uint32_t i,k;
    scene_lights_moving.count=0;
#define SCENE_LIGHT_POOL(pool,number,member,id) do{for(i=0;i<(number);i++)if((pool)[i].member.active) \
        scene_moving_light_flight((id),(pool)+i,(pool)[i].flight.position);}while(0)
    for(i=0;i<SCENE_ROCKETS;i++)if(s->rockets[i].active)scene_moving_light_flight(campaign_rocket_id,s->rockets+i,s->rockets[i].position);
    SCENE_LIGHT_POOL(scene_fusion_projectiles,SCENE_FUSION_CAPACITY,flight,campaign_fusion_id);
    SCENE_LIGHT_POOL(scene_ai_rockets,SCENE_AI_ROCKET_CAPACITY,flight,scene_ai_rockets[i].weapon);
    SCENE_LIGHT_POOL(scene_grenades,SCENE_GRENADE_CAPACITY,flight.lifecycle,campaign_grenade_id);
    for(i=0;i<SCENE_AI_GRENADE_CAPACITY;i++)if(scene_ai_grenades[i].projectile.flight.lifecycle.active)
        scene_moving_light_flight(campaign_grenade_id,scene_ai_grenades+i,scene_ai_grenades[i].projectile.flight.position);
    SCENE_LIGHT_POOL(scene_remote_charges,RF_REMOTE_CHARGE_CAPACITY,flight.lifecycle,campaign_remote_id);
    SCENE_LIGHT_POOL(scene_flame_canisters,SCENE_FLAME_CANISTER_CAPACITY,flight.lifecycle,campaign_flame_id);
    SCENE_LIGHT_POOL(scene_ai_lasers,SCENE_AI_LASER_CAPACITY,flight,scene_ai_lasers[i].weapon);
    SCENE_LIGHT_POOL(scene_ai_tribeams,SCENE_AI_TRIBEAM_CAPACITY,flight,scene_ai_tribeams[i].weapon);
    SCENE_LIGHT_POOL(scene_ai_sonars,SCENE_AI_SONAR_CAPACITY,flight,scene_ai_sonars[i].weapon);
    SCENE_LIGHT_POOL(scene_ai_canes,SCENE_AI_CANE_CAPACITY,flight,scene_ai_canes[i].weapon);
    SCENE_LIGHT_POOL(scene_ai_spits,SCENE_AI_SPIT_CAPACITY,flight,scene_ai_spits[i].weapon);
    SCENE_LIGHT_POOL(scene_turret_heap_rounds,SCENE_TURRET_HEAP_CAPACITY,flight,scene_turret_heap_id);
    SCENE_LIGHT_POOL(s->apc_primary.rounds,SCENE_APC_PRIMARY_CAPACITY,flight,scene_vehicle_weapon_id(rf_scene_vehicle_enabled,0));
    SCENE_LIGHT_POOL(s->apc_secondary.rounds,SCENE_APC_SECONDARY_CAPACITY,flight,scene_vehicle_weapon_id(2,1));
    SCENE_LIGHT_POOL(s->submarine_weapon.rounds,SCENE_SUBMARINE_WEAPON_CAPACITY,flight,scene_vehicle_weapon_id(4,0));
    SCENE_LIGHT_POOL(s->fighter_weapon.rockets,4u,flight,scene_vehicle_weapon_id(5,1));
    SCENE_LIGHT_POOL(s->fighter_weapon.bullets,48u,flight,scene_vehicle_weapon_id(5,0));
    for(const scene_vehicle_ai_state *a=campaign_vehicle_ai;a;a=a->next) {
        SCENE_LIGHT_POOL(a->missiles,4u,flight,scene_vehicle_weapon_id(a->profile,a->profile!=4));
        SCENE_LIGHT_POOL(a->bullets,48u,flight,scene_vehicle_weapon_id(a->profile,0));
    }
    for(const scene_vehicle_attack_state *a=campaign_vehicle_attacks;a;a=a->next)
        SCENE_LIGHT_POOL(a->rounds,SCENE_VEHICLE_ATTACK_ROUNDS,flight,scene_vehicle_weapon_id(5,0));
#undef SCENE_LIGHT_POOL
    for(i=0;i<SCENE_PLAYER_ROUND_CAPACITY;i++)if(scene_player_rounds[i].active) {
        const scene_player_round *r=scene_player_rounds+i;float at[3];
        for(k=0;k<3;k++)at[k]=r->origin[k]+r->path[k]*r->flown_fraction;
        scene_moving_light_flight(r->body_shot.weapon,r,at);
    }
    for(i=0;i<SCENE_NPC_ROUND_CAPACITY;i++)if(scene_npc_rounds[i].active) {
        const scene_npc_round *r=scene_npc_rounds+i;float at[3];
        for(k=0;k<3;k++)at[k]=r->origin[k]+r->path[k]*r->flown_fraction;
        scene_moving_light_flight(r->weapon,r,at);
    }
    for(i=0;i<2;i++)if(scene_lights_moving.shot_left[i]>0) {
        const int32_t weapon=scene_lights_moving.shot_weapon[i];
        if(!((scene_lights_moving.shot_left[i]-=scene_lights_moving.seconds)>.0005f))scene_lights_moving.shot_left[i]=0;
        if(weapon<0 || weapon>=64 || !scene_lights_moving.weapon[weapon][1].lit)continue;
        scene_moving_light_add(scene_lights_moving.shot+i,scene_lights_moving.shot[i],
            scene_lights_moving.weapon[weapon][1].radius,scene_lights_moving.weapon[weapon][1].color,0);
    }
}
/* One of the players fired, whatever the weapon shows at its barrel; the light
 * stays where the shot was, and one already burning is not renewed (426773). */
static void scene_moving_light_shot(uint32_t human,int32_t weapon,const float position[3],uint32_t submerged)
{
    human&=1u;if(submerged || scene_lights_moving.shot_left[human]>0)return;
    scene_lights_moving.shot_left[human]=.05f;scene_lights_moving.shot_weapon[human]=weapon;memcpy(scene_lights_moving.shot[human],position,12);
}
static int scene_moving_light_mark(scene_stream *s,uint32_t id)
{
    rf_light_visibility_volume volume;int status;
    if(!s->light_storage || !s->collision)return RF_OK;
    status=rf_visibility_light_source_volume(&s->lights->pool.sources[id].source,0,&volume);
    if(!status)status=rf_visibility_light_world(&volume,s->collision,s->light_storage,1,0,&s->light_scratch);
    ++rf_scene_moving_lights[3];return status;
}
static int scene_moving_lights_apply(scene_stream *s)
{
    rf_vfx_light_pool *pool=&s->lights->pool;uint32_t i,j;uint8_t taken[SCENE_MOVING_LIGHTS]={0};int status;
    for(i=0;i<scene_lights_moving.shown_count;) {
        const scene_moving_light *old=scene_lights_moving.shown+i,*now;const uint32_t id=scene_lights_moving.id[i];
        for(j=0;j<scene_lights_moving.count && (taken[j] || scene_lights_moving.next[j].key!=old->key);j++);
        if(j<scene_lights_moving.count)taken[j]=1;
        now=scene_lights_moving.next+j;
        if(j<scene_lights_moving.count && !memcmp(now,old,sizeof(*now))){++i;continue;}
        status=scene_moving_light_mark(s,id);if(status)return status;
        if(j==scene_lights_moving.count) {
            status=rf_vfx_light_pool_release(pool,id);if(status)return status;
            --scene_lights_moving.shown_count;
            scene_lights_moving.shown[i]=scene_lights_moving.shown[scene_lights_moving.shown_count];
            scene_lights_moving.id[i]=scene_lights_moving.id[scene_lights_moving.shown_count];continue;
        }
        status=rf_vfx_light_pool_move(pool,id,now->position);if(status)return status;
        pool->sources[id].source.radius=now->radius;memcpy(pool->sources[id].source.color,now->color,12); /* 4d9350 */
        status=scene_moving_light_mark(s,id);if(status)return status;
        scene_lights_moving.shown[i++]=*now;
    }
    for(j=0;j<scene_lights_moving.count;j++)if(!taken[j]) {
        const scene_moving_light *now=scene_lights_moving.next+j;rf_vfx_light_definition d={0};uint32_t id;
        if(scene_lights_moving.shown_count==SCENE_MOVING_LIGHTS || pool->count>=pool->capacity){++rf_scene_moving_lights[2];break;}
        d.type=2;d.light_class=1;d.intensity=1;d.radius=now->radius;memcpy(d.position,now->position,12);memcpy(d.color,now->color,12);
        status=rf_vfx_light_pool_create(pool,&d,1,&id);if(status)return status;
        scene_lights_moving.shown[scene_lights_moving.shown_count]=*now;scene_lights_moving.id[scene_lights_moving.shown_count++]=id;
        status=scene_moving_light_mark(s,id);if(status)return status;
    }
    rf_scene_moving_lights[0]=scene_lights_moving.shown_count;
    if(scene_lights_moving.shown_count>rf_scene_moving_lights[1])rf_scene_moving_lights[1]=scene_lights_moving.shown_count;
    return RF_OK;
}
static int scene_moving_lights_tick(scene_stream *s,float seconds)
{
    if(!s->lights)return RF_OK;
    scene_lights_moving.seconds=seconds;
    scene_moving_lights_collect(s);return scene_moving_lights_apply(s);
}
/* The pool goes away with the level; its lights go with it. */
static void scene_moving_lights_close(void)
{
    scene_lights_moving.count=scene_lights_moving.shown_count=0;scene_lights_moving.seconds=0;
    scene_lights_moving.shot_left[0]=scene_lights_moving.shot_left[1]=0;
    scene_lights_moving.shot_weapon[0]=scene_lights_moving.shot_weapon[1]=-1;
    rf_scene_moving_lights[0]=rf_scene_moving_lights[1]=rf_scene_moving_lights[2]=rf_scene_moving_lights[3]=0;
}
