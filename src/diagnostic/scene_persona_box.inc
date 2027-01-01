#ifndef RF_SCENE_PERSONA_BOX_INC
#define RF_SCENE_PERSONA_BOX_INC
/* Radio messages (439400): a click (sounds.tbl row 3), the voice .35 s later
 * (439590), another click (row 4) when it is through, and for six seconds,
 * or for as long as the voice, a box with the speaker's portrait, name and
 * words (439610). (4394ce compares a length in seconds with 2000, so its other
 * choice of time never comes up.) The
 * speakers are hud_personas.tbl's (4391e0). Only the portraits that the
 * level's radio messages use are loaded. Include after scene_message_audio.inc. */
#define SCENE_PERSONAS 10
static struct {
    rf_hud_persona rows[SCENE_PERSONAS];uint32_t count;scene_picture pictures[SCENE_PERSONAS];
    rf_audio_declaration sounds[2];int32_t samples[2],index,voice_due,close_due,end_due;
    uint32_t uid;float fade,target;const rf_level_event *event;rf_level_message message;
} scene_persona={.index=-1,.voice_due=-1,.close_due=-1,.end_due=-1};
uint32_t rf_scene_persona[6]; /* speakers, portraits, boxes, frames drawn, clicks, status */
static void scene_persona_stop(void)
{scene_persona.index=-1;scene_persona.voice_due=scene_persona.close_due=scene_persona.end_due=-1;scene_persona.uid=UINT32_MAX;scene_persona.event=NULL;scene_persona.fade=scene_persona.target=0;}
static void scene_persona_close(void)
{
    uint32_t i;for(i=0;i<SCENE_PERSONAS;i++)scene_picture_close(scene_persona.pictures+i);
    scene_persona.count=0;scene_persona_stop();
}
static void scene_persona_open(rf_vpp *ui,rf_vpp *maps,uint32_t map_count,rf_vpp *tables)
{
    rf_vpp_entry entry;rf_audio_declaration *rows;char *text;uint32_t i,count=0;int status;
    scene_persona_close();memset(rf_scene_persona,0,sizeof(rf_scene_persona));memset(scene_persona.sounds,0,sizeof(scene_persona.sounds));
    scene_persona.samples[0]=scene_persona.samples[1]=-1;
    status=rf_vpp_find(tables,"hud_personas.tbl",&entry);
    if(!status && entry.size<=65536 && (text=malloc(entry.size))!=NULL) {
        status=rf_vpp_read(tables,&entry,0,text,entry.size);
        if(!status)status=rf_hud_personas_read(text,entry.size,scene_persona.rows,SCENE_PERSONAS,&scene_persona.count);
        free(text);
    }
    rf_scene_persona[0]=scene_persona.count;rf_scene_persona[5]=(uint32_t)status;if(!scene_persona.count)return;
    if((rows=malloc(256*sizeof(*rows)))!=NULL){if(!rf_sound_table_load(tables,65536,rows,256,&count))for(i=0;i<2 && 3+i<count;i++)scene_persona.sounds[i]=rows[3+i];free(rows);}
    for(i=0;i<campaign_events.count;i++) {
        const rf_level_event *e=&campaign_events.items[i].authored->record;int32_t who;
        if(campaign_events.items[i].state.type!=15 || e->flags[0]!=1 || !(e->values[0]>=0) || !(e->values[0]<(float)scene_persona.count))continue;
        who=(int32_t)e->values[0];if(scene_persona.pictures[who].image.rgba)continue;
        status=scene_picture_open(scene_persona.pictures+who,ui,maps,map_count,scene_persona.rows[who].image,256u*256u*4u);
        if(status)rf_scene_persona[5]=(uint32_t)status;else ++rf_scene_persona[1];
    }
}
static void scene_persona_click(uint32_t which)
{
    uint32_t index;const rf_audio_declaration *d=scene_persona.sounds+which;
    if(scene_persona.samples[which]<0 && d->name[0] && !rf_audio_bank_declare(&campaign_audio_bank,d->name,d->near_distance,d->volume,d->rolloff,&index))scene_persona.samples[which]=(int32_t)index;
    if(scene_persona.samples[which]>=0 && campaign_sound_start(scene_persona.samples[which],scene_actor_body.state.position,1,0,0,0)>=0)++rf_scene_persona[4];
}
static scene_message_voice *scene_persona_voice(uint32_t who)
{
    uint32_t i;for(i=0;i<RF_AUDIO_ORDINARY_SLOTS;i++)if(campaign_message_voices[i].handle && campaign_message_voices[i].route==SCENE_MESSAGE_RADIO && campaign_message_voices[i].key==who)return campaign_message_voices+i;
    return NULL;
}
/* Takes over a radio message; 0 when it isn't one. */
static uint32_t scene_persona_start(const rf_level_event *event,const rf_level_message *message,int32_t now)
{
    scene_message_voice *old;int32_t who;
    if(event->flags[0]!=1 || !(event->values[0]>=0) || !(event->values[0]<(float)scene_persona.count))return 0;
    who=(int32_t)event->values[0];old=scene_persona_voice((uint32_t)who);if(old)campaign_message_release(old);
    scene_persona_click(0);scene_persona.index=who;scene_persona.uid=event->uid;scene_persona.event=event;scene_persona.message=*message;
    scene_persona.fade=scene_persona.target=1;scene_persona.close_due=-1;(void)rf_timer_set(&scene_persona.voice_due,now,350);(void)rf_timer_set(&scene_persona.end_due,now,6000);
    ++rf_scene_persona[2];return 1;
}
static uint32_t scene_persona_reached(int32_t *due,int32_t now)
{
    int expired;if(*due<0 || rf_timer_expired(*due,now,&expired) || !expired)return 0;
    *due=-1;return 1;
}
static void scene_persona_tick(int32_t now)
{
    if(scene_persona.index<0)return;
    if(scene_persona_reached(&scene_persona.voice_due,now)) {
        /* The voice's length, .4 s included, counts from the first click. */
        uint32_t length=scene_persona.event?campaign_message_play(scene_persona.event,scene_persona.message.voice):0;
        (void)rf_timer_set(&scene_persona.close_due,now,length>350?(int32_t)length-350:50);
    }
    if(scene_persona_reached(&scene_persona.close_due,now))scene_persona_click(1);
    if(scene_persona.voice_due<0 && scene_persona.end_due>=0) {
        int expired;const scene_message_voice *voice=scene_persona_voice((uint32_t)scene_persona.index);
        if(!rf_timer_expired(scene_persona.end_due,now,&expired) && expired && (!voice || !campaign_message_active(voice))){scene_persona.end_due=-1;scene_persona.target=0;}
    }
}
/* Whether the box, and not plain text, shows or has shown this message. */
static uint32_t scene_persona_shows(uint32_t uid)
{return particle_draw_stream && particle_draw_stream->hud_assets && !campaign_cutscene_runtime.active && scene_persona.uid==uid;}
static int scene_persona_draw(const rf_hud_assets *a,rf_scene_particle_sink sink,void *context,uint32_t lowered)
{
    rf_persona_box box;int32_t top[2],wide[2],low[2];uint32_t i,k,length,offset=0,lines=0,h=rf_hud_assets_font_height(a,RF_HUD_FONT_TEXT);int status;
    const scene_picture *picture;const char *text=scene_persona.message.text,*name;
    if(scene_persona.index<0)return RF_OK;
    scene_persona.fade=rf_persona_fade(scene_persona.fade,scene_persona.target,scene_step_seconds);
    if(!(scene_persona.fade>0)){scene_persona.index=-1;return RF_OK;} /* uid stays, so that the plain text does not follow */
    status=rf_hud_assets_position(a,30,top);if(!status)status=rf_hud_assets_position(a,33,wide);if(!status)status=rf_hud_assets_position(a,36,low);if(status)return status;
    rf_persona_box_layout(scene_persona.fade,top[1],lowered?low[1]:0,640,rf_hud_assets_color(a,RF_HUD_COLOR_MESSAGE_BACKGROUND),
        rf_hud_assets_color(a,RF_HUD_COLOR_MESSAGE),rf_hud_assets_color(a,RF_HUD_COLOR_DEFAULT),&box);
    for(i=0;i<6;i++)if(box.rects[i].width>0 && box.rects[i].height>0 && (box.rects[i].color>>24)) {
        status=combat_hud_rect(sink,context,(float)box.rects[i].x,(float)box.rects[i].y,(float)box.rects[i].width,(float)box.rects[i].height,box.rects[i].color);if(status)return status;}
    name=scene_persona.rows[scene_persona.index].display[0]?scene_persona.rows[scene_persona.index].display:scene_persona.rows[scene_persona.index].name;
    status=rf_hud_assets_text_width(a,RF_HUD_FONT_TEXT,name,&k);if(status)return status;
    status=scene_hud_text_box(a,sink,context,RF_HUD_FONT_TEXT,name,(float)(box.name_center[0]-(int32_t)k/2),(float)box.name_center[1],0,0,box.name_color);if(status)return status;
    length=(uint32_t)strlen(text);
    while(offset<length && lines<8 && wide[0]>0) {
        char line[SCENE_HUD_LINE_BYTES];uint32_t used,pixels;
        status=scene_hud_message_line(a,text+offset,length-offset,(uint32_t)wide[0],line,&used,&pixels);if(status)return status;
        if(!used)break;offset+=used;
        status=scene_hud_text_box(a,sink,context,RF_HUD_FONT_TEXT,line,(float)box.text[0],(float)(box.text[1]+(int32_t)(lines++*h)),0,0,box.text_color);if(status)return status;
    }
    picture=scene_persona.pictures+scene_persona.index;
    if(picture->image.rgba) {
        rf_particle_draw_vertex v[4]={{0}};
        for(k=0;k<4;k++) {
            uint32_t right=k==1 || k==2,bottom=k>=2;
            v[k].screen[0]=(float)(box.image[0]+(right?(int32_t)picture->width:0));v[k].screen[1]=(float)(box.image[1]+(bottom?(int32_t)picture->height:0));
            v[k].uv[0]=right?(float)picture->width/(float)picture->image.width:0;v[k].uv[1]=bottom?(float)picture->height/(float)picture->image.height:0;
            v[k].reciprocal_w=1;v[k].argb=box.text_color;
        }
        status=sink(context,v,4,&picture->image,RF_PARTICLE_NORMAL_MODE);if(status)return status;
    }
    ++rf_scene_persona[3];return RF_OK;
}
#endif
