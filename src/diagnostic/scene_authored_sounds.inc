#ifndef RF_SCENE_AUTHORED_SOUNDS_INC
#define RF_SCENE_AUTHORED_SOUNDS_INC
/* Sounds that weapons.tbl and entity.tbl name beside the ordinary shot:
 *   426893..4268ac a shot fired under water has "$Underwater Launch:" in place
 *          of its launch sound, and none where the weapon names none.
 *   4269ab a class with "$Force Launch Sound:" uses that for every weapon.
 *   4ad6b1 the sights' "$Zoom Sound:" plays flat while they close in.
 *   4c5205 a thrown charge that sticks has the "+Stick Sound:" of the surface,
 *          or the first one.
 *   4272f7, 427403 "$AttachSnd:" and "$DetachSnd:" as a rider gets in or out.
 *   41f070 "$Engine Rev Fwd Sound:" or "Back" when a ridden vehicle that had
 *          stood still moves off.
 * $Zoom and +Stick name a file with its near distance and volume (434620). */
enum {SCENE_SOUND_CLASSES=192,SCENE_SOUND_VEHICLES=7,SCENE_SOUND_REVS=8,SCENE_SOUND_SLOTS=24};
static struct {
    struct {int16_t launch,alternate,silent,wet,zoom,stick[10];} weapon[64];
    int16_t vehicle[SCENE_SOUND_VEHICLES][4],forced[SCENE_SOUND_CLASSES]; /* vehicle: in, out, forward, back */
    struct {uint32_t handle,stood,ridden,seen;int32_t voice;} rev[SCENE_SOUND_REVS];
    int32_t zoom_voice;uint32_t declared;char spark[64]; /* 4c31cc "$Spark VFX:", for 4ac254 */
} scene_sounds;
uint32_t rf_scene_authored_sounds[8]; /* wet shots, forced, zooms, sticks, boardings, exits, moving off, table rows */
static void scene_sounds_reset(void)
{
    memset(&scene_sounds,0,sizeof(scene_sounds));memset(scene_sounds.weapon,-1,sizeof(scene_sounds.weapon));
    memset(scene_sounds.vehicle,-1,sizeof(scene_sounds.vehicle));memset(scene_sounds.forced,-1,sizeof(scene_sounds.forced));
    scene_sounds.zoom_voice=-1;memset(rf_scene_authored_sounds,0,sizeof(rf_scene_authored_sounds));
}
static const char *scene_sound_word(const char *p,char *out,size_t size)
{
    size_t n=0;
    while(*p && *p!='"')++p;if(*p=='"')++p;
    while(*p && *p!='"'){if(n+1<size)out[n++]=*p;++p;}
    out[n]=0;return *p?p+1:p;
}
static int16_t scene_sound_named(const char *value)
{
    char name[64];int32_t group=-1;
    scene_sound_word(value,name,sizeof(name));
    if(!name[0] || rf_foley_find(&campaign_foley,name,&group))return -1;
    ++rf_scene_authored_sounds[7];return (int16_t)group;
}
static int16_t scene_sound_file(const char *value)
{
    char name[64],*end;double range[2]={0,0};uint32_t i,index;
    value=scene_sound_word(value,name,sizeof(name));
    for(i=0;i<2;i++){while(*value && strchr(" \t,",*value))++value;range[i]=strtod(value,&end);if(end==value)return -1;value=end;}
    if(!name[0] || scene_sounds.declared==SCENE_SOUND_SLOTS || campaign_audio_bank.count>INT16_MAX ||
       rf_audio_bank_declare(&campaign_audio_bank,name,(float)range[0],(float)range[1],1,&index))return -1;
    ++scene_sounds.declared;++rf_scene_authored_sounds[7];return (int16_t)index;
}
static uint32_t scene_sound_weapon_line(int32_t weapon,const char *line,const char *value)
{
    static const char *const surfaces[10]={"default","rock","metal","flesh","water","lava","solid","sand","ice","glass"};
    char surface[32];uint32_t i;
    if(!strncmp(line,"$Launch:",8))scene_sounds.weapon[weapon].launch=scene_sound_named(value);
    else if(!strncmp(line,"$Alt Launch:",12))scene_sounds.weapon[weapon].alternate=scene_sound_named(value);
    else if(!strncmp(line,"$Silent Launch:",15))scene_sounds.weapon[weapon].silent=scene_sound_named(value);
    else if(!strncmp(line,"$Underwater Launch:",19))scene_sounds.weapon[weapon].wet=scene_sound_named(value);
    else if(!strncmp(line,"$Zoom Sound:",12))scene_sounds.weapon[weapon].zoom=scene_sound_file(value);
    else if(!strncmp(line,"+Stick Sound:",13)) {
        value=scene_sound_word(value,surface,sizeof(surface));
        for(i=9;i;i--){size_t n=0;while(surface[n] && (surface[n]|32)==surfaces[i][n])++n;if(!surface[n] && !surfaces[i][n])break;}
        scene_sounds.weapon[weapon].stick[i]=scene_sound_file(value);
    } else if(!strncmp(line,"$Spark VFX:",11))scene_sound_word(value,scene_sounds.spark,sizeof(scene_sounds.spark));
    else return 0;
    return 1;
}
/* After the level's audio and classes: entity.tbl. Optional throughout. */
static int scene_sounds_classes_load(rf_vpp *tables)
{
    static const char *const vehicles[SCENE_SOUND_VEHICLES]={"","Driller01","APC","Jeep01","sub","Fighter01","masako_fighter"};
    static const char *const labels[4]={"$AttachSnd:","$DetachSnd:","$Engine Rev Fwd Sound:","$Engine Rev Back Sound:"};
    rf_vpp_entry entry;char *text,*line,*next,name[64];uint32_t i,vehicle=0;int32_t cls=-1;int status;
    if(!tables)return RF_OK;
    status=rf_vpp_find(tables,"entity.tbl",&entry);if(status)return status==RF_NOT_FOUND?RF_OK:status;
    if(!entry.size || entry.size>1024u*1024u)return RF_RANGE;
    text=malloc(entry.size+1u);if(!text)return RF_IO;
    status=rf_vpp_read(tables,&entry,0,text,entry.size);if(status){free(text);return status;}
    text[entry.size]=0;
    for(line=text;line && *line;line=next) {
        char *p=line;next=strpbrk(line,"\r\n");if(next){*next++=0;while(*next=='\r' || *next=='\n')++next;}
        while(*p==' ' || *p=='\t')++p;
        if(!strncmp(p,"$Name:",6)) {
            const char *own;cls=-1;vehicle=0;scene_sound_word(p+6,name,sizeof(name));
            for(i=0;i<campaign_seeds.class_count && i<SCENE_SOUND_CLASSES;i++)
                if(!scene_turret_class_name(&campaign_seeds,i,&own) && !strcmp(own,name)){cls=(int32_t)i;break;}
            for(i=1;i<SCENE_SOUND_VEHICLES;i++)if(!strcmp(vehicles[i],name))vehicle=i;
        } else if(cls>=0 && !strncmp(p,"$Force Launch Sound:",20))scene_sounds.forced[cls]=scene_sound_named(p+20);
        else if(vehicle)for(i=0;i<4;i++)if(!strncmp(p,labels[i],strlen(labels[i])))scene_sounds.vehicle[vehicle][i]=scene_sound_named(p+strlen(labels[i]));
    }
    free(text);return RF_OK;
}
/* The group a shot of the player's sounds with; -1 for none. */
static int32_t scene_sound_launch(int32_t group,const float position[3])
{
    int32_t weapon=campaign_selected_weapon();double d=0;uint32_t k;
    if(!rf_scene_player_swim[2] || weapon<0 || weapon>=64 || group<0)return group;
    for(k=0;k<3;k++){double x=(double)position[k]-scene_actor_body.state.position[k];d+=x*x;}
    if(d>9 || (group!=scene_sounds.weapon[weapon].launch && group!=scene_sounds.weapon[weapon].alternate &&
       group!=scene_sounds.weapon[weapon].silent))return group;
    ++rf_scene_authored_sounds[0];return scene_sounds.weapon[weapon].wet;
}
static int32_t scene_sound_forced(uint32_t slot)
{
    uint32_t cls=slot<campaign_npc_body_count && campaign_seeds.items?campaign_seeds.items[slot].class_index:SCENE_SOUND_CLASSES;
    int32_t group=cls<SCENE_SOUND_CLASSES?scene_sounds.forced[cls]:-1;
    if(group>=0)++rf_scene_authored_sounds[1];
    return group;
}
static void scene_sound_zoom(uint32_t change)
{
    static const float here[3];int32_t weapon=campaign_selected_weapon();
    if(!change)return;
    if(scene_sounds.zoom_voice>=0)campaign_ambient_stop_voice(NULL,scene_sounds.zoom_voice);
    scene_sounds.zoom_voice=-1;
    if(change!=RF_WEAPON_SCOPE_START || weapon<0 || weapon>=64 || scene_sounds.weapon[weapon].zoom<0)return;
    scene_sounds.zoom_voice=campaign_sound_start(scene_sounds.weapon[weapon].zoom,here,1,0,0,0);++rf_scene_authored_sounds[2];
}
/* 0 when the weapon names no such sound. */
static uint32_t scene_sound_stick(int32_t weapon,uint32_t material,const float position[3])
{
    int32_t sample;
    if(weapon<0 || weapon>=64)return 0;
    sample=scene_sounds.weapon[weapon].stick[material<10?material:0];if(sample<0)sample=scene_sounds.weapon[weapon].stick[0];
    if(sample<0)return 0;
    (void)campaign_sound_start(sample,position,1,0,1,0);++rf_scene_authored_sounds[3];return 1;
}
/* 434d00(group, 0): the first sound of the set. */
static int32_t scene_sound_first(int32_t group,const float position[3])
{
    if(group<0 || (uint32_t)group>=campaign_foley.group_count || !campaign_foley.groups[group].count)return -1;
    return campaign_sound_start(campaign_foley.samples[campaign_foley.groups[group].first],position,1,0,1,0);
}
static void scene_sound_vehicle(uint32_t handle,uint32_t profile,uint32_t ridden,uint32_t live,const float position[3],
    const float velocity[3],const float forward[3])
{
    uint32_t i,n=SCENE_SOUND_REVS;double speed=0,along=0;
    campaign_pain_audio_context audio={&combat_sound_random,RF_OK,rf_scene_weapon_audio,0};
    if(!handle || profile>=SCENE_SOUND_VEHICLES)return;
    for(i=0;i<SCENE_SOUND_REVS && n==SCENE_SOUND_REVS;i++)if(scene_sounds.rev[i].handle==handle)n=i;
    if(n==SCENE_SOUND_REVS) {
        for(i=0;i<SCENE_SOUND_REVS && n==SCENE_SOUND_REVS;i++)if(!scene_sounds.rev[i].handle)n=i;
        if(n==SCENE_SOUND_REVS)return;
        memset(scene_sounds.rev+n,0,sizeof(scene_sounds.rev[n]));scene_sounds.rev[n].handle=handle;
        scene_sounds.rev[n].voice=-1;scene_sounds.rev[n].ridden=ridden; /* whoever sits there already did not just get in */
    }
    if(!live){scene_sounds.rev[n].ridden=ridden;return;}
    if(ridden!=scene_sounds.rev[n].ridden) {
        scene_sounds.rev[n].ridden=ridden;++rf_scene_authored_sounds[ridden?4:5];
        (void)scene_sound_first(scene_sounds.vehicle[profile][ridden?0:1],position);
    }
    if(!ridden || (scene_sounds.vehicle[profile][2]<0 && scene_sounds.vehicle[profile][3]<0))return;
    for(i=0;i<3;i++){speed+=(double)velocity[i]*velocity[i];along+=(double)velocity[i]*forward[i];}
    if(!(speed>.1)){scene_sounds.rev[n].stood=1;return;}
    if(!scene_sounds.rev[n].stood)return;
    scene_sounds.rev[n].stood=0;
    if(scene_sounds.rev[n].voice>=0 && campaign_pain_audio_playing(&audio,scene_sounds.rev[n].voice))return;
    scene_sounds.rev[n].voice=scene_sound_first(scene_sounds.vehicle[profile][along>0?2:3],position);++rf_scene_authored_sounds[6];
}
#endif
