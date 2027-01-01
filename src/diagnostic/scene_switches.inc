#ifndef RF_SCENE_SWITCHES_INC
#define RF_SCENE_SWITCHES_INC
/* Props that a trigger works: 4c0403 swaps the look of one with two skins
 * (410e10), sounds sounds.tbl row 37 there (4c041a) and, when the trigger names
 * a time (+2f0), swaps it back after it (4bf758). Those whose class "is_switch"
 * and the first trigger linked to them (40fc10) get brackets on the HUD while
 * the player stands in the trigger and sees them (438a90). */
#define SCENE_SWITCHES 32 /* 439020 */
#define SCENE_SWITCH_SOUND 37
static struct {
    struct {uint32_t clutter,trigger;int32_t due;uint32_t hidden;} items[SCENE_SWITCHES];uint32_t count;
    struct {uint32_t clutter,appearance[2],state;int32_t glare[2];char name[2][64];} skins[SCENE_SWITCH_SKINS];uint32_t skin_count;
    int32_t *back;uint32_t triggers;rf_audio_declaration sound;int32_t sample;
} scene_switches;
uint32_t rf_scene_switches[5]; /* props with brackets, props with two looks, swaps, brackets drawn, sounds */
static void scene_switches_close(void){free(scene_switches.back);memset(&scene_switches,0,sizeof(scene_switches));scene_switches.sample=-1;}
/* Before the props' materials load: which of them need both looks. The
 * triggers still hold authored UIDs here. */
static int scene_switch_skins_open(const char *tables_path)
{
    rf_vpp tables={0};rf_vpp_entry entry;rf_audio_declaration *rows;char *text=NULL;uint32_t i,j,k,count=0;int status;
    scene_switches_close();memset(rf_scene_switches,0,sizeof(rf_scene_switches));
    status=rf_vpp_open(&tables,tables_path);if(status)return status;
    if((rows=malloc(256*sizeof(*rows)))!=NULL){if(!rf_sound_table_load(&tables,65536,rows,256,&count) && count>SCENE_SWITCH_SOUND)scene_switches.sound=rows[SCENE_SWITCH_SOUND];free(rows);}
    status=rf_vpp_find(&tables,"clutter.tbl",&entry);if(!status && !(text=malloc(entry.size)))status=RF_IO;
    if(!status)status=rf_vpp_read(&tables,&entry,0,text,entry.size);
    for(i=0;!status && i<campaign_clutter_records.count && scene_switches.skin_count<SCENE_SWITCH_SKINS;i++) {
        uint32_t linked=0;const rf_level_clutter *record=campaign_clutter_records.items+i;
        if(campaign_clutter_model_slots[i]==UINT32_MAX)continue;
        for(j=0;j<campaign_triggers.count && !linked;j++) {
            const rf_level_owned_trigger *t=campaign_triggers.items[j].authored;
            for(k=0;k<t->record.link_count;k++)if(t->links[k]==record->uid){linked=1;break;}
        }
        if(!linked || rf_clutter_skin_name(text,entry.size,record->class_name,1,scene_switches.skins[scene_switches.skin_count].name[1]) ||
           rf_clutter_skin_name(text,entry.size,record->class_name,0,scene_switches.skins[scene_switches.skin_count].name[0]))continue;
        scene_switches.skins[scene_switches.skin_count].clutter=i;
        for(k=0;k<2;k++){scene_switches.skins[scene_switches.skin_count].appearance[k]=UINT32_MAX;scene_switches.skins[scene_switches.skin_count].glare[k]=-1;}
        ++scene_switches.skin_count;
    }
    free(text);rf_vpp_close(&tables);rf_scene_switches[1]=scene_switches.skin_count;return status;
}
/* For the loaders of materials and glows: the n-th prop with two looks. */
static uint32_t scene_switch_skin(uint32_t n,uint32_t look,uint32_t *clutter,const char **name,uint32_t **appearance,int32_t **glare)
{
    if(n>=scene_switches.skin_count)return 0;
    *clutter=scene_switches.skins[n].clutter;*name=scene_switches.skins[n].name[look];
    *appearance=scene_switches.skins[n].appearance+look;*glare=scene_switches.skins[n].glare+look;return 1;
}
/* 40fc10, once the links name objects. */
static int scene_switches_open(void)
{
    uint32_t i,j,k;
    scene_switches.count=0;scene_switches.sample=-1;free(scene_switches.back);scene_switches.back=NULL;scene_switches.triggers=0;
    if(!campaign_clutter_bodies || !campaign_triggers.count)return RF_OK;
    scene_switches.back=malloc(campaign_triggers.count*sizeof(*scene_switches.back));if(!scene_switches.back)return RF_IO;
    scene_switches.triggers=campaign_triggers.count;for(i=0;i<campaign_triggers.count;i++)scene_switches.back[i]=-1;
    for(i=0;i<campaign_clutter_records.count && scene_switches.count<SCENE_SWITCHES;i++) {
        const rf_clutter_base_owner *o=campaign_clutter_bodies[i];uint32_t found=0;
        if(!o || !o->state.definition || !(o->state.definition->flags&0x40u))continue;
        for(j=0;j<campaign_triggers.count && !found;j++) {
            const rf_runtime_trigger *t=campaign_triggers.items+j;
            for(k=0;k<t->authored->record.link_count && t->links;k++)if((t->links[k].kind==1 || t->links[k].kind==2) && t->links[k].value==o->state.handle) {
                scene_switches.items[scene_switches.count].clutter=i;scene_switches.items[scene_switches.count].trigger=j;
                scene_switches.items[scene_switches.count].due=-1;scene_switches.items[scene_switches.count++].hidden=0;
                found=1;break;
            }
        }
    }
    rf_scene_switches[0]=scene_switches.count;return RF_OK;
}
/* 410e10: to the other of the first two skins, lamp glow included (4153e0). */
static void scene_switch_swap(uint32_t clutter)
{
    uint32_t i,k;int32_t glare;
    for(i=0;i<scene_switches.skin_count && scene_switches.skins[i].clutter!=clutter;i++){}
    if(i==scene_switches.skin_count)return;
    k=scene_switches.skins[i].state=!scene_switches.skins[i].state;++rf_scene_switches[2];
    if(campaign_clutter_appearance_slots && scene_switches.skins[i].appearance[k]<rf_scene_clutter_skins[0])
        campaign_clutter_appearance_slots[clutter]=scene_switches.skins[i].appearance[k];
    glare=scene_switches.skins[i].glare[k];if(glare<0 || (uint32_t)glare>=campaign_glare_classes.count)return;
    for(i=0;i<campaign_glare_instance_count;i++) {
        rf_glare_base_owner *o=campaign_glare_instances[i];
        if(!o || (o->state.byte_2d0?o->parent_handle:o->state.parent)!=campaign_clutter_bodies[clutter]->state.handle)continue;
        o->state.class_index=(uint32_t)glare;o->state.definition=campaign_glare_classes.definitions+glare;
    }
}
static uint32_t scene_switch_clutter(uint32_t handle)
{
    uint32_t i;
    for(i=0;campaign_clutter_bodies && i<campaign_clutter_records.count;i++)if(campaign_clutter_bodies[i] && campaign_clutter_bodies[i]->state.handle==handle)return i;
    return UINT32_MAX;
}
/* 4c03fa..4c0483, as the trigger fires and before it counts that. */
static void scene_switch_pressed(uint32_t source,uint32_t handle,int32_t now)
{
    const rf_runtime_trigger *t=rf_object_registry_lookup(&campaign_registry,source);uint32_t clutter=scene_switch_clutter(handle),i,index;
    if(!t || t->object_kind!=5 || clutter==UINT32_MAX)return;
    scene_switch_swap(clutter);
    if(scene_switches.sample<0 && scene_switches.sound.name[0] &&
       !rf_audio_bank_declare(&campaign_audio_bank,scene_switches.sound.name,scene_switches.sound.near_distance,scene_switches.sound.volume,scene_switches.sound.rolloff,&index))
        scene_switches.sample=(int32_t)index;
    if(scene_switches.sample>=0 && campaign_sound_start(scene_switches.sample,campaign_clutter_bodies[clutter]->state.position,1,0,1,0)>=0)++rf_scene_switches[4];
    index=(uint32_t)(t-campaign_triggers.items);
    if(t->authored->record.values[0]>=0 && index<scene_switches.triggers)
        (void)rf_timer_set(scene_switches.back+index,now,(int32_t)((double)t->authored->record.values[0]*1000.0));
    for(i=0;i<scene_switches.count && scene_switches.items[i].clutter!=clutter;i++){}
    if(i==scene_switches.count)return;
    if(t->activation.limit!=-1 && (int32_t)t->state.count+1>=t->activation.limit) { /* 439070: worn out */
        --scene_switches.count;memmove(scene_switches.items+i,scene_switches.items+i+1,(scene_switches.count-i)*sizeof(*scene_switches.items));
    } else (void)rf_timer_set(&scene_switches.items[i].due,now,t->state.cooldown_ms); /* 4390d0 */
}
/* 4bf758: whatever the trigger swapped goes back. */
static void scene_switches_tick(int32_t now)
{
    uint32_t i,k;int expired;
    for(i=0;i<scene_switches.triggers && i<campaign_triggers.count;i++)if(scene_switches.back[i]!=-1) {
        const rf_runtime_trigger *t=campaign_triggers.items+i;
        if(rf_timer_expired(scene_switches.back[i],now,&expired) || !expired)continue;
        scene_switches.back[i]=-1;
        for(k=0;k<t->authored->record.link_count && t->links;k++)if(t->links[k].kind==1 || t->links[k].kind==2) {
            uint32_t clutter=scene_switch_clutter(t->links[k].value);if(clutter!=UINT32_MAX)scene_switch_swap(clutter);}
    }
}
/* 518b60: where a point shows, unless it is outside the view. */
static uint32_t scene_switch_point(const rf_visibility_camera *camera,const float at[3],float screen[2])
{
    rf_particle_projected_point p={0};uint32_t i,k;
    for(i=0;i<3;i++)for(k=0;k<3;k++)p.camera[i]+=camera->projection.matrix[i*3+k]*(at[k]-camera->projection.origin[k]);
    if(!(p.camera[2]>0) || fabsf(p.camera[0])>p.camera[2] || fabsf(p.camera[1])>p.camera[2])return 0;
    if(rf_particle_project(&camera->projection.projection,&p) || !(p.flags&1u))return 0;
    screen[0]=(p.screen[0]-320)/(rf_scene_split_view?1:rf_scene_view_squeeze)+320;screen[1]=p.screen[1]; /* the HUD keeps its shape at 16:9 */
    return 1;
}
static int scene_switch_lines(rf_scene_particle_sink sink,void *context,float lines[8][4],uint32_t argb)
{
    uint32_t i,k;
    for(i=0;i<8;i++) {
        rf_particle_draw_vertex v[4]={{0}};float x=floorf(fminf(lines[i][0],lines[i][2])),y=floorf(fminf(lines[i][1],lines[i][3]));
        float w=fabsf(lines[i][2]-lines[i][0]),h=fabsf(lines[i][3]-lines[i][1]);int status;
        if(lines[i][1]==lines[i][3])h=1;else w=1;
        for(k=0;k<4;k++){v[k].screen[0]=x+(k==1 || k==2?w:0);v[k].screen[1]=y+(k>=2?h:0);v[k].reciprocal_w=1;v[k].argb=argb;}
        status=sink(context,v,4,NULL,0x18000u);if(status)return status;
    }
    return RF_OK;
}
static int scene_switches_draw(scene_stream *s,rf_scene_particle_sink sink,void *context)
{
    rf_trigger_actor_facts facts;const rf_visibility_camera *camera=&s->particle_camera;int32_t now=campaign_blackout_now,player=campaign_player_view.handle;uint32_t i,k;int status;
    const float *basis=camera->view.basis,*eye=camera->view.origin;
    if(!scene_switches.count || !campaign_clutter_bodies)return RF_OK;
    status=rf_trigger_actor_resolve(&campaign_entities,&campaign_player_view,-1,-1,&player,1,&facts);if(status)return status==RF_NOT_FOUND?RF_OK:status;
    for(i=0;i<scene_switches.count;i++) {
        const rf_clutter_base_owner *o=campaign_clutter_bodies[scene_switches.items[i].clutter];const rf_runtime_trigger *t=campaign_triggers.items+scene_switches.items[i].trigger;
        rf_trigger_contact_filter filter={0,-1,0,NULL};rf_trigger_gate gate={0};uint32_t room,contact=0,usable=1,mirrored=0;float to[3],edge[3],center2[2],edge2[2],lines[8][4],dot=0;int expired;
        if(!o || !t->authored)continue;room=o->state.first_word?o->state.first_word-1:UINT32_MAX;
        if(room<s->visibility.state.count && !s->visibility.state.rooms[room].visible)continue;
        for(k=0;k<3;k++){to[k]=o->state.position[k]-eye[k];dot+=to[k]*basis[6+k];}
        if(dot<0)continue;
        if(!t->volume.shape)status=rf_trigger_sphere_contact(t->volume.center,t->volume.radius,rf_scene_actor_pose.public_position,&contact);
        else if(t->volume.shape==1)status=rf_trigger_box_contact(t->volume.center,t->volume.matrix,t->volume.size,t->state.flags,
            rf_scene_actor_pose.public_position,rf_scene_actor_pose.position,rf_scene_actor_pose.pending,&contact);
        else continue;
        if(status)return status;if(!contact)continue;
        if(s->particle_frame%3==i%3) {
            status=rf_geometry_collision_ray(s->collision,&campaign_movers,o->state.position,eye,1,NULL,&scene_switches.items[i].hidden);if(status)return status;
        }
        if(scene_switches.items[i].hidden || !scene_switch_point(camera,o->state.position,center2))continue;
        for(k=0;k<3;k++)edge[k]=o->state.position[k]+o->attachment.radius*.6f*(basis[k]+basis[3+k]);
        if(!scene_switch_point(camera,edge,edge2)) {
            mirrored=1;for(k=0;k<3;k++)edge[k]=o->state.position[k]-o->attachment.radius*.6f*(basis[k]+basis[3+k]);
            if(!scene_switch_point(camera,edge,edge2))continue;
        }
        rf_switch_brackets(center2,edge2,mirrored,(float)now*.001f,lines);
        if(scene_switches.items[i].due!=-1) {
            status=rf_timer_expired(scene_switches.items[i].due,now,&expired);if(status)return status;
            if(expired)scene_switches.items[i].due=-1;else usable=0;
        }
        if(t->authored->record.value_byte>4 || rf_trigger_contact_filter_authored(t,facts.handle,-1,&filter))usable=0;
        gate.flags=t->state.flags;gate.activations=(int32_t)t->state.count;gate.limit=t->activation.limit;gate.deadline=t->state.deadline;
        gate.filter=filter.kind;gate.attached=filter.attached;gate.allowed_count=filter.allowed_count;gate.allowed_handles=filter.allowed_handles;
        if(usable){status=rf_trigger_eligible(&gate,&facts,now,1,&usable);if(status)return status;}
        status=scene_switch_lines(sink,context,lines,usable?0xff20c020u:0x80c02020u);if(status)return status;
        ++rf_scene_switches[3];
    }
    return RF_OK;
}
#endif
