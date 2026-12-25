/* Port-owned tester aid, read-only for the game: Back + White + right trigger
 * writes down the prop under the crosshair, where the player stands and how
 * far the prop is above whatever is below it. The platform appends the text
 * to a file (rf_scene_mark_sink). Boxes are the models' own part bounds. */
#define SCENE_MARK_RANGE 60.0f
static uint32_t scene_mark_held,scene_mark_pending;
uint32_t rf_scene_mark_count;
char rf_scene_mark_text[1536]; /* last record; also read by the harness */
int (*rf_scene_mark_sink)(const char *text,uint32_t bytes);
void rf_scene_mark_button(uint32_t held){if(held&&!scene_mark_held)scene_mark_pending=1;scene_mark_held=!!held;}

typedef struct scene_mark_prop {const char *kind,*name;uint32_t uid;float position[3],authored[3],minimum[3],maximum[3];} scene_mark_prop;
/* Prop n: clutter first, then the items on the ground. 0 = nothing there now. */
static int scene_mark_prop_at(const scene_stream *stream,uint32_t n,scene_mark_prop *out)
{
    float lo[3]={-.2f,-.2f,-.2f},hi[3]={.2f,.2f,.2f};const float *m;uint32_t i,k,c;
    memset(out,0,sizeof(*out));
    if(n<campaign_clutter_records.count) {
        const rf_level_clutter *record=campaign_clutter_records.items+n;const rf_clutter_base_owner *owner;uint32_t model;
        if(!campaign_clutter_bodies || !(owner=campaign_clutter_bodies[n]) || (owner->state.flags&(2u|0x4000u)) ||
           rf_object_registry_lookup(&campaign_registry,owner->state.handle)!=&owner->state)return 0;
        out->kind="prop";out->name=record->class_name;out->uid=record->uid;m=owner->matrix;
        memcpy(out->position,owner->state.position,12);memcpy(out->authored,record->position,12);
        model=campaign_clutter_model_slots?campaign_clutter_model_slots[n]:UINT32_MAX;
        if(campaign_clutter_models && model<campaign_clutter_model_count) {
            const rf_model_collision_resource *r=&campaign_clutter_models[model].collision;
            for(i=0;(int32_t)i<r->part_count;i++)for(k=0;k<3;k++){
                if(!i || r->parts[i].minimum[k]<lo[k])lo[k]=r->parts[i].minimum[k];
                if(!i || r->parts[i].maximum[k]>hi[k])hi[k]=r->parts[i].maximum[k];}
        }
    } else {
        const rf_level_item *item;int kind;
        n-=campaign_clutter_records.count;
        if(n>=stream->pickups.count || !stream->pickup_taken || stream->pickup_taken[n])return 0;
        item=stream->pickups.items+n;kind=pickup_class(item->class_name);if(kind<0)return 0;
        out->kind="item";out->name=item->class_name;out->uid=item->uid;m=&item->orientation[0][0];
        memcpy(out->position,item->position,12);memcpy(out->authored,item->position,12);
        if(kind && stream->pickup_resources) {
            const rf_static_render_resource *r=&stream->pickup_resources[kind-1].model;
            for(i=0;i<(uint32_t)r->part_count;i++)for(k=0;k<3;k++){
                if(!i || r->parts[i].minimum[k]<lo[k])lo[k]=r->parts[i].minimum[k];
                if(!i || r->parts[i].maximum[k]>hi[k])hi[k]=r->parts[i].maximum[k];}
        }
    }
    for(c=0;c<8;c++)for(k=0;k<3;k++){
        float v=out->position[k]+(c&1?hi:lo)[0]*m[k]+(c&2?hi:lo)[1]*m[3+k]+(c&4?hi:lo)[2]*m[6+k];
        if(!isfinite(v))return 0;
        if(!c || v<out->minimum[k])out->minimum[k]=v;
        if(!c || v>out->maximum[k])out->maximum[k]=v;
    }
    return out->name!=NULL;
}
/* Clearance under a prop: the level straight below its middle, and the top of
 * any other prop below it. 99 = nothing within 20 m. */
static float scene_mark_gap(const scene_stream *stream,uint32_t self,const scene_mark_prop *prop,const char **below)
{
    float start[3],down[3]={0,-20.5f,0},gap=99;rf_geometry_world_sweep_hit hit={0};uint32_t matched=0,n,total;
    scene_mark_prop other;*below="nothing";
    start[0]=(prop->minimum[0]+prop->maximum[0])*.5f;start[1]=prop->minimum[1]+.5f;start[2]=(prop->minimum[2]+prop->maximum[2])*.5f;
    if(start[1]>prop->maximum[1])start[1]=prop->maximum[1];
    if(!rf_geometry_collision_world_sweep(stream->collision,0x460u,start,down,0,1,&hit,&matched) && matched){
        gap=prop->minimum[1]-hit.hit.point[1];*below="level";}
    total=campaign_clutter_records.count+stream->pickups.count;
    for(n=0;n<total;n++){
        float space;
        if(n==self || !scene_mark_prop_at(stream,n,&other) || start[0]<other.minimum[0] || start[0]>other.maximum[0] ||
           start[2]<other.minimum[2] || start[2]>other.maximum[2])continue;
        space=prop->minimum[1]-other.maximum[1];
        if(space>-.25f && space<gap){gap=space;*below=other.name;}
    }
    return gap;
}
static uint32_t scene_mark_put(uint32_t at,const char *text)
{
    while(*text && at+1<sizeof(rf_scene_mark_text))rf_scene_mark_text[at++]=*text++;
    rf_scene_mark_text[at]=0;return at;
}
static uint32_t scene_mark_number(uint32_t at,float value)
{
    char text[24];int32_t n;
    if(!(value>-100000.f && value<100000.f))return scene_mark_put(at," ?");
    n=(int32_t)(value*1000.f+(value<0?-.5f:.5f));
    snprintf(text,sizeof(text)," %s%d.%03d",n<0?"-":"",(int)(n<0?-n:n)/1000,(int)(n<0?-n:n)%1000);
    return scene_mark_put(at,text);
}
static uint32_t scene_mark_point(uint32_t at,const float *v){uint32_t k;for(k=0;k<3;k++)at=scene_mark_number(at,v[k]);return at;}
static void scene_mark_tick(scene_stream *stream)
{
    const float *eye=rf_scene_gameplay_eye,*forward=actor_look.eye_orientation+6;
    float delta[3],wall=SCENE_MARK_RANGE,score[5];uint32_t order[5],kept=0,total,n,i,k,matched=0,at=0;
    rf_geometry_world_sweep_hit hit={0},cover;scene_mark_prop prop;const char *below;char text[64];float sight[3];uint32_t blocked;
    if(!scene_mark_pending)return;
    scene_mark_pending=0;
    if(!stream || !stream->collision)return;
    for(k=0;k<3;k++)delta[k]=forward[k]*SCENE_MARK_RANGE;
    if(!rf_geometry_collision_world_sweep(stream->collision,0x460u,eye,delta,0,1,&hit,&matched) && matched)wall=hit.hit.fraction*SCENE_MARK_RANGE;
    /* Rank: props whose box the crosshair ray enters, nearest first; then the
     * others in plain sight by angle from the crosshair. */
    total=campaign_clutter_records.count+stream->pickups.count;
    for(n=0;n<total;n++){
        float near=0,far=wall+1.f,value,length=0,along=0;uint32_t inside=1;
        if(!scene_mark_prop_at(stream,n,&prop))continue;
        for(k=0;k<3;k++){
            float middle=(prop.minimum[k]+prop.maximum[k])*.5f-eye[k],a,b;length+=middle*middle;along+=middle*forward[k];
            if(fabsf(forward[k])<1e-6f){if(eye[k]<prop.minimum[k] || eye[k]>prop.maximum[k])inside=0;continue;}
            a=(prop.minimum[k]-eye[k])/forward[k];b=(prop.maximum[k]-eye[k])/forward[k];
            if(a>b){float swap=a;a=b;b=swap;}
            if(a>near)near=a;if(b<far)far=b;
        }
        length=sqrtf(length);if(length>SCENE_MARK_RANGE || length<.01f)continue;
        if(inside && near<=far)value=near;
        else{float angle=1.f-along/length;if(angle>.1f)continue;
            /* In view: the level may stop the sight line only within 1 m of the prop. */
            for(k=0;k<3;k++)sight[k]=(prop.minimum[k]+prop.maximum[k])*.5f-eye[k];
            blocked=0;memset(&cover,0,sizeof(cover));
            if(!rf_geometry_collision_world_sweep(stream->collision,0x460u,eye,sight,0,1,&cover,&blocked) &&
               blocked && cover.hit.fraction*length<length-1.f)continue;
            value=1000.f+angle*1000.f;}
        for(i=kept;i && score[i-1]>value;i--)if(i<5){score[i]=score[i-1];order[i]=order[i-1];}
        if(i<5){score[i]=value;order[i]=n;if(kept<5)++kept;}
    }
    ++rf_scene_mark_count;
    snprintf(text,sizeof(text),"mark %u level ",(unsigned)rf_scene_mark_count);at=scene_mark_put(0,text);
    at=scene_mark_put(at,campaign_current_level);
    at=scene_mark_put(at,"\r\n  eye");at=scene_mark_point(at,eye);
    at=scene_mark_put(at," looking");at=scene_mark_point(at,forward);
    at=scene_mark_put(at,"\r\n  crosshair meets the level at");
    if(matched)at=scene_mark_point(at,hit.hit.point);else at=scene_mark_put(at," nothing");
    at=scene_mark_put(at,"\r\n");
    for(i=0;i<kept;i++){
        float space;
        if(!scene_mark_prop_at(stream,order[i],&prop))continue;
        space=scene_mark_gap(stream,order[i],&prop,&below);
        at=scene_mark_put(at,score[i]<1000.f?"  aimed ":"  near ");at=scene_mark_put(at,prop.kind);
        snprintf(text,sizeof(text)," uid %u ",(unsigned)prop.uid);at=scene_mark_put(at,text);at=scene_mark_put(at,prop.name);
        at=scene_mark_put(at," at");at=scene_mark_point(at,prop.position);
        at=scene_mark_put(at," authored");at=scene_mark_point(at,prop.authored);
        at=scene_mark_put(at," bottom");at=scene_mark_number(at,prop.minimum[1]);
        at=scene_mark_put(at," gap");at=scene_mark_number(at,space);
        at=scene_mark_put(at," above ");at=scene_mark_put(at,below);at=scene_mark_put(at,"\r\n");
    }
    {int failed=!rf_scene_mark_sink || rf_scene_mark_sink(rf_scene_mark_text,at);
     if(kept && scene_mark_prop_at(stream,order[0],&prop))
         snprintf(rf_scene_pickup_notice,sizeof(rf_scene_pickup_notice),"%s %u: %.24s",failed?"NOT SAVED":"Marked",(unsigned)rf_scene_mark_count,prop.name);
     else snprintf(rf_scene_pickup_notice,sizeof(rf_scene_pickup_notice),"%s %u: no prop, place noted",failed?"NOT SAVED":"Marked",(unsigned)rf_scene_mark_count);}
    campaign_pickup_notice_frame=combat_frame==UINT32_MAX?0:combat_frame;
}
