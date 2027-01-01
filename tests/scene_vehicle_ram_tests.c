/* An APC or a Driller that runs into the level (scene_vehicle_ram.inc). */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"vehicle ram line %d: %s\n",__LINE__,#x);return 1;}}while(0)
static struct {float normal[3],offset;uint32_t material,solid;} wall;
static int query(void *context,const rf_collision_body_query *q,rf_geometry_body_hit *h,uint32_t *found)
{
    float a=0,b=0;uint32_t k;(void)context;*found=0;
    for(k=0;k<3;k++){a+=q->start[k]*wall.normal[k];b+=q->end[k]*wall.normal[k];}
    a-=wall.offset+q->spheres[0].radius;b-=wall.offset+q->spheres[0].radius;
    if(a<0||b>=0)return RF_OK;
    memset(h,0,sizeof(*h));h->contact.fraction=a/(a-b);memcpy(h->contact.normal,wall.normal,12);
    for(k=0;k<3;k++)h->contact.point[k]=q->start[k]+(q->end[k]-q->start[k])*h->contact.fraction-wall.normal[k]*q->spheres[0].radius;
    h->contact.material=wall.material;h->solid=wall.solid;h->room=3;h->face=9;*found=1;return RF_OK;
}
static uint32_t drive(scene_vehicle_collision *c,float speed,float turn)
{
    rf_vehicle_rigid_state now={0};rf_vehicle_rigid_proposal next={0},out;uint32_t k;
    now.orientation[0]=now.orientation[8]=cosf(turn);now.orientation[4]=1;now.orientation[2]=-sinf(turn);now.orientation[6]=sinf(turn);
    for(k=0;k<3;k++){now.velocity[k]=now.orientation[6+k]*speed;next.velocity[k]=now.velocity[k];next.position[k]=now.velocity[k]*.1f;}
    memcpy(next.orientation,now.orientation,36);c->ram->route=0;
    if(scene_vehicle_collision_resolve(c,&now,&next,&out))return 99;
    return c->ram->route;
}
int main(void)
{
    static scene_stream s;rf_collision_body_sphere body={{0,0,0},1};scene_vehicle_ram ram={0};scene_vehicle_collision c={0};
    static scene_passive_vehicle parked[1];
    c.spheres=&body;c.count=1;c.radius=1;c.query=query;c.ram=&ram;ram.speed=10;
    wall.normal[2]=-1;wall.offset=-1.2f;wall.solid=UINT32_MAX;
    ram.class_flags=0x200;
    CHECK(drive(&c,9.6f,0)==RF_CONTACT_SURFACE_APC);          /* 92% of the squared speed */
    CHECK(ram.hit.room==3&&ram.hit.face==9&&fabsf(ram.hit.contact.point[2]-1.2f)<1e-4f);
    CHECK(drive(&c,9.4f,0)==0);                                /* 88% */
    CHECK(drive(&c,9.9f,.3f)==RF_CONTACT_SURFACE_APC&&drive(&c,9.9f,.5f)==0); /* head-on only */
    wall.solid=2;CHECK(drive(&c,9.9f,0)==0);wall.solid=UINT32_MAX; /* a lift door stays whole */
    ram.class_flags=0x400;wall.material=1;CHECK(drive(&c,9.9f,0)==0);
    wall.material=8;CHECK(drive(&c,3.1f,0)==RF_CONTACT_SURFACE_DRILLER&&drive(&c,2.9f,0)==0);
    /* 4278e0: any vehicle thuds nose first, at over 45% of its speed. */
    ram.class_flags=0;wall.material=1;ram.thud=0;
    CHECK(drive(&c,4.4f,0)==0&&!ram.thud);CHECK(drive(&c,4.6f,0)==0&&ram.thud&&fabsf(ram.thud_at[2]-1.2f)<1e-4f);ram.thud=0;
    CHECK(drive(&c,9,1.2f)==0&&!ram.thud);wall.solid=2;CHECK(drive(&c,9,0)==0&&ram.thud);wall.solid=UINT32_MAX;
    campaign_contact_sound_group=-1;CHECK(!scene_vehicle_thud(&ram)&&!ram.thud&&rf_scene_vehicle_thud[0]==1&&!rf_scene_vehicle_thud[1]);
    c.ram=NULL;{rf_vehicle_rigid_state now={0};rf_vehicle_rigid_proposal next={0},out;
        now.orientation[0]=now.orientation[4]=now.orientation[8]=1;memcpy(next.orientation,now.orientation,36);
        next.position[2]=1;now.velocity[2]=next.velocity[2]=10;CHECK(!scene_vehicle_collision_resolve(&c,&now,&next,&out)&&out.position[2]<.21f);}
    /* The hit costs the APC 75 health, with or without a hole. */
    {rf_vehicle_rigid_state body={0};body.orientation[0]=body.orientation[4]=body.orientation[8]=1;
     campaign_passive_vehicles=parked;campaign_passive_vehicle_count=1;parked[0].handle=77;
     parked[0].damage.state.effects.handle=77;parked[0].damage.state.effects.health=500;parked[0].damage.state.effects.class_health=500;
     ram.route=RF_CONTACT_SURFACE_APC;
     CHECK(!scene_vehicle_ram_flush(&s,60,&ram,77,&body,3,NULL,0));
     CHECK(parked[0].damage.state.effects.health==425&&!ram.route&&rf_scene_vehicle_ram[0]==1);
     CHECK(!scene_vehicle_ram_flush(&s,61,&ram,77,&body,3,NULL,0)&&parked[0].damage.state.effects.health==425);}
    puts("SCENE_VEHICLE_RAM PASS");return 0;
}
