/* The Driller's other views (scene_driller_views.inc) and the gun in the
 * Fighter's cockpit (scene_cockpit_gun.inc). */
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"vehicle views line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void)
{
    static rf_model_attachment places[3];rf_static_model_tags tags={places,3,0};float body[3]={10,20,30},basis[9]={0,0,-1,0,1,0,1,0,0};
    static const char *const names[3]={"view_left","view_rear","view_right"};
    float position[3],orientation[3][3],angle=0,speed=0,pose[12],place[3]={1,2,3},eye[3]={4,5,6},flat[9]={1,0,0,0,1,0,0,0,1};uint32_t i,k,n;
    for(i=0;i<3;i++){strcpy(places[i].name,names[i]);places[i].parent=-1;places[i].rotation[3]=1;places[i].position[i]=(float)i+1;}
    scene_driller_views_reset();
    /* The front view leaves the camera alone; on foot, alternate fire does nothing. */
    memset(position,0,12);memset(orientation,0,36);
    scene_driller_views_tick(0,1,body);scene_driller_views_tick(0,0,body);
    CHECK(!scene_driller_views_camera(&tags,body,basis,position,orientation) && position[0]==0 && !scene_driller_views.shown);
    /* One turn for each pull, however long. */
    for(n=1;n<=5;n++) {
        float want[3];
        for(k=0;k<9;k++)scene_driller_views_tick(1,1,body);scene_driller_views_tick(1,0,body);
        CHECK(rf_scene_driller_views[0]==n && rf_scene_driller_views[1]==(n&3));
        memset(position,0,12);CHECK(!scene_driller_views_camera(&tags,body,basis,position,orientation));
        CHECK(scene_driller_views.shown==((n&3)!=0));if(!(n&3))continue;
        i=(n&3)-1;for(k=0;k<3;k++)want[k]=body[k]+((float)i+1)*basis[i*3+k];
        for(k=0;k<3;k++)CHECK(fabsf(position[k]-want[k])<1e-4f);
        for(k=0;k<9;k++)CHECK(fabsf(((float*)orientation)[k]-basis[k])<1e-4f);
    }
    /* Getting out keeps the view. A model without the place shows the front. */
    scene_driller_views_tick(0,0,body);CHECK(scene_driller_views.view==1);tags.count=0;
    CHECK(!scene_driller_views_camera(&tags,body,basis,position,orientation) && !scene_driller_views.shown);
    /* The gun: full speed in .25 s, four turns a second, still after one more. */
    for(i=0;i<15;i++)scene_cockpit_gun_turn(&angle,&speed,1,1/60.f);CHECK(fabsf(speed-SCENE_COCKPIT_GUN_FASTEST)<1e-3f);
    angle=0;for(i=0;i<60;i++)scene_cockpit_gun_turn(&angle,&speed,1,1/60.f);CHECK(speed==SCENE_COCKPIT_GUN_FASTEST && fabsf(angle/6.2831853f-4)<.01f);
    for(i=0;i<61;i++)scene_cockpit_gun_turn(&angle,&speed,0,1/60.f);CHECK(speed==0);
    scene_cockpit_gun_pose(place,1.5707963f,eye,flat,pose);
    CHECK(fabsf(pose[1]-1)<1e-5f && fabsf(pose[3]+1)<1e-5f && pose[8]==1 && pose[9]==5 && pose[10]==7 && pose[11]==9);
    puts("SCENE_VEHICLE_VIEWS PASS");return 0;
}
