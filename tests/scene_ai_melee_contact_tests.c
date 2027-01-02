#include <stdio.h>
#include <math.h>
#include <string.h>
#include "../src/diagnostic/scene.c"
#include "../src/diagnostic/scene_ai_melee_contact.inc"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"AI melee line%d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void)
{
    scene_stream scene={0};rf_geometry_collision_world world={0};rf_physics_body target={0};
    rf_physics_sphere sphere={0};rf_collision_solid_view mover={0};rf_collision_face face={0};
    float start[3]={2,0,0},delta[3]={-2,0,0};uint32_t i,contact;
    float vertices[4][3]={{1,-2,-2},{1,2,-2},{1,2,2},{1,-2,2}};
    scene.collision=&world;target.allocated_bytes=1;target.spheres.items=&sphere;target.spheres.count=1;sphere.radius=.5f;
    for(i=0;i<3;i++){target.state.orientation[i*4]=1;target.state.bounds.minimum[i]=-.5f;target.state.bounds.maximum[i]=.5f;}
    CHECK(!campaign_enemy_melee_contact(&scene,start,delta,2.6f,&target,6,0,&contact) && contact);
    CHECK(!campaign_enemy_melee_contact(&scene,start,delta,1,&target,6,0,&contact) && !contact);
    delta[2]=3;
    CHECK(!campaign_enemy_melee_contact(&scene,start,delta,2.6f,&target,6,0,&contact) && !contact);delta[2]=0;
    /* 4c7ee3: the blow's own width reaches past the thin line (radius .5), and no further. */
    {float aside[3]={2,0,.9f},ray[3]={-2.6f,0,0},time=1;
     CHECK(!combat_body(aside,ray,&target,1,&time) && combat_body_swept(aside,ray,&target,.5f,1,&time) && time>0 && time<1);
     aside[2]=1.01f;CHECK(!combat_body_swept(aside,ray,&target,.5f,1,&time));
     scene_tracer_weapons[7].velocity=20;scene_tracer_weapons[7].lifetime=.15f;scene_tracer_weapons[7].radius=.5f;
     CHECK(fabsf(scene_melee_reach(7,9)-3)<1e-5f && scene_melee_reach(8,9)==9 && scene_melee_radius(7)==.5f && !scene_melee_radius(8));}
    /* 4c77a0: it goes where the attacker looks, not at whoever stepped aside. */
    {campaign_npc_body owner={0};float eye[3]={3,-1,4},out[3];owner.look.orientation[8]=1;
     CHECK(scene_ai_melee_swing(&owner,eye,out) && out[0]==0 && out[1]==-1 && fabsf(out[2]-5)<1e-5f);}
    face.vertices=vertices;face.count=4;face.plane[0]=1;face.plane[3]=-1;
    face.minimum[0]=face.maximum[0]=1;face.minimum[1]=face.minimum[2]=-2;face.maximum[1]=face.maximum[2]=2;
    mover.flat_faces=&face;mover.flat_count=1;
    for(i=0;i<3;i++){mover.input_matrix[i][i]=mover.output_matrix[i][i]=1;mover.minimum[i]=-2;mover.maximum[i]=2;}
    campaign_movers.views=&mover;campaign_movers.count=1;
    CHECK(!campaign_enemy_melee_contact(&scene,start,delta,2.6f,&target,6,0,&contact) && !contact);
    puts("NPC melee target contact, reach and cover admission pass");return 0;
}
