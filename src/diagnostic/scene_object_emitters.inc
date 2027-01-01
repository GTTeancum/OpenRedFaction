#ifndef RF_SCENE_OBJECT_EMITTERS_INC
#define RF_SCENE_OBJECT_EMITTERS_INC
/* Emitters that objects carry with them, RF.exe:
 *   410737  every "$Emitter" of a prop's class (clutter.tbl), until its
 *           "$Emitter Life" is over (40fea5);
 *   4234c1  every "$emitter" of a character's or machine's class (entity.tbl);
 *   416cfb  the "$Corpse Emitter" a body starts with, for its lifetime;
 *   423740  at a head's "mouth" tag, "player breath" while in a cold room or
 *           "slime drool" for the classes with the second flag 0x20 (41e8ad).
 * They hang on the object (+268) and are updated with it (487cf0) until it is
 * deleted (486670). Port: entries of scene_rocket_trail.inc, made again when an
 * object appears and released when it is gone.
 * And the sound of a prop's class (4106ad), which follows it until it is
 * deleted (410a60): a looping one holds an ambient slot while it can be heard. */
enum {SCENE_CARRY_PROP=0x20,SCENE_CARRY_ACTOR,SCENE_CARRY_MOUTH,SCENE_CARRY_BODY,SCENE_CARRY_HULL,SCENE_CARRY_NAMES=64,SCENE_CARRY_CLASSES=128,SCENE_CARRY_EACH=4,SCENE_CARRY_VOICES=16};
static struct {
    uint8_t names[SCENE_CARRY_NAMES],classes[SCENE_CARRY_CLASSES][SCENE_CARRY_EACH],bodies[SCENE_CARRY_CLASSES]; /* emitter type + 1 */
    uint8_t fire[2],breath,drool,ready,*cold;uint32_t rooms;int32_t *since; /* prop row: when it was made, + 1; negative once its emitters are off */
    uint32_t prop_count,frame[SCENE_TRAIL_ENTRIES];
    struct {uint32_t row;int32_t slot;} voices[SCENE_CARRY_VOICES];
} scene_carried;
/* emitters made, without room, updates, particles, released, voices held, last status, types */
uint32_t rf_scene_object_emitters[8];
static uint8_t scene_carried_type(rf_vpp *tables,const char *name,rf_vpp *maps,uint32_t map_count)
{
    uint32_t type;int status;
    if(!name || !name[0] || rf_scene_rocket_trail[7]>SCENE_TRAIL_BYTES)return 0;
    status=scene_trail_template(tables,name,maps,map_count,&type);
    if(status){rf_scene_object_emitters[6]=(uint32_t)status;return 0;}
    return (uint8_t)(type+1);
}
static void scene_object_emitters_close(void)
{free(scene_carried.since);free(scene_carried.cold);memset(&scene_carried,0,sizeof(scene_carried));}
/* $emitter lines of entity.tbl for the classes of this level. */
static void scene_object_emitters_entities(rf_vpp *tables,rf_vpp *maps,uint32_t map_count)
{
    rf_vpp_entry entry;char *text,*line,*next,name[64];int32_t id=-1;uint32_t i;
    if(rf_vpp_find(tables,"entity.tbl",&entry) || !entry.size || entry.size>1024u*1024u || !(text=malloc(entry.size+1u)))return;
    if(rf_vpp_read(tables,&entry,0,text,entry.size)){free(text);return;}
    text[entry.size]=0;
    for(line=text;line && *line;line=next) {
        char *p=line;next=strpbrk(line,"\r\n");if(next){*next++=0;while(*next=='\r' || *next=='\n')++next;}
        while(*p==' ' || *p=='\t')++p;
        if(p[0]!='$')continue;
        if(scene_flash_text(p,"$Name:",name,sizeof(name))) {
            for(id=-1,i=0;i<campaign_seeds.class_count && i<SCENE_CARRY_CLASSES;i++) {
                const char *own;if(!scene_turret_class_name(&campaign_seeds,i,&own) && scene_piece_same(own,name)){id=(int32_t)i;break;}
            }
        } else if(id>=0 && scene_flash_text(p,"$Emitter:",name,sizeof(name))) {
            uint8_t type=scene_carried_type(tables,name,maps,map_count);
            for(i=0;type && i<SCENE_CARRY_EACH;i++)if(!scene_carried.classes[id][i]){scene_carried.classes[id][i]=type;break;}
        }
    }
    free(text);
}
/* After the weapons' trails, whose templates share the table. */
static void scene_object_emitters_open(const char *tables_path,const rf_geometry *geometry,rf_vpp *maps,uint32_t map_count)
{
    rf_vpp tables={0};uint32_t i,k,cold=0;
    scene_object_emitters_close();memset(rf_scene_object_emitters,0,sizeof(rf_scene_object_emitters));
    if(!tables_path || rf_vpp_open(&tables,tables_path))return;
    if(campaign_seeds.class_count) { /* 42e870, scene_burning_visual.inc */
        scene_carried.fire[0]=scene_carried_type(&tables,"humanoid fire 1",maps,map_count);
        scene_carried.fire[1]=scene_carried_type(&tables,"humanoid fire 2",maps,map_count);
    }
    scene_carried.prop_count=campaign_clutter_records.count;
    if(scene_carried.prop_count)scene_carried.since=calloc(scene_carried.prop_count,sizeof(*scene_carried.since));
    for(i=0;scene_carried.since && i<campaign_clutter_records.count;i++) {
        const rf_clutter_class *c;uint32_t j;
        if(!campaign_clutter_bodies || (!campaign_clutter_bodies[i] && scene_prop_remains_model(i)==UINT32_MAX) ||
           (j=scene_prop_class(campaign_clutter_records.items[i].class_name))==UINT32_MAX)continue;
        c=campaign_clutter_classes.items+j;
        for(k=0;k<c->emitter_count;k++) {
            int32_t name=c->emitters[k];
            if(name>=0 && name<SCENE_CARRY_NAMES && (uint32_t)name<campaign_clutter_catalogs.names.emitter_count && !scene_carried.names[name])
                scene_carried.names[name]=scene_carried_type(&tables,campaign_clutter_catalogs.names.emitters[name],maps,map_count);
        }
    }
    scene_object_emitters_entities(&tables,maps,map_count);
    for(i=0;i<campaign_seeds.class_count && i<SCENE_CARRY_CLASSES;i++) {
        scene_carried.bodies[i]=scene_carried_type(&tables,campaign_seeds.classes[i].corpse.emitter,maps,map_count);
        if((campaign_seeds.classes[i].physics.flags2&0x20u) && !scene_carried.drool)scene_carried.drool=scene_carried_type(&tables,"slime drool",maps,map_count);
    }
    if(geometry && geometry->rooms && (scene_carried.cold=calloc(geometry->rooms,1))!=NULL)
        for(scene_carried.rooms=geometry->rooms,i=0;i<geometry->rooms;i++)
            if(geometry->room_offsets[i]+29u<geometry->bytes)cold|=scene_carried.cold[i]=geometry->data[geometry->room_offsets[i]+29u]; /* room +41 */
    if(cold)scene_carried.breath=scene_carried_type(&tables,"player breath",maps,map_count);
    rf_vpp_close(&tables);scene_carried.ready=1;rf_scene_object_emitters[7]=scene_trail_type_count;
    if(scene_trail_type_count)scene_rocket_trail_ready=1;
}
/* 4972f0 for one emitter, made first where it is new. at/along replace its
 * authored place in the object's space. */
static int scene_carried_emitter(scene_stream *s,uint32_t kind,uint32_t index,uint32_t type,const float position[3],const float basis[9],
    const float velocity[3],uint32_t room,const float *at,const float *along,uint32_t stop,uint32_t frame)
{
    uint32_t key=kind<<16|(index&0xffffu),i,slot;scene_trail_entry *e=scene_trail_find(key);rf_particle_emitter_runtime *own;rf_particle_emitter_update_result result;int status;
    if(!e) {
        for(i=0;i<SCENE_TRAIL_ENTRIES && scene_trail_entries[i].key;i++){}
        if(i==SCENE_TRAIL_ENTRIES){++rf_scene_object_emitters[1];return RF_OK;}
        e=scene_trail_entries+i;memset(e,0,sizeof(*e));e->handle=scene_trail_handle(i);
        if((kind==SCENE_CARRY_ACTOR || kind==SCENE_CARRY_MOUTH) && campaign_npc_bodies)e->source=campaign_npc_bodies[kind==SCENE_CARRY_MOUTH?index:index/SCENE_CARRY_EACH].registration.handle;
    }
    memcpy(e->parent.position,position,12);memcpy(e->parent.basis,basis,36);
    if(velocity)memcpy(e->parent.velocity,velocity,12);else memset(e->parent.velocity,0,12);
    e->parent.remaining_life=1;e->parent.handle=e->handle;e->room=room;
    if(!e->key) {
        status=rf_emitter_pool_create(&s->particles.state->emitters,scene_trail_templates+type,(int32_t)e->handle,room,1,
            scene_trail_now(frame),&e->parent,&s->particles.state->random,&slot);
        if(status){memset(e,0,sizeof(*e));if(status!=RF_NOT_FOUND)return status;++rf_scene_object_emitters[1];return RF_OK;}
        e->key=key;e->slot=slot;++rf_scene_object_emitters[0];
    }
    scene_carried.frame[e-scene_trail_entries]=frame;own=&s->particles.state->slots[e->slot].runtime;
    if(stop)own->enabled=0; /* 40fea5, once */
    if(at)memcpy(own->emitter.position,at,12);
    if(along)memcpy(own->emitter.direction,along,12);
    status=rf_particle_emitter_update(&s->particles.state->particles,own,e->slot+1,1,scene_step_seconds,scene_trail_now(frame),
        &e->parent,room,&s->particles.state->random,&result);
    if(status)return status;
    ++rf_scene_object_emitters[2];rf_scene_object_emitters[3]+=result.created;return RF_OK;
}
/* 434da0 and the metadata of the sound it picks. */
static int32_t scene_carried_sound(int32_t group,uint32_t *looping)
{
    const rf_foley_group *g;const rf_sound_metadata *m;uint32_t draw;int32_t sample;
    if(group<0 || (uint32_t)group>=campaign_foley.group_count || !campaign_foley.groups)return -1;
    g=campaign_foley.groups+group;if(!g->count)return -1;
    rf_random_next(&scene_vclips.random,&draw);
    sample=campaign_foley.samples[g->first+draw%g->count];if(sample<0 || (uint32_t)sample>=campaign_audio_bank.count)return -1;
    m=rf_sound_metadata_find(campaign_audio_metadata.rows,campaign_audio_metadata.order,campaign_audio_bank.samples[sample].name);
    *looping=m?(m->loop_flags>>30)&1u:0;return sample;
}
static void scene_carried_voice_stop(uint32_t n)
{
    int32_t slot=scene_carried.voices[n].slot;
    if(!scene_carried.voices[n].row)return;
    if(slot>=0 && slot<(int32_t)RF_AMBIENT_SLOTS) {
        if(campaign_ambient_slots[slot].voice>=0)campaign_ambient_stop_voice(campaign_ambient_slots+slot,campaign_ambient_slots[slot].voice);
        campaign_ambient_slots[slot].sample=campaign_ambient_slots[slot].voice=-1;
    }
    scene_carried.voices[n].row=0;scene_carried.voices[n].slot=-1;--rf_scene_object_emitters[5];
}
/* row: its prop, or gone. */
static void scene_carried_voice(uint32_t row,const rf_clutter_base_owner *o,uint32_t made)
{
    uint32_t n,k,looping=0;int32_t sample;const rf_audio_parameters *p;double d=0,far_distance;
    for(n=0;n<SCENE_CARRY_VOICES && scene_carried.voices[n].row!=row+1;n++){}
    if(o)for(k=0;k<3;k++){double x=(double)o->state.position[k]-campaign_listener_position[k];d+=x*x;}
    if(n<SCENE_CARRY_VOICES) {
        int32_t slot=scene_carried.voices[n].slot;
        p=o?rf_audio_bank_parameters(&campaign_audio_bank,(uint32_t)campaign_ambient_slots[slot].sample):NULL;far_distance=p?(double)p->far_distance+4:0;
        if(!p || d>far_distance*far_distance){scene_carried_voice_stop(n);return;}
        rf_ambient_slot_position(campaign_ambient_slots,1,slot,o->state.position);return;
    }
    if(!o || (sample=scene_carried_sound(o->state.definition->sound,&looping))<0 || !(p=rf_audio_bank_parameters(&campaign_audio_bank,(uint32_t)sample)))return;
    if(!looping) { /* once, when it is made */
        if(made && o->state.definition->sound<(int32_t)campaign_foley.group_count)combat_sound(campaign_foley.groups[o->state.definition->sound].name,o->state.position);
        return;
    }
    if(d>(double)p->far_distance*p->far_distance)return;
    for(n=0;n<SCENE_CARRY_VOICES && scene_carried.voices[n].row;n++){}
    if(n==SCENE_CARRY_VOICES)return;
    k=(uint32_t)rf_ambient_slot_start(campaign_ambient_slots,1,sample,o->state.position,1);if((int32_t)k<0)return;
    scene_carried.voices[n].row=row+1;scene_carried.voices[n].slot=(int32_t)k;++rf_scene_object_emitters[5];
}
static uint32_t scene_carried_room(scene_stream *s,const float position[3])
{
    rf_collision_room_location at;
    return rf_geometry_collision_world_locate(s->collision,position,&at) || at.room==UINT32_MAX?0:at.room+1;
}
static uint32_t scene_room_cold(uint32_t room)
{return room && room<=scene_carried.rooms && scene_carried.cold[room-1];}
static int scene_carried_class(scene_stream *s,uint32_t kind,uint32_t index,uint32_t cls,const float position[3],const float basis[9],const float velocity[3],uint32_t room,uint32_t frame)
{
    uint32_t k;int status;
    for(k=0;cls<SCENE_CARRY_CLASSES && k<SCENE_CARRY_EACH && scene_carried.classes[cls][k];k++) {
        status=scene_carried_emitter(s,kind,index*SCENE_CARRY_EACH+k,scene_carried.classes[cls][k]-1u,position,basis,velocity,room,NULL,NULL,0,frame);if(status)return status;
    }
    return RF_OK;
}
static int scene_carried_actor(scene_stream *s,uint32_t slot,uint32_t frame)
{
    campaign_npc_body *o=campaign_npc_bodies+slot;const campaign_model_owner *m=campaign_model_owners+slot;uint32_t cls=campaign_seeds.items[slot].class_index,k,drools;int status;
    int32_t tag=-1;float world[9],mouth[3],at[3],along[3];campaign_weapon_pose_context context={0};uint8_t type;static const float down[3]={0,-1,0};
    if(!o->registration.view || slot>=campaign_model_owner_count || cls>=campaign_seeds.class_count || (o->object_flags&2u))return RF_OK;
    status=scene_carried_class(s,SCENE_CARRY_ACTOR,slot,cls,m->position,m->basis,o->body.state.velocity,m->room+1u,frame);if(status)return status;
    drools=campaign_seeds.classes[cls].physics.flags2&0x20u;type=drools?scene_carried.drool:scene_carried.breath;
    if(!type || !(o->damage.effects.health>0) || (!drools && !scene_room_cold(m->room+1u)))return RF_OK;
    if(rf_scene_corpse_file_tag(slot+1,"mouth",0,&tag) || tag<0 || campaign_weapon_transform(&context,slot+1,tag,m->basis,m->position,world,mouth))return RF_OK;
    for(k=0;k<3;k++) {
        const float *row=m->basis+k*3;
        at[k]=(mouth[0]-m->position[0])*row[0]+(mouth[1]-m->position[1])*row[1]+(mouth[2]-m->position[2])*row[2];
        along[k]=world[3]*row[0]+world[4]*row[1]+world[5]*row[2];
    }
    return scene_carried_emitter(s,SCENE_CARRY_MOUTH,slot,type-1u,m->position,m->basis,o->body.state.velocity,m->room+1u,at,drools?down:along,0,frame);
}
static int scene_object_emitters_tick(scene_stream *s,uint32_t frame)
{
    uint32_t i,k,slot;int status;int32_t now=scene_trail_now(frame);
    if(!scene_carried.ready || !s || !s->particles.state || !s->collision)return RF_OK;
    for(i=0;scene_carried.since && campaign_clutter_bodies && i<scene_carried.prop_count && i<campaign_clutter_records.count;i++) {
        const rf_clutter_base_owner *o=campaign_clutter_bodies[i];const rf_clutter_class *c;uint32_t made=0;int over=0;
        if(!o || (o->state.flags&2u)){if(scene_carried.since[i]){scene_carried.since[i]=0;scene_carried_voice(i,NULL,0);}continue;}
        c=o->state.definition;if(!c->emitter_count && c->sound<0)continue;
        if(!scene_carried.since[i]){scene_carried.since[i]=now+1;made=i>=campaign_clutter_authored();}
        if(c->sound>=0)scene_carried_voice(i,o,made);
        if(c->emitter_lifetime>0 && scene_carried.since[i]>0) {
            int32_t deadline;double life=(double)c->emitter_lifetime*1000.0+.5;
            if(life<RF_TIMER_PERIOD/2 && !rf_timer_set(&deadline,scene_carried.since[i]-1,(int32_t)life))(void)rf_timer_expired(deadline,now,&over);
            if(over)scene_carried.since[i]=-scene_carried.since[i];
        }
        for(k=0;k<c->emitter_count && k<16;k++) {
            int32_t name=c->emitters[k];
            if(name<0 || name>=SCENE_CARRY_NAMES || !scene_carried.names[name])continue;
            status=scene_carried_emitter(s,SCENE_CARRY_PROP,i*16+k,scene_carried.names[name]-1u,o->state.position,o->matrix,NULL,o->state.first_word,NULL,NULL,(uint32_t)over,frame);if(status)return status;
        }
    }
    for(i=0;campaign_npc_bodies && campaign_model_owners && i<campaign_npc_body_count;i++){status=scene_carried_actor(s,i,frame);if(status)return status;}
    for(i=0;i<RF_CORPSE_CAPACITY;i++)if(campaign_live_corpses.pool.active_mask&(1u<<i)) {
        const rf_corpse *c=&campaign_live_corpses.slots[i].corpse;uint32_t cls=c->class_index;float life;double age;
        if(cls>=SCENE_CARRY_CLASSES || cls>=campaign_seeds.class_count || !scene_carried.bodies[cls])continue;
        life=campaign_seeds.classes[cls].corpse.emitter_lifetime;age=(double)campaign_blackout_now*.001-c->created_seconds;
        status=scene_carried_emitter(s,SCENE_CARRY_BODY,i,scene_carried.bodies[cls]-1u,c->update.position,c->update.basis,c->velocity,
            scene_carried_room(s,c->update.position),NULL,NULL,life>0 && age>=life && age<life+2*scene_step_seconds,frame);if(status)return status;
    }
    for(i=0;i<campaign_passive_vehicle_count;i++) {
        const scene_passive_vehicle *v=campaign_passive_vehicles+i;
        if(scene_seed_uid_find(v->uid,&slot)!=1 || scene_secondary_vehicle_retired(v->handle) || v->damage.destroyed)continue;
        k=campaign_seeds.items[slot].class_index;if(k>=SCENE_CARRY_CLASSES || !scene_carried.classes[k][0])continue;
        status=scene_carried_class(s,SCENE_CARRY_HULL,i,k,v->pose.position,v->pose.input_matrix,v->velocity,scene_carried_room(s,v->pose.position),frame);if(status)return status;
    }
    if(s->driller_runtime && campaign_authored_vehicle_uid && scene_seed_uid_find((uint32_t)campaign_authored_vehicle_uid,&slot)==1 && !s->driller_runtime->damage.damage.destroyed) {
        const rf_vehicle_rigid_state *b=&s->driller_runtime->physics.state;k=campaign_seeds.items[slot].class_index;
        if(k<SCENE_CARRY_CLASSES && scene_carried.classes[k][0]){status=scene_carried_class(s,SCENE_CARRY_HULL,0x3fff,k,b->position,b->orientation,b->velocity,scene_carried_room(s,b->position),frame);if(status)return status;}
    }
    for(i=0;i<SCENE_TRAIL_ENTRIES;i++) { /* 486670 */
        uint32_t kind=scene_trail_entries[i].key>>16;
        if(kind<SCENE_CARRY_PROP || kind>SCENE_CARRY_HULL || scene_carried.frame[i]==frame)continue;
        if(kind==SCENE_CARRY_MOUTH && campaign_npc_bodies[scene_trail_entries[i].key&0xffffu].registration.view && !(campaign_npc_bodies[scene_trail_entries[i].key&0xffffu].object_flags&2u))continue; /* only stopped */
        status=scene_projectile_trail_stop(s,kind,scene_trail_entries[i].key&0xffffu);if(status)return status;++rf_scene_object_emitters[4];
    }
    return RF_OK;
}
#endif
