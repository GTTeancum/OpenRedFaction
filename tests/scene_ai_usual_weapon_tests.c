/* Who an enemy's weapon is for: full reserves, no blast at close quarters, and
 * shots that leave the gun (425280, 425700, 401701, 401930, 41b4c0). */
#include <stdio.h>
#include <math.h>
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"usual weapon line%d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void)
{
    static scene_stream scene;static rf_geometry_collision_world world;static campaign_npc_body npc;
    static rf_entity_seed seed;static rf_entity_seed_class cls;
    rf_collision_solid_view mover={0};rf_collision_face face={0};float vertices[4][3]={{-4,-4,8},{4,-4,8},{4,4,8},{-4,4,8}};
    float target[3]={0,0,20},eye[3]={0,0,20},origin[3],ray[3]={0,0,3};uint32_t i,hold,changed;
    scene.collision=&world;campaign_npc_bodies=&npc;campaign_npc_body_count=1;campaign_seeds.items=&seed;campaign_seeds.classes=&cls;campaign_seeds.class_count=1;
    for(i=0;i<3;i++)npc.look.orientation[i*4]=npc.body.state.orientation[i*4]=1;
    campaign_weapon_supply.names.count=8;campaign_weapon_supply.definitions[3]=(rf_weapon_acquire_definition){2,120,16};
    campaign_rocket_id=5;campaign_fusion_id=6;campaign_grenade_id=7;campaign_rocket.damage_radius=10;
    /* 425280: the reserve of an ordinary gun is never empty for long. */
    npc.view.weapons[0]=3;CHECK(!scene_npc_out_of_ammo(0,1,&changed) && !changed && npc.inventory.reserve[2]==120 && npc.view.weapons[0]==3);
    /* A launcher that is the class's own weapon stays, but waits. */
    campaign_base_motions.classes=calloc(1,sizeof(*campaign_base_motions.classes));CHECK(campaign_base_motions.classes);
    campaign_base_motions.classes[0].default_weapons.primary=5;npc.view.weapons[0]=5;
    CHECK(!scene_npc_blast_hold(&scene,0,10,target,eye,&hold) && !hold && !npc.combat_due);
    target[2]=eye[2]=4.9f;CHECK(!scene_npc_blast_hold(&scene,0,10,target,eye,&hold) && hold && npc.combat_due==40);
    target[2]=eye[2]=5.1f;CHECK(!scene_npc_blast_hold(&scene,0,10,target,eye,&hold) && !hold);
    /* A wall eight units ahead lies within the blast of ten, whatever stands before it. */
    face.vertices=vertices;face.count=4;face.plane[2]=-1;face.plane[3]=8;face.minimum[0]=face.minimum[1]=-4;face.maximum[0]=face.maximum[1]=4;face.minimum[2]=face.maximum[2]=8;
    mover.flat_faces=&face;mover.flat_count=1;
    for(i=0;i<3;i++){mover.input_matrix[i][i]=mover.output_matrix[i][i]=1;mover.minimum[i]=-9;mover.maximum[i]=9;}
    campaign_movers.views=&mover;campaign_movers.count=1;
    CHECK(!scene_npc_blast_hold(&scene,0,10,target,eye,&hold) && hold);campaign_movers.count=0;
    /* 401930: 25.8 degrees to any side, about the target's middle or its eyes. */
    target[0]=eye[0]=0;target[1]=0;target[2]=eye[2]=10;eye[1]=20;CHECK(scene_npc_faces(&npc,target,eye));
    npc.view.flags_810=0x400u;CHECK(!scene_npc_faces(&npc,target,eye));npc.view.flags_810=0;
    target[1]=5.2f;CHECK(!scene_npc_faces(&npc,target,eye));target[1]=4.7f;CHECK(scene_npc_faces(&npc,target,eye));
    /* No model to hold a gun: from the eyes, unchanged. */
    scene_npc_shot_line(&npc,3,UINT32_MAX,eye,0,origin,ray);CHECK(!origin[0] && !origin[2] && ray[2]==3 && !scene_npc_shot_eye);
    puts("USUAL_WEAPON PASS");return 0;
}
