#ifndef RF_LEVEL_H
#define RF_LEVEL_H
#include "rf/object_registry.h"
#include "rf/entity.h"
#include "rf/vpp.h"
#include "rf/player.h"
#include "rf/text_language.h"

#define RF_LEVEL_MAX_SECTIONS 128
#define RF_LEVEL_NAME_CAPACITY 256
typedef struct rf_level_section {
    uint32_t type, offset, size;
} rf_level_section;
typedef struct rf_level {
    rf_vpp *archive; /* Caller retains ownership and keeps archive open. */
    rf_vpp_entry entry;
    uint32_t version, timestamp, section_count;
    char name[RF_LEVEL_NAME_CAPACITY], mod[RF_LEVEL_NAME_CAPACITY];
    rf_level_section sections[RF_LEVEL_MAX_SECTIONS];
    float player_position[3];
    float player_orientation[3][3]; /* Rows reordered from disk 2,0,1. */
    /* Replacement payloads (rf_level_override_section); borrowed, the caller
     * keeps them alive while the level is in use. */
    struct {const unsigned char *data;uint32_t type,size;} overrides[4];
} rf_level;
/* Serve section `type` from `data` instead of the file (e.g. the PS2 bot
 * paths and bots for a PC multiplayer map). A section the file lacks is
 * added. Up to four overrides; data is borrowed. */
int rf_level_override_section(rf_level *level,uint32_t type,const void *data,uint32_t size);

typedef struct rf_level_geomod_settings {char texture[64];uint32_t hardness;} rf_level_geomod_settings;
/* v180 section900 prefix: owned texture name and stored hardness, unchanged
 * on error. Trailing lighting/fog fields are outside this reader. Hardness
 * semantics/region precedence are not implied by decoding the integer. */
int rf_level_geomod_settings_decode(const void *,uint32_t,rf_level_geomod_settings *);
int rf_level_geomod_settings_read(const rf_level *,rf_level_geomod_settings *);
typedef struct rf_level_lighting {unsigned char color[4],directional;} rf_level_lighting;
typedef struct rf_level_message {uint32_t id;char voice[64],text[512];} rf_level_message;
/* Bounded mission-table lookup; legacy entry points remain English. Selected
 * missing/empty/(gr)/(fr) placeholder text falls back per message to English.
 * Voice names and received-message history are unchanged. Errors preserve output. */
int rf_level_message_parse_language(const void *data,uint32_t bytes,uint32_t id,
    uint32_t language,rf_level_message *result);
int rf_level_message_read_language(const rf_level *level,uint32_t id,uint32_t language,rf_level_message *result);
int rf_level_message_parse(const void *data,uint32_t bytes,uint32_t id,rf_level_message *result);
int rf_level_message_read(const rf_level *level,uint32_t id,rf_level_message *result);
/* v180 section900 /4618b0: initial RGBA and directional switch after texture
 * name and its integer field. Original switch==1 creates a directional
 * source instead; other switch values select ambient. No allocation;
 * unrelated properties remain serialized. Failure preserves output. */
int rf_level_lighting_read(const rf_level *,rf_level_lighting *);
/* Distance fog that follows the lighting fields (4618b0): colour, near, far.
 * far_distance<=0 means no fog. kept holds the distance while Fog_State has
 * the fog off (646018). */
typedef struct rf_level_fog {
    unsigned char color[4];float near_distance,far_distance,kept;} rf_level_fog;
int rf_level_fog_read(const rf_level *,rf_level_fog *);
/* Fog_State: 4bcc10 on, 4bcc20 off. */
void rf_level_fog_state(rf_level_fog *,uint32_t on);

/* Reads directory and player start only; other section payloads remain on disc.
 * Supports the installed campaign's v180 format. Clears result on failure. */
int rf_level_open(rf_level *level, rf_vpp *archive, const char *name);
/* Shared first-pass campaign resolver: search levels1/2/3.vpp in order.
 * The output archive must be closed/zero initialized. On success the level
 * borrows that archive; caller closes it after releasing all level owners.
 * No geometry/material allocation. Failure preserves both outputs. Missing or
 * corrupt required archives fail immediately; absent destination is NOT_FOUND. */
int rf_level_campaign_open(rf_level *level,rf_vpp *archive,const char *directory,const char *name);
const rf_level_section *rf_level_find(const rf_level *level, uint32_t type);
int rf_level_read(const rf_level *level, const rf_level_section *section,
                  uint32_t offset, void *data, uint32_t size);

typedef struct rf_geo_region {
    int32_t uid;uint16_t flags,hardness;
    float shallow_depth,position[3],file_basis[9],dimensions[3],radius;
} rf_geo_region;
/* Decode a v180 section200 payload without allocation. NULL output validates
 * and counts. Errors preserve output/count. Basis retains serialized order;
 * interpretation/region precedence and destruction are separate operations. */
int rf_level_geo_regions_decode(const void *data,uint32_t bytes,
    rf_geo_region *out,uint32_t capacity,uint32_t *count);

/* Installed v180 section10000: borrowed packed node indices. Full payload
 * validation precedes publication; NULL name validates without selecting.
 * UINT32_MAX placeholders validate but cannot resolve to a playable path.
 * Empty names return NOT_FOUND. Output is preserved on failure; caller retains
 * data for the path lifetime. */
typedef struct rf_level_waypoint_path {const unsigned char *indices;uint32_t count;} rf_level_waypoint_path;
int rf_level_waypoint_find(const void *data,uint32_t bytes,uint32_t navigation_count,
    const char *name,rf_level_waypoint_path *result);
uint32_t rf_level_waypoint_node(const rf_level_waypoint_path *path,uint32_t index);

typedef struct rf_level_navigation_node {
    rf_entity_navigation_candidate candidate;
    uint32_t uid,oriented;float orientation[3][3];
    const uint32_t *tags;uint32_t tag_count;
} rf_level_navigation_node;
typedef struct rf_level_owned_navigation {
    void *storage;rf_level_navigation_node *nodes;
    rf_entity_navigation_reference *references;
    uint32_t count,allocated_bytes;
} rf_level_owned_navigation;
/* v180 section20000 / original463d50 and40e9e0. Two bounded streaming passes;
 * one allocation owns nodes, references, tags and ordered unique neighbors.
 * Budget includes owner and allocation, excluding allocator overhead/stack.
 * Empty destination required; failures preserve it. Keep source stable during
 * open; it may close afterward. Close clears owner and invalidates borrowers.
 * Unknown/query scratch and absent matrices start at deterministic zero in the
 * port; original constructor preserves those bytes. order_key follows the
 * port's contiguous node addresses, not an assumed original heap ordering.
 * This does not initialize routes, run visibility, or dispatch AI. */
int rf_level_owned_navigation_open(const rf_level *level,uint32_t budget,
    rf_level_owned_navigation *result);
void rf_level_owned_navigation_close(rf_level_owned_navigation *navigation);

/* One reusable routing workspace borrows authored node candidates. It owns
 * mutable adjacency copies (+2 slots/global), two endpoint reference slots,
 * and count+2 search scratch words. Keys become1..count+2, preserving order
 * while reserving zero for absent predecessors. Endpoint candidates are NULL
 * until the request owner binds persistent goal/start nodes. Serialized use;
 * borrowers and source must outlive requests and retained movement routes. */
typedef struct rf_level_navigation_workspace {
    void *storage;rf_entity_navigation_reference *references;
    rf_entity_navigation_token_list *adjacency;uint32_t *scratch;
    uint32_t count,allocated_bytes;
} rf_level_navigation_workspace;
/* Empty destination; budget includes owner/allocation but not source or
 * allocator overhead. Failure preserves destination. Close clears workspace. */
int rf_level_navigation_workspace_open(const rf_level_owned_navigation *source,uint32_t budget,
    rf_level_navigation_workspace *result);
void rf_level_navigation_workspace_close(rf_level_navigation_workspace *workspace);

typedef struct rf_level_clutter {
    uint32_t uid;float position[3],matrix[3][3];
    const char *class_name,*name,*resource_name; /* resource_name is the410d30 skin variant. */
    uint32_t enabled;
    const uint8_t *raw;uint32_t bytes,common_offset,common_count,links_offset,link_count;
} rf_level_clutter;
typedef struct rf_level_owned_clutter {
    void *storage;rf_level_clutter *items;uint32_t count,allocated_bytes;
} rf_level_owned_clutter;
/* Original465220/464f90 version180 authored records, not runtime factories.
 * One allocation owns compact records, raw section and terminated names. Raw
 * spans preserve common pairs, links and ignored bytes. Offsets are relative
 * to each record's raw pointer. Names must not contain embedded NUL. Budget
 * includes owner and storage, excluding allocator overhead/stack. Source must
 * stay stable during open and may close afterward. Empty destination required;
 * errors preserve it. Close clears owner and invalidates all borrowed data. */
int rf_level_owned_clutter_open(const rf_level *level,uint32_t budget,rf_level_owned_clutter *result);
void rf_level_owned_clutter_close(rf_level_owned_clutter *clutter);
/* Read one retained association word without unaligned pointer casts. */
int rf_level_clutter_link(const rf_level_clutter *clutter,uint32_t index,uint32_t *result);
typedef struct rf_level_entity {
    int32_t uid;float position[3],orientation[3][3];
    char class_name[256],script_name[256],state_animation[256],skin[256];
    uint32_t offset,bytes; /* Entity-section-relative raw span for future fields. */
    /* Authored instance overrides: empty preserves the class default; "none"
     * explicitly disables that weapon category. Names are not resolved here. */
    char primary_weapon[RF_LEVEL_NAME_CAPACITY],secondary_weapon[RF_LEVEL_NAME_CAPACITY];
} rf_level_entity;
typedef struct rf_level_entity_reader {
    const rf_level *level;rf_level_section section;uint32_t cursor,count,index;
} rf_level_entity_reader;
typedef struct rf_level_item {
    uint32_t uid;float position[3],orientation[3][3];
    char class_name[256],script_name[256];
    int32_t quantity,respawn_seconds,team;uint8_t common_flag;
    uint32_t offset,bytes;
} rf_level_item;
typedef struct rf_level_owned_items {rf_level_item *items;uint32_t count,allocated_bytes;} rf_level_owned_items;
/* v180 pickup section40000. Disk format evidence: docs/LEVEL-ITEMS.md.
 * Streaming reader has no allocation and preserves output/cursor on failure.
 * Exact section exhaustion required. Common flag/team are retained verbatim.
 * No gameplay creation, table defaults, pickup acceptance or respawn scheduling. */
int rf_level_items_begin(const rf_level *,rf_level_entity_reader *);
int rf_level_item_next(rf_level_entity_reader *,rf_level_item *);
/* One bounded allocation; empty destination required. Source may close after
 * success. Budget includes owner/records, excluding allocator metadata. */
int rf_level_owned_items_open(const rf_level *,uint32_t budget,rf_level_owned_items *);
void rf_level_owned_items_close(rf_level_owned_items *);

/* v180 section 0x30000 format reader; no gameplay entity creation. Caller keeps
 * level/archive alive. Sequential bounded reads, no heap allocation. next returns
 * NOT_FOUND after exact section exhaustion; errors preserve reader and output. */
/* v180 movement regions, section 0xD00. Reuses the bounded reader cursor;
 * no allocation. Runtime output is the 64-byte region used by 45cca0.
 * Errors preserve reader/output; exhaustion requires exact section length. */
int rf_level_regions_begin(const rf_level *level,rf_level_entity_reader *reader);
int rf_level_region_next(rf_level_entity_reader *reader,rf_player_movement_region *region);
typedef struct rf_level_owned_regions {
    rf_player_movement_region *items;uint32_t count,allocated_bytes;
} rf_level_owned_regions;
/* One allocation for stable runtime regions. Budget includes owner+records,
 * excluding allocator overhead. Empty destination required; errors preserve it.
 * Source may close after success. Empty section allocates no heap storage. */
int rf_level_owned_regions_open(const rf_level *level,uint32_t budget,rf_level_owned_regions *result);
void rf_level_owned_regions_close(rf_level_owned_regions *regions);
int rf_level_entities_begin(const rf_level *level,rf_level_entity_reader *reader);
int rf_level_entity_next(rf_level_entity_reader *reader,rf_level_entity *entity);
/* Full validated scan for one UID; duplicates are FORMAT, absent UID is
 * NOT_FOUND. Output unchanged on failure, including later malformed records. */
int rf_level_entity_find(const rf_level *level,int32_t uid,rf_level_entity *entity);
typedef struct rf_level_owned_entity {
    rf_level_entity record;
    const uint8_t *raw; /* Complete record bytes, including undecoded fields. */
} rf_level_owned_entity;
typedef struct rf_level_owned_entities {
    void *storage;rf_level_owned_entity *items;uint32_t count,allocated_bytes;
} rf_level_owned_entities;
/* One allocation; budget includes owner, records and raw bytes, excluding
 * allocator overhead/stack. Empty destination required, errors preserve it.
 * Source stays stable during open and may close afterward. No runtime entity
 * construction/registration. Close clears the owner and is repeatable. */
int rf_level_owned_entities_open(const rf_level *level,uint32_t budget,rf_level_owned_entities *result);
void rf_level_owned_entities_close(rf_level_owned_entities *entities);
typedef struct rf_level_entity_spawn {
    uint32_t relationship_51c,friendliness,byte_28,creation_flags,endgame_if_killed;
    int32_t seat_host_uid; /* Authored initial seat host; -1 absent, other values unresolved here. */
} rf_level_entity_spawn;
/* Extract recovered 464010 fields from a retained v180 record. Allocation-free,
 * checks raw span boundaries/exact exhaustion; errors preserve output. This is
 * a projection of validated input, not complete factory state initialization. */
int rf_level_entity_spawn_read(const rf_level_owned_entity *entity,rf_level_entity_spawn *result);
/* 46423b/464246 ->46498d..4649be: second byte in the six-byte block
 * following the two relationship strings; exactly1 starts vehicle lamps ON.
 * Validates the complete retained v180 span without changing spawn ABI. */
int rf_level_entity_headlamp_read(const rf_level_owned_entity *entity,uint32_t *enabled);
/* 464010: byte 12 of the 17 late switches sets +814 bit 0x80, the same bit the
 * Never_Leave_Vehicle event sets: a player who boards it cannot step out. */
int rf_level_entity_never_leave_read(const rf_level_owned_entity *entity,uint32_t *locked);
/* A copy of the level's entity section with one extra visible, driverless,
 * full-health vehicle: the first record of `class_name`, given `uid` and this
 * pose. NOT_FOUND when the level has none. Caller frees *data. */
int rf_level_entities_add_vehicle(const rf_level *level,const char *class_name,int32_t uid,
    const float position[3],const float orientation[9],uint32_t locked,uint32_t budget,void **data,uint32_t *bytes);

typedef struct rf_level_entity_ai {
    uint32_t enabled,mode,attack_style;int32_t fov_degrees;
} rf_level_entity_ai;
/*46423b/464996: exact1 in the second early switch enables actor810 bit10000.
 *4643ad/4643bf retain the two AI bytes;464319 reads signed instance FOV.
 * Validates the complete v180 record, without changing spawn ABI or inferring
 * combat from affiliation. Values are authored inputs, not a live AI state. */
int rf_level_entity_ai_read(const rf_level_owned_entity *,rf_level_entity_ai *);
/*464563/46457c ->464c36/464c3c: v180 final switch and optional float
 * override AI528/52c. Full raw-record validation, no allocation/spawn ABI
 * change. Disabled value retains original15; enabled range must be finite,
 * positive and at most1000000 (same supported authored weapon-range bound).
 * Errors preserve output. This immutable input does not own live AI state. */
typedef struct rf_level_entity_combat_range {uint32_t enabled;float range;} rf_level_entity_combat_range;
/* Retained v180 switches: bit0 Timeout permission, bit1 no Humming,
 * bit2 ordinary Use/Timeout exclusion. No actor flags or gameplay mutation. */
int rf_level_entity_chatter_flags_read(const rf_level_owned_entity *entity,uint32_t *flags);
int rf_level_entity_combat_range_read(const rf_level_owned_entity *,rf_level_entity_combat_range *);
/* 464884: first of the 17 v180 switches, actor810 bit100000: this actor runs
 * its waypoint paths; without it 4270f0/4023b0 walk them. */
int rf_level_entity_run_read(const rf_level_owned_entity *entity,uint32_t *run);
/* 464010: heading limits in degrees (entity+550/+54c), the entity whose
 * sighting sends this one after the player (+768) and the linked Alarm event
 * (+76c); absent links are UINT32_MAX. Errors preserve the result. */
typedef struct rf_level_entity_camera {
    int32_t minimum_yaw,maximum_yaw;uint32_t alert_uid,event_uid;
} rf_level_entity_camera;
int rf_level_entity_camera_read(const rf_level_owned_entity *entity,rf_level_entity_camera *result);
/* 464010 per-character behaviour switches, each set only when the authored
 * byte is exactly 1 ("never leave" is any nonzero). Errors preserve the
 * result. */
enum rf_level_entity_switch {
    RF_ENTITY_SWITCH_READY=1u,          /* 810|0x10, 7d0|1 */
    RF_ENTITY_SWITCH_ONLY_PLAYER=2u,    /* 7d0|0x80 */
    RF_ENTITY_SWITCH_HOLSTERED=4u,      /* 408f00: 7d0|0x300 */
    RF_ENTITY_SWITCH_DEAF=8u,           /* 7d0|0x800 */
    RF_ENTITY_SWITCH_IGNORE_TERRAIN=16u,/* 7d0|0x1000 */
    RF_ENTITY_SWITCH_PERFECT_AIM=32u,   /* 814|4 */
    RF_ENTITY_SWITCH_KEEP_CORPSE=64u,   /* 814|8 */
    RF_ENTITY_SWITCH_NEVER_FLEE=128u,   /* 814|0x10 */
    RF_ENTITY_SWITCH_NEVER_LEAVE=256u,  /* 814|0x80 */
    RF_ENTITY_SWITCH_FADE_CORPSE=512u,  /* 810|0x4000000 */
    RF_ENTITY_SWITCH_HELMET=1024u       /* 464892: 810|0x200000 */
};
int rf_level_entity_switches_read(const rf_level_owned_entity *entity,uint32_t *switches);
/* 464010: the last two strings name the clutter classes this character holds,
 * left hand then right ("none" when empty). */
int rf_level_entity_hands_read(const rf_level_owned_entity *entity,char result[2][RF_LEVEL_NAME_CAPACITY]);
/* 464010 -> 416940: a named corpse pose means the character is placed dead,
 * lying in the last frame of that action. Empty for living characters. */
int rf_level_entity_corpse_pose_read(const rf_level_owned_entity *entity,char result[RF_LEVEL_NAME_CAPACITY]);
/* "Cower from weapon" switch (entity+810 bit 0x800000). */
int rf_level_entity_cower_read(const rf_level_owned_entity *entity,uint32_t *cower);

/*464212/464225 ->46483c..464874: authored default waypoint name and mode.
 * Full retained-record validation, no ABI/hash change; preserves output on error. */
int rf_level_entity_waypoint_read(const rf_level_owned_entity *,char result[2][RF_LEVEL_NAME_CAPACITY]);
/*464db1/464df2: final left/right held-clutter strings, separate from weapon
 * names. Validates the full raw record; outputs unchanged on errors. */
int rf_level_entity_held_clutter_read(const rf_level_owned_entity *,char result[2][RF_LEVEL_NAME_CAPACITY]);

typedef struct rf_level_entity_vitals {float health,armor;} rf_level_entity_vitals;
/* Retained v180 instance values, before class clamping. Exactly -1 inherits;
 * other finite values override (including zero and other negative values).
 * Full raw-span validation; cached UID may differ after DEV identity remapping.
 * No allocation or output change on failure. */
int rf_level_entity_vitals_read(const rf_level_owned_entity *entity,rf_level_entity_vitals *result);
/*464353: third instance loadout string, later resolved to actor82c at464c60.
 * Independently reads the retained span; does not expand/hash rf_level_entity.
 * Empty/unknown names are caller policy. Complete span validation and no output
 * change on failure; cached UID may have been remapped by DEV construction. */
int rf_level_entity_death_item_read(const rf_level_owned_entity *,char result[RF_LEVEL_NAME_CAPACITY]);
typedef struct rf_level_group {
    char name[256],sounds[4][256];
    uint32_t offset,bytes,key_offset,key_count,legacy_offset,legacy_count;
    uint32_t ids_offset[2],ids_count[2],mode,unknown;
    uint8_t header[2],flags[6];
    float sound_values[4];
} rf_level_group;
typedef struct rf_level_group_key {
    uint32_t uid,offset,bytes,links[3];
    float position[3],orientation[3][3],timing[5],rotation;
    char label[256];uint8_t flag;
} rf_level_group_key;
typedef struct rf_level_group_reader {
    const rf_level *level;rf_level_section section;uint32_t cursor,count,index;
} rf_level_group_reader;
typedef struct rf_level_ambient_sound {
    uint32_t uid,header_byte,flags,offset,bytes;
    float position[3];char name[256];float near_distance,volume,rolloff;
} rf_level_ambient_sound;
typedef rf_level_group_reader rf_level_ambient_reader;
typedef struct rf_level_owned_ambient {
    rf_level_ambient_sound *items;uint32_t count,allocated_bytes;
} rf_level_owned_ambient;
/* v180 section500 / original461ff0 read order. Header byte is retained raw;
 * its normalized return is ignored by the original loader. Finite floats,
 * bounded names and exact section exhaustion required. Errors preserve outputs.
 * This owns authored records, not successful runtime sound registrations. */
int rf_level_ambient_begin(const rf_level *level,rf_level_ambient_reader *reader);
int rf_level_ambient_next(rf_level_ambient_reader *reader,rf_level_ambient_sound *record);
/* Budget includes owner and records; caller supplies an empty owner. The
 * successful owner outlives the archive; missing section returns RF_NOT_FOUND. */
int rf_level_owned_ambient_open(const rf_level *level,uint32_t budget,rf_level_owned_ambient *result);
void rf_level_owned_ambient_close(rf_level_owned_ambient *sounds);
typedef rf_level_group_reader rf_level_light_reader;
typedef struct rf_level_light {
    uint32_t offset,bytes,uid;char name[256],script[256];
    float position[3],orientation_disk[9];uint32_t header_byte,flags;uint8_t color[4];
    float radius,inner_angle,outer_delta,cone_scale;uint32_t profile;float length,cycle[6];
} rf_level_light;
#include "rf/effect.h"
typedef struct rf_level_light_activation {
    /* visibility is the constructor shadow mode at original source+50 (0/1/2). */
    rf_vfx_light_definition definition;uint32_t enabled,phase;float delay;uint32_t visibility;
} rf_level_light_activation;
/*45fbc0/45f740 activation arguments. loader_default forces class0 as45f260.
 * Cycles3/4 require one caller-supplied original15-bit RNG draw; other cycles
 * do not use it. No registration/replacement/timer stepping; errors preserve out. */
int rf_level_light_activate(const rf_level_light *,uint32_t loader_default,uint32_t random_draw,rf_level_light_activation *);
typedef struct rf_level_light_clock {
    uint32_t phase;float elapsed,delay,intensity;uint32_t changed,random_used;
} rf_level_light_clock;
/*45fa30: at most one phase transition per call; excess elapsed time discarded.
 * Cycles1/2 and disabled lights hold. Flags2 enables interpolation. Draw is
 * consumed only on transition; caller applies changed intensity to the pool.
 * No allocation; in-place supported, invalid inputs preserve output. */
int rf_level_light_clock_step(uint32_t flags,uint32_t enabled,const float cycle[6],float seconds,
    uint32_t random_draw,const rf_level_light_clock *,rf_level_light_clock *);
typedef struct rf_level_light_runtime {
    uint32_t uid,id,flags;float cycle[6];rf_level_light_activation activation;
} rf_level_light_runtime;
/* Compose clock stepping, conditional shared RNG draw and pool color update.
 * Errors preserve clock/RNG/pool; caller dispatches returned visibility work.
 * Runtime record retains base color; current enabled state comes from pool. */
int rf_level_light_tick(const rf_level_light_runtime *,rf_level_light_clock *,rf_vfx_light_pool *,
    float seconds,rf_random_state *,uint32_t *visibility_update);
typedef struct rf_level_owned_lights {
    uint32_t count,allocated_bytes;rf_vfx_light_pool pool;rf_level_light_runtime *items;rf_level_light_clock *clocks;
} rf_level_owned_lights;
/* One budgeted allocation:1100 pool slots plus retained authored activation
 * records and initialized per-light clocks. Copies required data; level/archive may close after success. RNG
 * is required only for cycle3/4 and commits only on success. No live timer
 * stepping, scene visibility callbacks, external registry or draw submission. */
int rf_level_owned_lights_open(const rf_level *,uint32_t budget,uint32_t world,uint32_t loader_default,
    rf_random_state *,rf_level_owned_lights **);
void rf_level_owned_lights_close(rf_level_owned_lights **);
/* Selected authored pool IDs -> original source+50 shadow modes, in selection
 * order. Activation.visibility retains this constructor argument (45f740).
 * Snapshot of authored ownership only: IDs must not have been released/reused
 * or had their shadow settings changed externally. At most63 selected sources;
 * no heap allocation, output preserved on error, ids may alias output. */
int rf_level_owned_light_shadow_modes(const rf_level_owned_lights *,const uint32_t *ids,
    uint32_t count,uint32_t *modes,uint32_t capacity);

/* v180 section300, original45f260 field sequence. Raw disk orientation,
 * degrees, flags and high/on-time/variance/low/off-time/variance cycle values.
 * No allocation or runtime creation; errors preserve reader and output. */
int rf_level_lights_begin(const rf_level *,rf_level_light_reader *);
int rf_level_light_next(rf_level_light_reader *,rf_level_light *);
typedef rf_level_group_reader rf_level_emitter_reader;
typedef struct rf_level_emitter {
    uint32_t offset,bytes,uid;
    char name[256],script[256],bitmap[256];
    float position[3],orientation_disk[9];
    uint32_t header_byte,header_word;
    float spawn_radius,unknown_floats[2],delay[2],speed[2],acceleration,life[2],radius[2];
    float growth,gravity_scale,cone_angle;
    uint8_t color[4],color_destination[4];
    uint32_t emitter_flags,particle_flags,enabled;
    float cycle[4],finish_age; /* Provisional disk label; copied to template +80, not +7c. */
} rf_level_emitter;
/* v180 A00 fields in original 45fcf0 order. Bounded, allocation-free metadata;
 * preserves raw center/variance pairs, angle and disk orientation without
 * runtime conversion. Requires live level/archive. Errors preserve outputs. */
int rf_level_emitters_begin(const rf_level *level,rf_level_emitter_reader *reader);
int rf_level_emitter_next(rf_level_emitter_reader *reader,rf_level_emitter *emitter);
typedef rf_level_group_reader rf_level_bolt_reader;
typedef struct rf_level_bolt {
    uint32_t offset,bytes,uid,target_uid;
    char name[256],script[256],bitmap[256];
    float position[3],orientation_disk[9];
    uint32_t header_byte,mid_word,tail_word,enabled;
    float leading_values[4],trailing_values[4];
    uint8_t color[4];
} rf_level_bolt;
/* v180 section E00, original 460160 reader order. These are authored bolt
 * sources; target_uid points to the arc endpoint. No renderer is implied. */
int rf_level_bolts_begin(const rf_level *,rf_level_bolt_reader *);
int rf_level_bolt_next(rf_level_bolt_reader *,rf_level_bolt *);
typedef rf_level_group_reader rf_level_target_reader;
typedef struct rf_level_target {
    uint32_t offset,bytes,uid,header_byte;
    char name[256],script[256];
    float position[3],orientation_disk[9];
} rf_level_target;
/* v180 section F00, original 4604a0 Target reader. */
int rf_level_targets_begin(const rf_level *,rf_level_target_reader *);
int rf_level_target_next(rf_level_target_reader *,rf_level_target *);
/* v180 section 3000, original 463820 field sequence. No allocations; caller
 * retains level/archive. Raw flags and rotation are preserved (no gameplay
 * normalization or degree conversion). Spans are section-relative. next scans
 * and validates keys and legacy poses; errors preserve reader/output. */
int rf_level_groups_begin(const rf_level *level,rf_level_group_reader *reader);
int rf_level_group_next(rf_level_group_reader *reader,rf_level_group *group);
/* Accessors require a group returned by next for this level; no allocation.
 * Key lookup scans from the first key, retaining serialized order. */
int rf_level_group_key_at(const rf_level *level,const rf_level_group *group,
    uint32_t index,rf_level_group_key *key);
int rf_level_group_id_at(const rf_level *level,const rf_level_group *group,
    uint32_t list,uint32_t index,uint32_t *uid);
typedef struct rf_level_group_legacy {
    uint32_t uid;float pose[12]; /* Raw serialized legacy pose order. */
} rf_level_group_legacy;
typedef struct rf_level_owned_group {
    rf_level_group record;rf_level_group_key *keys;
    rf_level_group_legacy *legacy;uint32_t *ids[2];
} rf_level_owned_group;
typedef struct rf_level_owned_groups {
    void *storage;rf_level_owned_group *groups;uint32_t count,allocated_bytes;
} rf_level_owned_groups;
/* Own serialized controller inputs in file order with one bounded allocation.
 * Budget includes the owner struct and all owned data (not allocator overhead
 * or bounded stack scratch). Level/archive must stay stable during open and
 * may close afterward. Errors preserve output; close is repeatable. No runtime
 * registration/initialization, UID-to-handle conversion or rotation conversion. */
int rf_level_owned_groups_open(const rf_level *level,uint32_t budget,rf_level_owned_groups *result);
void rf_level_owned_groups_close(rf_level_owned_groups *groups);
/* Initial 469250 flag mapping after original byte-reader normalization.
 * Requires a first key. No registration or state advancement; unknown flag
 * meanings stay unnamed. Errors preserve output. */
int rf_level_group_initial_flags(const rf_level_group *group,
    const rf_level_group_key *first,uint32_t *flags);
typedef struct rf_group_object {
    int32_t uid;uint32_t type,handle,parent,flags;
} rf_group_object;
typedef struct rf_group_motion_state {
    uint32_t flags,mode;
    int32_t current_key,next_key;
    float phase;
    int32_t terminal_key;
} rf_group_motion_state;
/* Activation state transition 46ac43..46acb2 (including 46adab branch).
 * Call only after the original activation eligibility checks. Does not emit
 * sounds/events, wake objects, or advance/interpolate poses. No allocation.
 * Active transitions are unchanged; malformed idle input preserves state. */
int rf_group_motion_activate(rf_group_motion_state *state,uint32_t key_count);
/* Original46b5b0 after successful type8 lookup. Always zeros speed. Flag40
 * clears rotation ramp time+308 and sets flag20, retaining next_key; otherwise
 * sets next_key=-1 and preserves flags/+308. Original46b610 is a no-op.
 * No sound/pose/velocity changes. Distinct valid output pointers required.
 * Rotation update46a3d0 advances +308 for acceleration/deceleration. */
int rf_group_motion_stop(rf_group_motion_state *state,float *speed,float *ramp_elapsed);
/* Rotation ramp46a4d3..46a55f, after active/timer gates. Updates +308 elapsed,
 * flag10 acceleration or flag20 deceleration (10 wins), and next_key when
 * deceleration completes. Scale is the stored float view of the original
 * x87 intermediate; angle integration must retain its own precision proof.
 * Distinct outputs; nonfinite input/result preserves outputs. */
int rf_group_rotation_ramp(rf_group_motion_state *state,float *ramp_elapsed,
    float acceleration,float deceleration,float dt,float *scale);
typedef struct rf_group_activation_actor {
    uint32_t present,flags,entity_present,controller_handle;
} rf_group_activation_actor;
/* Original 46aba0 activation prefix through 46acb2, after valid type8 lookup.
 * Actor fields are resolved from the same object/handle; entity_present means
 * that object is an entity. Updates its +6cc backlink even for active movers.
 * started requests the remaining sound/player/wakeup effects; this is not
 * complete activation. No allocation. Invalid port input preserves outputs. */
int rf_group_activation_begin(rf_group_motion_state *state,uint32_t key_count,
    uint32_t controller_handle,rf_group_activation_actor *actor,uint32_t *started);

typedef struct rf_group_sound_state {
    int32_t samples[4],handles[4]; /* original +2d8..2e4 and +31c..328 */
} rf_group_sound_state;
typedef int32_t (*rf_group_sound_play)(void *context,int32_t sample,
    const float position[3],float volume,uint32_t flags);
/* Original 46a120: selects initial/reverse sample and optional moving sample,
 * retaining returned handles including -1. Backend callback owns playback;
 * it must not mutate these inputs. Original unused audio argument omitted.
 * No allocation; no backend or sample loading is provided by this helper. */
int rf_group_sound_start(rf_group_sound_state *sounds,uint32_t flags,int32_t next_key,
    const float position[3],rf_group_sound_play play,void *context);

typedef struct rf_group_wake_object {
    uint32_t handle,parent,flags,physics_flags,class_flags,family;
    float minimum[3],maximum[3];
} rf_group_wake_object;
typedef struct rf_group_wake_bounds {float minimum[3],maximum[3];} rf_group_wake_bounds;
/* 46ae65..46af8d: family0 is the entity list, family1 the second object list.
 * Prepared mover bounds retain authored order, with only the first32 used.
 * Entity exclusions are controller +2c0 handles and the global parent list.
 * Mutates only wake flags; caller owns stable snapshots and commits them.
 * Missing mover handles must have zero bounds as original 46ae44 does. */
int rf_group_wake_objects(rf_group_wake_object *objects,uint32_t object_count,
    const rf_group_wake_bounds *bounds,uint32_t bounds_count,
    const uint32_t *attached,uint32_t attached_count,
    const uint32_t *parents,uint32_t parent_count);

enum {RF_GROUP_SOUND_START=1,RF_GROUP_SOUND_END=2};
typedef struct rf_group_translation_step {
    float from[3],to[3],timing,acceleration_time,deceleration_time,dt;
    uint32_t flags;
    float speed,elapsed,distance;
} rf_group_translation_step;
typedef struct rf_group_translation_progress {
    float speed,elapsed,distance,length;
} rf_group_translation_progress;
/* Numeric portion of 4698ad..469b16. Caller selects current-key forward timing
 * or next-key backward timing; acceleration/deceleration use the current key.
 * Runs before timer/trigger tests. Finite inputs and outputs required; errors
 * preserve result. No allocation, pose change, event or key transition. */
int rf_group_translation_integrate(const rf_group_translation_step *step,
    rf_group_translation_progress *result);
/* Position portion 469b59..469cf7 after timer/trigger/obstruction gates allow
 * movement. position is committed +e4; pending receives +f0. arrival is 1
 * when the caller must run arrival effects, dwell and key transition. A
 * crossing tick snaps but defers arrival. Errors preserve both outputs.
 * Outputs must not overlap. No allocation or external effects. */
int rf_group_translation_position(const rf_group_translation_step *step,
    const rf_group_translation_progress *progress,const float position[3],
    float pending[3],uint32_t *arrival);
/* Translation arrival transition 469da4..46a02a, after position, event/link
 * updates and any dwell decision. Caller has already set current_key to the
 * arrived next_key. Returns sound requests for caller dispatch; no sound or
 * event is emitted here. Mode 0 preserves the original default branch.
 * Outputs must not overlap. Errors preserve state and sound_requests.
 * Not the bit-4 rotation path. */
int rf_group_translation_arrive(rf_group_motion_state *state,uint32_t key_count,
    uint32_t *sound_requests);
typedef struct rf_group_translation_runtime {
    rf_group_motion_state motion;
    float speed,distance;int32_t deadline;uint32_t object_flags;
    float position[3],pending[3],velocity[3];
} rf_group_translation_runtime;
/* 46bae0 translation reversal after caller obstruction/activation gates.
 * Complements and clamps distance, resets phase/speed/velocity, flips direction
 * and exchanges key indices. Positions, deadline and other flags are retained.
 * Either index -1 is an unchanged no-op. No sound/trigger/pose effects here.
 * Finite keys/distance required on active paths; errors preserve runtime. */
int rf_group_translation_reverse(rf_group_translation_runtime *runtime,
    const rf_level_group_key *keys,uint32_t key_count);

enum {RF_GROUP_TICK_IDLE,RF_GROUP_TICK_WAIT,RF_GROUP_TICK_GATES,
    RF_GROUP_TICK_ARRIVAL,RF_GROUP_TICK_DONE};
typedef struct rf_group_translation_frame {
    rf_group_translation_step step;rf_group_translation_progress progress;
    uint32_t stage;int32_t now_ms;float dwell;
} rf_group_translation_frame;
/* Ordered translation state work from 469800. begin clears velocity and
 * integrates before testing the timer. GATES requires caller trigger and
 * obstruction handling before move. ARRIVAL requires key event/link effects
 * before finish; finish applies dwell then the mode transition. Sound/portal
 * callbacks and attached-object commit remain caller responsibilities.
 * Keep frame/keys stable between stages; no allocation. Outputs must not
 * overlap. Each failed stage preserves its inputs/outputs. Rotation excluded. */
int rf_group_translation_tick_begin(rf_group_translation_runtime *runtime,
    const rf_level_group_key *keys,uint32_t key_count,float dt,int32_t now_ms,
    rf_group_translation_frame *frame);
int rf_group_translation_tick_move(rf_group_translation_runtime *runtime,
    rf_group_translation_frame *frame);
int rf_group_translation_tick_finish(rf_group_translation_runtime *runtime,
    rf_group_translation_frame *frame,uint32_t key_count,uint32_t *sounds);
/* Practical fixed-axis rotation from463820/46a3d0: distance is radians,
 * speed is ramp elapsed, phase is leg elapsed. Shared motion/timer storage. */
int rf_group_rotation_tick(rf_group_translation_runtime *runtime,
    const rf_level_group_key *key,float dt,int32_t now,uint32_t *sounds);
typedef struct rf_group_translation_contribution {
    float first_key[3],pending[3];uint32_t flags;
} rf_group_translation_contribution;
typedef struct rf_group_attached_pose {
    uint32_t flags;float radius,base_position[3],base_matrix[9];
    float position[3],public_position[3],pending[3],velocity[3];
    float input_matrix[9],output_matrix[9],pending_matrix[9],minimum[3],maximum[3];
} rf_group_attached_pose;
/* Translation portion of 46bbe0 after handle collection. Caller supplies
 * accepted contributions in original order, retaining duplicates (max 4).
 * Includes clean contributors when any is dirty, or force is set. No heap.
 * Rotation/flag-800 orientation override are unsupported. Errors preserve
 * pose; no contributors or no dirty/force leaves it unchanged. */
int rf_group_translation_propagate(rf_group_attached_pose *pose,
    const rf_group_translation_contribution *contributions,uint32_t count,
    float dt,uint32_t force);
/* 48a230 position assignment used by 46a8f0 commit. Position may alias pose.
 * Copies public/current/pending positions and rebuilds radius bounds; preserves
 * velocity and matrices. Finite inputs/results only; failures preserve pose.
 * Controller dirty gating/list traversal/dirty clearing belong to the caller. */
int rf_group_pose_set_position(rf_group_attached_pose *pose,const float position[3]);
/* Controller type-8 factory pose from the first key: flags 06000001, empty
 * collision-sphere list yields radius zero and point bounds. No allocation or
 * registration. Finite key position/matrix required; failures preserve output. */
int rf_group_controller_pose(const rf_level_group_key *first,rf_group_attached_pose *pose);
/* Translation state initialization from 469250 after factory/base pose setup.
 * Caller provides initial flags/mode and the selected key (file group.unknown
 * is the start-key index). Keeps the factory base pose/matrices and radius.
 * Outputs must not overlap; no allocation; errors preserve both outputs.
 * Does not register objects, attach members, initialize rotation or play sound. */
int rf_group_translation_initialize(rf_group_translation_runtime *runtime,
    rf_group_attached_pose *pose,uint32_t flags,uint32_t mode,
    const rf_level_group_key *selected,uint32_t index,uint32_t key_count,int32_t now_ms);
typedef struct rf_group_registered_mover {
    uint32_t object_kind,handle;rf_group_attached_pose *pose;
} rf_group_registered_mover;
/* Original 46ad19..46ae65: first32 handles, stable ordered slots (including
 * duplicates), type9 lookup, missing/wrong-type handles become zero bounds.
 * Type9 registry entries must use rf_group_registered_mover with a live pose.
 * Output capacity is32; unused entries stay unchanged. Errors preserve output.
 * No allocation; registry, handle list and pose storage must remain stable. */
int rf_group_wake_bounds_collect(const rf_object_registry *registry,
    const uint32_t *handles,uint32_t handle_count,rf_group_wake_bounds output[32],uint32_t *count);

typedef void (*rf_group_alert_emit)(void *context,uint32_t actor,const float position[3],float radius);
typedef struct rf_group_activation_context {
    rf_group_motion_state *motion;rf_group_attached_pose *pose;rf_group_sound_state *sounds;uint32_t *source;
    const rf_entity_registry *entities;const rf_entity_view *local;
    const rf_object_registry *registry;rf_group_wake_object *objects;uint32_t object_count;
    const uint32_t *movers;uint32_t mover_count;const uint32_t *attached;uint32_t attached_count;
    const uint32_t *parents;uint32_t parent_count;rf_group_sound_play play;rf_group_alert_emit alert;
    void *context;uint32_t gate_7cabd4,gate_7cabb0;
} rf_group_activation_context;
/* Combined 46aba0 after valid type8 controller lookup. Actor backlink, motion,
 * sound, optional AI alert, source assignment, mover bounds, then wake flags.
 * Callback backends and borrowed views must remain stable/non-reentrant.
 * Caller commits actor backlink and wake snapshots to live owners. Effects
 * preceding a later malformed-input error are not rolled back. No allocation. */
int rf_group_activation_run(rf_group_activation_context *context,uint32_t controller,
    uint32_t key_count,uint32_t source,uint32_t actor,uint32_t *actor_controller,uint32_t *started);

typedef struct rf_group_controller_view {
    const rf_group_translation_runtime *runtime;
    const rf_level_group_key *first_key;
    const uint32_t *mover_handles;uint32_t mover_count;
    const uint32_t *general_handles;uint32_t general_count;
    float rotation_sign;
} rf_group_controller_view;
typedef struct rf_group_pose_slot {
    uint32_t handle;rf_group_attached_pose *pose;
} rf_group_pose_slot;
/* 46a8f0: dirty-gated controller position commit, followed by mover/general
 * lists with full-handle lookup, then clear 80000008. Only attachment fields
 * of bindings are consumed. Slots are indexed by handle low 16 bits (max1024).
 * Missing/stale handles are skipped; general-object exclusion is NOT applied.
 * No allocation. Stable lists/slots must not alias flags or pose storage;
 * flags must not alias poses. Slot poses may include the controller itself.
 * Validate all affected poses before mutation; finite-contract failure preserves
 * flags and all poses. Runtime position mirrors/collision views sync externally. */
int rf_group_commit_positions(uint32_t *flags,rf_group_attached_pose *controller,
    const rf_group_controller_view *bindings,const rf_group_pose_slot *slots,
    uint32_t slot_count);
/* Resolve one registered target's contributions from controllers in original
 * list order, mover list before general list; preserves duplicates and rejects
 * stale generations by full-handle comparison. Target must be a live registered
 * handle with a slot below 1024. General list excludes target flag 08000000.
 * Then propagate into the caller-owned pose. No allocation; failures preserve
 * pose. Registry/UID registration and clearing controller dirty flags are external. */
int rf_group_translation_bind_pose(rf_group_attached_pose *pose,uint32_t handle,
    const rf_group_controller_view *controllers,uint32_t count,float dt,uint32_t force);
enum {RF_GROUP_RUNTIME_EMPTY,RF_GROUP_RUNTIME_TRANSLATION,RF_GROUP_RUNTIME_ROTATION_PENDING};
typedef struct rf_group_runtime_entry {
    const rf_level_owned_group *source;uint32_t kind,initial_flags;
    rf_group_translation_runtime translation;rf_group_attached_pose pose;
} rf_group_runtime_entry;
typedef struct rf_group_runtime_collection {
    rf_group_runtime_entry *items;uint32_t count,allocated_bytes;
} rf_group_runtime_collection;
/* Persistent runtime storage in authored order, borrowing stable owned inputs.
 * Rotation entries reuse motion/timer storage: distance is angle, speed is ramp
 * elapsed. Historical ROTATION_PENDING enum name retains its numeric identity.
 * Empty records remain EMPTY. Callers must choose the matching tick by kind.
 * Source outlives result. One allocation, budget includes owner and entries;
 * errors preserve output. Does not allocate handles, bind members or activate. */
int rf_group_runtime_open(const rf_level_owned_groups *source,int32_t now_ms,
    uint32_t budget,rf_group_runtime_collection *result);
void rf_group_runtime_close(rf_group_runtime_collection *runtime);
typedef struct rf_group_mover_membership {
    uint32_t *handles,count;float rotation_sign; /* +/-1 from attachment flips, not an angle. */
} rf_group_mover_membership;
typedef struct rf_group_mover_memberships {
    void *storage;rf_group_mover_membership *items;uint32_t count,allocated_bytes,peak_bytes;
} rf_group_mover_memberships;
/* Initial ordered mover-only binding using caller-registered object/controller
 * handles. Retains duplicate references. Commits parent/flag changes only after
 * all bindings succeed. Stable inputs/output/objects must not overlap. Budget
 * includes owner, retained capacity and temporary object/ref copies, excluding
 * allocator overhead. Returned handle arrays own their storage. General list remains
 * unbound; rotation_sign retains flip parity pending angle/rotation recovery. */
int rf_group_mover_memberships_open(const rf_group_runtime_collection *runtime,
    rf_group_object *objects,uint32_t object_count,const uint32_t *controller_handles,
    uint32_t global_mode,uint32_t budget,rf_group_mover_memberships *result);
void rf_group_mover_memberships_close(rf_group_mover_memberships *memberships);
/* 46b6e8..46b79c mover membership pass. objects follow original global list
 * order; first matching UID wins, with -1 absent and -999 excluding flag 2.
 * Compacts refs in place, appends accepted handles, updates parents/flags and
 * first-key runtime rotation. Duplicates remain. Arrays must not overlap.
 * Caller owns storage. No allocation; errors preserve all state. This is only
 * the type-9 membership loop, not registration or the saved-state second pass. */
int rf_group_attach_movers(rf_group_object *objects,uint32_t object_count,
    uint32_t controller_handle,uint32_t controller_flags,uint32_t global_mode,
    uint32_t *refs,uint32_t *ref_count,uint32_t *handles,uint32_t *handle_count,
    uint32_t handle_capacity,float *rotation);
typedef struct rf_level_trigger {
    uint32_t uid,offset,bytes,link_offset,link_count,shape;
    char name[256],script[256];
    uint32_t header_byte,flags[5],value_byte,box_flag,tail_flag;
    uint32_t unknown_word,fields[3],tail_word;
    float timing,position[3],radius,orientation_disk[9],dimensions_disk[3],values[2];
} rf_level_trigger;
/* Shared bounded section cursor; fields have the same meanings as the group
 * reader. Trigger APIs accept only a trigger-section cursor (0x60000). */
typedef rf_level_group_reader rf_level_trigger_reader;
typedef struct rf_level_force_region {
    uint32_t uid,offset,bytes,header_byte,shape,flags;
    char name[256],label[256];
    float position[3],orientation_disk[9],extent[3],strength;
} rf_level_force_region;
typedef rf_level_group_reader rf_level_force_reader;
/* v180 section 0x1100, original 462f60 read sequence. Disk matrix order;
 * sphere extent[0] is radius, remaining extents zero. Box extents are sizes.
 * Finite floats, strings <=255 bytes. Errors preserve cursor/output; exact
 * end is NOT_FOUND. No runtime bounds construction or force application. */
int rf_level_forces_begin(const rf_level *level,rf_level_force_reader *reader);
int rf_level_force_next(rf_level_force_reader *reader,rf_level_force_region *record);
typedef struct rf_level_owned_forces {
    rf_level_force_region *items;uint32_t count,allocated_bytes;
} rf_level_owned_forces;
/* Empty destination required. One allocation; budget includes owner and
 * records, excluding allocator overhead. Source may close after success.
 * Errors preserve output; close is repeatable. Authored order retained. */
int rf_level_owned_forces_open(const rf_level *level,uint32_t budget,rf_level_owned_forces *result);
void rf_level_owned_forces_close(rf_level_owned_forces *forces);
/* Original v180 read sequence 465510. Raw configuration fields only: byte
 * names, timing conversion, flags and runtime meaning remain provisional.
 * Shape 0 is sphere, 1 box; unused shape fields are zero. Matrix/dimensions
 * retain disk order. No allocation or runtime trigger creation. Archive/level
 * must remain alive. Errors preserve reader/output; NOT_FOUND means exact
 * end of section. Name/script strings are bounded to 255 bytes plus NUL. */
int rf_level_triggers_begin(const rf_level *level,rf_level_trigger_reader *reader);
int rf_level_trigger_next(rf_level_trigger_reader *reader,rf_level_trigger *trigger);
/* Access one raw ordered link from a successfully decoded record. */
int rf_level_trigger_link(const rf_level *level,const rf_level_trigger *trigger,
    uint32_t index,uint32_t *uid);
typedef struct rf_level_owned_trigger {
    rf_level_trigger record;uint32_t *links;
} rf_level_owned_trigger;
typedef struct rf_level_owned_triggers {
    void *storage;rf_level_owned_trigger *items;uint32_t count,allocated_bytes;
} rf_level_owned_triggers;
/* One bounded allocation, authored order and raw links; budget includes owner
 * and heap payload, excluding allocator overhead and bounded stack scratch.
 * Source must stay stable during open, may close afterward. Errors preserve
 * output. Open requires an empty destination; close is repeatable. No runtime
 * activation or UID conversion. Record offsets remain source provenance only. */
int rf_level_owned_triggers_open(const rf_level *level,uint32_t budget,rf_level_owned_triggers *result);
void rf_level_owned_triggers_close(rf_level_owned_triggers *triggers);
/* Ordered registry views for post-load conversion at 4611a1. Objects follow
 * original object-list order; key owners flatten controller-list/key order.
 * Caller owns storage. No registration, allocation or entity backlink writes. */
typedef struct rf_level_uid_object { uint32_t uid,handle,flags; } rf_level_uid_object;
typedef struct rf_level_uid_key { uint32_t uid,handle; } rf_level_uid_key;
typedef struct rf_group_registered_controller {
    uint32_t object_kind,handle;rf_group_runtime_entry *runtime;
} rf_group_registered_controller;
typedef struct rf_group_registration {
    void *storage;rf_object_registry *registry;
    rf_group_registered_controller *controllers;rf_level_uid_object *objects;
    rf_level_uid_key *keys;uint32_t count,key_count,allocated_bytes;
} rf_group_registration;
/* Register nonempty initialized controllers in collection order; flatten keys
 * in controller/key order to their owner's handle. Borrows runtime/source.
 * One budgeted allocation; preflight capacity, rollback inserted handles on
 * error. No activation, member binding or complete world handle-order claim. */
int rf_group_registration_open(rf_group_runtime_collection *runtime,rf_object_registry *registry,
    uint32_t budget,rf_group_registration *result);
void rf_group_registration_close(rf_group_registration *registration);
typedef struct rf_level_link_target {
    uint32_t value,kind,index; /* kind: 0 unresolved, 1 object, 2 key owner, 3 nav index */
} rf_level_link_target;
/* First object match, then first key owner; missing UID stays unchanged.
 * Object UID -1 never matches; -999 skips object flag bit 2. Key lookup has
 * neither exclusion. Index identifies the selected registry row, or UINT32_MAX.
 * Invalid arguments preserve output. Output must not overlap input arrays. */
int rf_level_link_resolve(uint32_t uid,const rf_level_uid_object *objects,uint32_t object_count,
    const rf_level_uid_key *keys,uint32_t key_count,rf_level_link_target *target);
typedef struct rf_level_event {
    uint32_t uid,offset,bytes,link_offset,link_count,header_byte,flags[2],words[2],color_bytes[4],has_orientation;
    char type[256],name[256],texts[2][256];
    float delay,position[3],values[2],orientation_disk[9];
} rf_level_event;
typedef rf_level_group_reader rf_level_event_reader;
/* Bounded v180 read order 462150. Preserves raw fields, disk orientation and
 * ordered links, not runtime type construction. Strings limited to 255 bytes.
 * Unknown type names have no orientation payload, as in the original lookup.
 * Source must stay alive. Errors preserve outputs; exact EOF is NOT_FOUND. */
int rf_level_events_begin(const rf_level *level,rf_level_event_reader *reader);
int rf_level_event_next(rf_level_event_reader *reader,rf_level_event *event);
int rf_level_event_link(const rf_level *level,const rf_level_event *event,uint32_t index,uint32_t *uid);
typedef struct rf_level_owned_event {
    rf_level_event record;uint32_t *links;
} rf_level_owned_event;
typedef struct rf_level_owned_events {
    void *storage;rf_level_owned_event *items;uint32_t count,allocated_bytes;
} rf_level_owned_events;
/* One bounded allocation, authored order and raw links; budget includes owner
 * and heap payload, excluding allocator overhead and bounded stack scratch.
 * Source must stay stable during open, may close afterward. Errors preserve
 * output. Open requires an empty destination; close is repeatable. No runtime
 * activation or UID conversion. Record offsets remain source provenance only. */
int rf_level_owned_events_open(const rf_level *level,uint32_t budget,rf_level_owned_events *result);
void rf_level_owned_events_close(rf_level_owned_events *events);
#endif
