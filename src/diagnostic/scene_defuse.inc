/* Pictures and sounds of the final bomb's panel, loaded with the one level
 * that has it. Everything here is optional: without a file the puzzle plays on
 * without that picture or sound. */
#define SCENE_DEFUSE_SOUNDS 9u
static struct {
    uint32_t ready;scene_picture pictures[RF_DEFUSE_PICTURES];
    rf_audio_declaration sounds[SCENE_DEFUSE_SOUNDS]; /* sounds.tbl rows 52..57, then the three warnings */
    int32_t samples[SCENE_DEFUSE_SOUNDS];uint32_t hum,ending;
} scene_defuse_art;
uint32_t rf_scene_defuse_art[4]; /* pictures loaded, bytes, sounds named, last status */
static uint32_t scene_defuse_play(uint32_t slot)
{
    uint32_t index,handle=0;int32_t voice;
    if(slot>=SCENE_DEFUSE_SOUNDS || !scene_defuse_art.sounds[slot].name[0])return 0;
    if(scene_defuse_art.samples[slot]<0) {
        const rf_audio_declaration *d=scene_defuse_art.sounds+slot;
        if(rf_audio_bank_declare(&campaign_audio_bank,d->name,d->near_distance,d->volume,d->rolloff,&index))return 0;
        scene_defuse_art.samples[slot]=(int32_t)index;
    }
    voice=campaign_sound_start(scene_defuse_art.samples[slot],scene_actor_body.state.position,1,0,0,0);
    if(voice<0 || rf_audio_voice_ids_resolve(&campaign_device_voice_ids,&campaign_audio_mixer,voice,&handle))return 0;
    return handle;
}
static uint32_t scene_defuse_playing(uint32_t handle)
{
    uint32_t index=handle&0xffffu;
    return handle && index<RF_AUDIO_VOICES && campaign_audio_mixer.voices[index].handle==handle && campaign_audio_mixer.voices[index].active;
}
static void scene_defuse_stop(uint32_t *handle)
{
    if(scene_defuse_playing(*handle)) {
        uint32_t index=*handle&0xffffu;
        if(campaign_audio_events.stop)campaign_audio_events.stop(campaign_audio_events_context,*handle);
        (void)rf_audio_voice_stop(&campaign_audio_mixer,*handle);
        if(campaign_spatial_voices[index].handle==*handle)memset(campaign_spatial_voices+index,0,sizeof(*campaign_spatial_voices));
    }
    *handle=0;
}
static void scene_defuse_art_close(void)
{
    uint32_t i;for(i=0;i<RF_DEFUSE_PICTURES;i++)scene_picture_close(scene_defuse_art.pictures+i);
    scene_defuse_stop(&scene_defuse_art.hum);memset(&scene_defuse_art,0,sizeof(scene_defuse_art));
}
static void scene_defuse_art_open(rf_vpp *ui,rf_vpp *maps,uint32_t map_count,rf_vpp *tables)
{
    static const char *const warnings[3]={"L20S3_PAA_02.wav","L20S3_PAA_03.wav","atomic.wav"}; /* 5976b8 */
    rf_audio_declaration *rows;uint32_t i,count=0,found=0;
    scene_defuse_art_close();memset(rf_scene_defuse_art,0,sizeof(rf_scene_defuse_art));
    for(i=0;i<campaign_events.count;i++)found|=campaign_events.items[i].state.type==86;
    if(!found)return;
    for(i=0;i<RF_DEFUSE_PICTURES;i++) {
        int status=scene_picture_open(scene_defuse_art.pictures+i,ui,maps,map_count,rf_defuse_picture_names[i],1024u*512u*4u);
        if(status)rf_scene_defuse_art[3]=(uint32_t)status;
        else {++rf_scene_defuse_art[0];rf_scene_defuse_art[1]+=scene_defuse_art.pictures[i].image.bytes;}
    }
    for(i=0;i<SCENE_DEFUSE_SOUNDS;i++)scene_defuse_art.samples[i]=-1;
    rows=malloc(256*sizeof(*rows));
    if(rows) {
        int status=rf_sound_table_load(tables,65536,rows,256,&count);
        for(i=0;!status && i<6 && 52+i<count;i++)scene_defuse_art.sounds[i]=rows[52+i];
        if(status)rf_scene_defuse_art[3]=(uint32_t)status;free(rows);
    }
    for(i=0;i<3;i++) { /* 43b652 */
        rf_audio_declaration *d=scene_defuse_art.sounds+6+i;
        strcpy(d->name,warnings[i]);d->near_distance=5;d->volume=1;d->rolloff=1;
    }
    for(i=0;i<SCENE_DEFUSE_SOUNDS;i++)rf_scene_defuse_art[2]+=scene_defuse_art.sounds[i].name[0]!=0;
    scene_defuse_art.ready=scene_defuse_art.pictures[RF_DEFUSE_BACKGROUND].image.rgba && scene_defuse_art.pictures[RF_DEFUSE_BRIGHT].image.rgba;
}
static int scene_defuse_draw(rf_scene_particle_sink sink,void *context,const rf_defuse_state *panel,uint32_t held)
{
    rf_defuse_item items[RF_DEFUSE_ITEMS];uint32_t sizes[RF_DEFUSE_PICTURES][2],count,i,k;int status;
    for(i=0;i<RF_DEFUSE_PICTURES;i++){sizes[i][0]=scene_defuse_art.pictures[i].width;sizes[i][1]=scene_defuse_art.pictures[i].height;}
    count=rf_defuse_compose(panel,held,sizes,items);
    for(i=0;i<count;i++) {
        const rf_defuse_item *item=items+i;const scene_picture *picture=scene_defuse_art.pictures+item->picture;
        rf_particle_draw_vertex v[4]={{0}};int32_t height=item->height;float tall=(float)item->source_height;
        if(!picture->image.rgba || item->width<=0 || height<=0)continue;
        if(item->picture==RF_DEFUSE_DOOR && item->y+height>RF_DEFUSE_DOOR_CLIP) {
            int32_t kept=RF_DEFUSE_DOOR_CLIP-item->y;if(kept<=0)continue;
            tall*=(float)kept/(float)height;height=kept;
        }
        for(k=0;k<4;k++) {
            uint32_t right=k==1 || k==2,bottom=k>=2;
            v[k].screen[0]=(float)(item->x+(right?item->width:0));v[k].screen[1]=(float)(item->y+(bottom?height:0));
            v[k].uv[0]=right?(float)item->source_width/(float)picture->image.width:0;
            v[k].uv[1]=bottom?tall/(float)picture->image.height:0;
            v[k].reciprocal_w=1;v[k].argb=0xffffffffu;
        }
        status=sink(context,v,4,&picture->image,RF_PARTICLE_NORMAL_MODE);if(status)return status;
    }
    return RF_OK;
}
