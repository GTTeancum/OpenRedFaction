#ifndef RF_SCENE_VEHICLE_CARRY_LEVEL_INCLUDED
#define RF_SCENE_VEHICLE_CARRY_LEVEL_INCLUDED
/* Load_Level 4bb970: the player's host (426fc0) gets the same travel bit 0x800
 * as the player, plus +814 bit 0x400, so the vehicle he sits in arrives with
 * him. Only the named-marker arrival does this; with the event's first flag
 * set (0064607c) the player travels alone to the new level's start.
 * The arrival is one extra record in the new level's entity section, copied
 * from a vehicle of the same class there. Practical limit: a destination with
 * no vehicle of that class has no room set aside for its model, so the player
 * arrives on foot, as before. UID is a port key, never an authored one. */
enum {SCENE_VEHICLE_CARRY_UID=0x7f00ca01};
typedef struct scene_vehicle_carry_state {
    uint32_t profile,locked;float position[3],basis[9];
    float velocity[3],health,armor;int32_t primary,secondary;
} scene_vehicle_carry_state;
static scene_vehicle_carry_state scene_vehicle_carry;
static uint32_t scene_vehicle_carry_exported; /* Leaving a level in a vehicle. */
static uint32_t scene_vehicle_carry_pending;  /* Placed in the next level, not yet boarded. */
static uint32_t scene_vehicle_carry_present;  /* This level holds the extra vehicle. */
static void *scene_vehicle_carry_section;
/* exports,arrivals,no class in destination,boarded,loads,status,profile,reserved */
uint32_t rf_scene_vehicle_carry[8];
static const char *scene_vehicle_carry_class(uint32_t profile)
{
    static const char *const names[6]={NULL,"Driller01","APC","Jeep01","sub","Fighter01"};
    return profile<6?names[profile]:NULL;
}
static void scene_vehicle_carry_install(rf_level *level)
{
    void *data=NULL;uint32_t bytes=0;const char *name=scene_vehicle_carry_class(scene_vehicle_carry.profile);int status;
    scene_vehicle_carry_present=0;
    status=name?rf_level_entities_add_vehicle(level,name,SCENE_VEHICLE_CARRY_UID,scene_vehicle_carry.position,
        scene_vehicle_carry.basis,scene_vehicle_carry.locked,512u*1024u,&data,&bytes):RF_RANGE;
    if(!status)status=rf_level_override_section(level,0x30000,data,bytes);
    rf_scene_vehicle_carry[5]=(uint32_t)status;rf_scene_vehicle_carry[6]=scene_vehicle_carry.profile;
    if(status){if(status==RF_NOT_FOUND)++rf_scene_vehicle_carry[2];free(data);return;}
    free(scene_vehicle_carry_section);scene_vehicle_carry_section=data;scene_vehicle_carry_present=1;
}
/* A new level was opened: drop the previous level's copy. */
static void scene_vehicle_carry_level_begin(const rf_level *level)
{
    uint32_t i;
    for(i=0;level&&i<4;i++)if(scene_vehicle_carry_section&&level->overrides[i].data==scene_vehicle_carry_section)return;
    free(scene_vehicle_carry_section);scene_vehicle_carry_section=NULL;
    scene_vehicle_carry_present=scene_vehicle_carry_pending=0;
}
void rf_scene_vehicle_carry_place(rf_level *level,const rf_level_transition_request *request,
    const float departing[3],uint32_t placed)
{
    uint32_t i;float flat[3],length;
    if(!scene_vehicle_carry_exported)return;
    scene_vehicle_carry_exported=0;
    if(!level||!request||!departing||!placed||(request->flags[0]&255u))return;
    for(i=0;i<3;i++)scene_vehicle_carry.position[i]+=level->player_position[i]-departing[i];
    scene_vehicle_carry_install(level);if(!scene_vehicle_carry_present)return;
    scene_vehicle_carry_pending=1;++rf_scene_vehicle_carry[1];
    /* The seat view can pitch and roll; the body that steps out later cannot. */
    flat[0]=level->player_orientation[2][0];flat[1]=0;flat[2]=level->player_orientation[2][2];
    length=sqrtf(flat[0]*flat[0]+flat[2]*flat[2]);
    if(!(length>.001f)){flat[0]=0;flat[2]=1;length=1;}
    flat[0]/=length;flat[2]/=length;
    memcpy(level->player_orientation[2],flat,12);
    level->player_orientation[1][0]=level->player_orientation[1][2]=0;level->player_orientation[1][1]=1;
    level->player_orientation[0][0]=flat[2];level->player_orientation[0][1]=0;level->player_orientation[0][2]=-flat[0];
}
#endif
