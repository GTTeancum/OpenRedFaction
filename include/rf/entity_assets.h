#ifndef RF_ENTITY_ASSETS_H
#define RF_ENTITY_ASSETS_H
#include "rf/vpp.h"
#include "rf/level.h"
#include "rf/motion_file.h"
#include "rf/entity.h"
#include "rf/model.h"
#include "rf/model_file.h"
#include "rf/movement.h"
#include "rf/effect.h"
#include "rf/weapon.h"
#include "rf/audio.h"
/* Scoped table-text reuse for load stages that parse the same table many
 * times through one open archive (weapons.tbl ~40 times in campaign clutter
 * open). Between begin and end, the weapons/vclip loaders reuse an already
 * read copy instead of a fresh allocation and device read; parsed results,
 * budget checks and error codes are unchanged. At most 4 tables / 160KiB are
 * held; anything else uses the ordinary malloc+read path. Begin binds one
 * open archive; end (or a new begin) frees the copies and must precede that
 * archive's close. Main-thread only, like rf_vpp. acquire returns NULL only on
 * allocation failure; otherwise *status is the read status. Always release
 * what acquire returned. */
void rf_table_text_cache_begin(rf_vpp *tables);
void rf_table_text_cache_end(void);
void *rf_table_text_acquire(rf_vpp *tables,const rf_vpp_entry *entry,int *status);
void rf_table_text_release(void *text);
/* First-pass primary-fire settings from a named weapons.tbl declaration.
 * SP values only; finite positive fire timing/damage and a bounded magazine.
 * Explosives (including secondaries identified by explosive damage type) and
 * explicitly continuous-fire or melee weapons with both clip fields absent return
 * magazine/reload_seconds zero. Partial clip pairs still reject. Callers own
 * clipless supply policy and must not initiate magazine reload.
 * Output is preserved on malformed, duplicate or missing required fields. */
typedef struct rf_weapon_primary_definition {
    uint32_t magazine,semi_automatic;float reload_seconds,fire_seconds,damage;int32_t damage_kind;
    uint32_t burst_count;float burst_seconds; /* Primary only; one shot unless enabled. */
    float alt_fire_seconds,alt_damage,drain_seconds,reload_drain_seconds;
    uint32_t projectiles; /* Per trigger shot; one when absent, maximum32. */
    float spread_degrees,alt_spread_degrees; /* SP player values; zero/default primary when absent. */
    float ai_spread_degrees; /* SP primary cone half-angle; zero when absent. */
    float ai_attack_range; /* SP value; zero when absent, caller retains fallback. */
    float ai_damage_scale[2]; /* Authored pair, default1; normal setup uses[0], alternate uses[1]. */
    uint32_t piercing_enabled;float piercing_power; /* Optional authored bool/power; zero when disabled. */
    float damage_multi; /* $Damage Multi: (PS2 weapon +0xf4, used in multiplayer); damage when absent. */
} rf_weapon_primary_definition;
int rf_weapon_primary_read(const void *text,uint32_t bytes,const char *name,rf_weapon_primary_definition *result);
int rf_weapon_primary_load(rf_vpp *tables,const char *name,uint32_t scratch_budget,rf_weapon_primary_definition *result);
/* Independent named projectile geometry receipt for the bounded ordinary
 * player contact consumer. Requires authored $Velocity: >0 and $Collision
 * Radius: >=0, both finite; no hardcoded defaults or explosive-only policy.
 * First full ASCII-insensitive named declaration wins. Duplicate/missing or
 * malformed fields preserve output. Read allocates nothing; load owns one
 * budgeted weapons.tbl scratch block. Existing definition/save ABIs do not
 * change; callers independently qualify weapon/actor eligibility. */
typedef struct rf_weapon_projectile_geometry {
    float speed,collision_radius;
} rf_weapon_projectile_geometry;
int rf_weapon_projectile_geometry_read(const void *text,uint32_t bytes,const char *name,
    rf_weapon_projectile_geometry *result);
int rf_weapon_projectile_geometry_load(rf_vpp *tables,const char *name,uint32_t scratch_budget,
    rf_weapon_projectile_geometry *result);
/* Original4c3d98..4c3e24 independent primary/alternate impact-delay slots.
 * First matching named declaration; repeated $Impact Delay: and $Alt Impact
 * Delay: fields retain authored order, at most two each. Missing slots/counts
 * are zero; an explicitly authored zero still counts. Values must be finite
 * and nonnegative. Read allocates nothing; load owns one budgeted scratch
 * block. Errors preserve output. Metadata only: no attack admission, timers,
 * damage scheduling, or changes to primary/descriptor/save layouts. */
typedef struct rf_weapon_impact_delays {
    float primary_seconds[2],alt_seconds[2];uint32_t primary_count,alt_count;
} rf_weapon_impact_delays;
int rf_weapon_impact_delays_read(const void *text,uint32_t bytes,const char *name,rf_weapon_impact_delays *result);
int rf_weapon_impact_delays_load(rf_vpp *tables,const char *name,uint32_t scratch_budget,rf_weapon_impact_delays *result);
/* Optional authored $Camera Shake: presence plus ordered +Distance:/+Time:.
 * The first matching named declaration wins; absent block yields all zero.
 * Duplicate blocks, missing subordinate fields and nonfinite/negative values
 * reject without changing output. Read allocates nothing; load owns one
 * budgeted weapons.tbl scratch block. Separate cosmetic metadata: primary,
 * reset-descriptor, supply-catalog and checkpoint layouts remain unchanged. */
typedef struct rf_weapon_camera_shake {
    uint32_t enabled;float strength,seconds;
} rf_weapon_camera_shake;
int rf_weapon_camera_shake_read(const void *text,uint32_t bytes,const char *name,rf_weapon_camera_shake *result);
int rf_weapon_camera_shake_load(rf_vpp *tables,const char *name,uint32_t scratch_budget,rf_weapon_camera_shake *result);
typedef struct rf_weapon_explosive_definition {
    float speed,lifetime,collision_radius,damage_radius,crater_radius;
    uint32_t glow;float glow_inner,glow_outer,glow_color[3];
    uint32_t impact_count;char impact_vclips[3][64];float impact_radius[3];
} rf_weapon_explosive_definition;
/* Named explosive weapons.tbl fields for projectile motion/blast integration.
 * Requires explosive weapon or damage type and all five finite fields; speed/lifetime
 * positive, radii nonnegative. Duplicate/missing/malformed fields preserve
 * output. Optional $Glow true requires ordered inner/outer radii and RGB bytes;
 * absent/false glow is zero. RGB is normalized to0..1. This decodes authored
 * inputs, not light attenuation, flight/homing or explosion policy. Optional
 * Impact Vclips/Radius lists must be paired, equal-sized and at most3 entries;
 * names are nonempty quoted strings and radii finite/nonnegative. */
int rf_weapon_explosive_read(const void *,uint32_t,const char *,rf_weapon_explosive_definition *);
int rf_weapon_explosive_load(rf_vpp *,const char *,uint32_t,rf_weapon_explosive_definition *);
/* Original4c7b23 point-light constructor parameters, positioned at the live
 * projectile. NOT_FOUND for inactive/disabled glow; output preserved on error.
 * No registration or allocation; caller removes the source when flight ends. */
int rf_weapon_projectile_light(const rf_weapon_explosive_definition *,
    const rf_weapon_flight *,rf_vfx_light_source *);

/* Named first-person resource binding: mesh, idle/fire and optional reload/alt.
 * Owns all names; missing/duplicate required fields preserve the output. */
/* First-person camera-local position relative to the eye and horizontal FOV in
 * degrees from weapons.tbl. The normal offset is required; absent FOV uses
 * original4c30a0's90-degree default. Split-screen fields are not SP overrides. */
typedef struct rf_weapon_view_definition {
    char mesh[64],clips[4][64];uint32_t alt_loop;
    float position[3],fov;
    uint32_t infrared; /* $Flags "infrared" (0x800): 4aeef0 draws the weapon screen */
    char more[9][64]; /* run, draw, holster, jump, fire_fail, idle_1 to idle_3, custom_start; empty where not authored */
} rf_weapon_view_definition;
int rf_weapon_view_read(const void *,uint32_t,const char *,rf_weapon_view_definition *);
int rf_weapon_view_load(rf_vpp *,const char *,uint32_t,rf_weapon_view_definition *);

/* Separate gameplay state metadata, preserving authored state IDs: idle0,
 * run1 and optional loop_fire2. Bounded to the18 existing handheld profiles,
 * idle-only Jeep Gun, and the8 established no-FP host names. No action/visual
 * clip remapping, weapon admission or playback. Names compile to.v3c/.rfa;
 * non-FP profiles retain empty mesh/zero states. The first named declaration
 * wins; missing/duplicate fields and unexpected state names/order/count fail.
 * Read allocates nothing; load budgets/frees one weapons.tbl scratch block.
 * Errors preserve output; continuous flags are independent of state IDs. */
typedef struct rf_weapon_fp_state_definition {
    char mesh[64],states[3][64];uint32_t state_count,primary_continuous,alternate_continuous;
} rf_weapon_fp_state_definition;
int rf_weapon_fp_state_read(const void *,uint32_t,const char *,rf_weapon_fp_state_definition *);
int rf_weapon_fp_state_load(rf_vpp *,const char *,uint32_t,rf_weapon_fp_state_definition *);

/* First-pass items.tbl binding; weapon is empty for non-ammunition benefits.
 * mesh_kind:1 static,3 animated; flags bit0 no_pickup. SP count overrides base. */
typedef struct rf_item_definition {
    char mesh[64],weapon[64];int32_t count;uint32_t gives_weapon,mesh_kind,flags;
    /* Single, multi, weapon-and-ammo single, weapon-and-ammo multi. */
    char pickup_messages[4][64];
    /* Optional items.tbl override; empty selects the weapon/powerup default. */
    char pickup_sound[64];float pickup_sound_distance,pickup_sound_volume;
} rf_item_definition;
int rf_item_definition_read(const void *,uint32_t bytes,const char *class_name,rf_item_definition *);
int rf_item_definition_load(rf_vpp *,const char *class_name,uint32_t budget,rf_item_definition *);

typedef struct rf_weapon_names {
    char names[64][64];uint32_t count,primary_count;
} rf_weapon_names;
/* Selected weapons.tbl name/order reader: primary then secondary declarations,
 * matching4c67a0 sequencing. Requires both delimited sections. No weapon stats.
 * Port name limit63, capacity64; output unchanged on errors. */
int rf_weapon_names_read(const void *text,uint32_t bytes,rf_weapon_names *result);
int rf_weapon_names_load(rf_vpp *tables,uint32_t scratch_budget,rf_weapon_names *result);
/* Original4c6801/4c2c37 authored preference map, copied by4a23a0. Position0
 * has highest priority; gaps retain-1. Only primary player_wep declarations
 * populate the32 slots. Requires Flags for every declaration and Pref Position
 * iff player_wep; duplicate/out-of-range primary positions fail.
 * Names, primary boundary and order must match the supplied immutable catalog.
 * Read allocates nothing; load uses one budgeted temporary archive block.
 * Both preserve all32 outputs on failure; supply/catalog/save layouts unchanged. */
int rf_weapon_preference_read(const void *text,uint32_t bytes,
    const rf_weapon_names *names,int32_t preference[32]);
int rf_weapon_preference_load(rf_vpp *tables,uint32_t scratch_budget,
    const rf_weapon_names *names,int32_t preference[32]);
/* Original513020 list syntax and4c2dce/4c2e06 vocabularies. secondary=0
 * selects23 Flags names;1 selects11 Flags2 names. Errors preserve outputs. */
int rf_weapon_flags_read(const void *text,uint32_t bytes,uint32_t secondary,
    uint32_t *flags,uint32_t *consumed);

typedef struct rf_weapon_model_names {char files[64][64];uint32_t count;} rf_weapon_model_names;
/* Optional4c2c80 third-person filenames in stable primary/secondary ID order.
 * Missing and explicitly empty names stay empty; duplicate fields are rejected.
 * No model loading. Errors preserve output; archive scratch is budgeted/freed. */
int rf_weapon_model_names_read(const void *text,uint32_t bytes,rf_weapon_model_names *result);
int rf_weapon_model_names_load(rf_vpp *tables,uint32_t scratch_budget,rf_weapon_model_names *result);

typedef struct rf_projectile_model_catalog {
    char files[64][64];uint32_t kinds[64],count;
} rf_projectile_model_catalog;
/* Required $V3D Filename in primary/secondary weapon ID order (4c2c80).
 * Names shorter than5 have kind0; final .vfx suffix selects3, otherwise1,
 * case-insensitively. In particular .vcm is not actor model kind2 here.
 * Empty names are retained. No resource loading; errors preserve output. */
int rf_projectile_model_catalog_read(const void *text,uint32_t bytes,rf_projectile_model_catalog *);
int rf_projectile_model_catalog_load(rf_vpp *tables,uint32_t scratch_budget,rf_projectile_model_catalog *);

typedef struct rf_weapon_static_model {
    char filename[64];rf_static_render_resource render;rf_static_model_tags tags;
} rf_weapon_static_model;
typedef struct rf_weapon_model_owner {
    rf_weapon_world_model weapons[64];rf_weapon_static_model *items;
    uint32_t count,allocated_bytes,peak_bytes;
} rf_weapon_model_owner;
/* Load selected weapon IDs (two mask words), sharing case-insensitive compiled
 * filenames. Tokens are owner-local item index+1. Retains all static LODs and
 * first-submesh tags, no textures. Budget includes owner, item capacity, retained
 * arrays and temporary file directory; excludes stack/archive/allocator overhead.
 * Empty owner required; failure rolls back. No archive borrowing after success. */
int rf_weapon_models_open(rf_vpp *meshes,const rf_weapon_model_names *names,
    const uint32_t selected[2],uint32_t budget,rf_weapon_model_owner *owner);
void rf_weapon_models_close(rf_weapon_model_owner *owner);

typedef struct rf_weapon_supply_catalog {
    rf_weapon_names names;
    rf_weapon_acquire_definition definitions[64];
} rf_weapon_supply_catalog;
/* Bounded authored ammo/weapon supply subset:32 ammo names,64 weapons.
 * SP first Max Ammo/Clip Size values; missing clip=0 and unknown ammo=-1.
 * Output commits only after both complete tables validate. Read allocates none. */
int rf_weapon_supply_read(const void *ammo,uint32_t ammo_bytes,
    const void *weapons,uint32_t weapon_bytes,rf_weapon_supply_catalog *result);
/* Temporary archive storage is bounded by scratch_budget and released. */
int rf_weapon_supply_load(rf_vpp *tables,uint32_t scratch_budget,rf_weapon_supply_catalog *result);

typedef struct rf_weapon_reset_catalog {
    rf_weapon_names names;rf_weapon_descriptor definitions[64];
} rf_weapon_reset_catalog;
/* Bounded4c2c80 reset subset. Required Flags OR initial_flags, optional Flags2
 * replaces zero, optional Stop Sound resolves434cb0 against retained sounds.
 * Missing/unknown sounds become-1. Errors preserve the complete output. */
int rf_weapon_reset_catalog_read(const void *text,uint32_t bytes,
    const uint32_t initial_flags[64],const rf_foley_owner *sounds,rf_weapon_reset_catalog *result);
int rf_weapon_reset_catalog_load(rf_vpp *tables,uint32_t scratch_budget,
    const uint32_t initial_flags[64],const rf_foley_owner *sounds,rf_weapon_reset_catalog *result);

/* Original4c3d16..4c3d50 weapon170 $Launch Fail Foley binding. The supplied
 * stable catalog must match every authored weapon in order. Missing, empty or
 * unknown sound names retain-1. No sample loading/RNG; errors preserve all64
 * output groups. Kept separate from the established reset-catalog layout. */
int rf_weapon_launch_fail_groups_read(const void *text,uint32_t bytes,
    const rf_weapon_names *names,const rf_foley_owner *sounds,int32_t groups[64]);
int rf_weapon_launch_fail_groups_load(rf_vpp *tables,uint32_t scratch_budget,
    const rf_weapon_names *names,const rf_foley_owner *sounds,int32_t groups[64]);

/* 4c81f0 lookup over stable loaded names: first ASCII-insensitive match or-1.
 * NULL query behaves as empty. Table must be valid; no allocation. */
int32_t rf_weapon_name_find(const rf_weapon_names *table,const char *name);
/* Resolve selected class +Weapon Specific names to a64-bit ID mask. No fallback;
 * unknown names/duplicate groups fail and preserve output. Port metadata only. */
int rf_entity_weapon_groups_read(const void *text,uint32_t bytes,const char *class_name,
    const rf_weapon_names *weapons,uint32_t groups[2]);
/* Port-owned emitters.tbl binding: first ASCII case-insensitive name match,
 * copied metadata with no retained table pointers. Only the selected block is
 * validated. Read allocates nothing; load caps temporary archive storage by
 * scratch_budget. Both preserve output on failure; no resource creation. */
int rf_emitter_definition_read(const void *text,uint32_t bytes,const char *name,
    rf_particle_definition *result);
int rf_emitter_definition_load(rf_vpp *tables,const char *name,uint32_t scratch_budget,
    rf_particle_definition *result);
typedef struct rf_vclip_definition {
    char name[64],vbm[64],vfx[64],explosion[32],foley[64];
    uint32_t flags,glow;float damage,vfx_radius;
    int32_t particle_count;uint32_t has_particle,has_foley;
    rf_particle_definition particle;
} rf_vclip_definition;
/* Owned named vclip metadata, with defaults from 4c1460 and the shared
 * particle reader. First ASCII-insensitive name match. Selected block only;
 * names/resources are retained, not resolved into original runtime handles.
 * No allocation in read; load uses one budgeted scratch block. Output is
 * preserved on failure. This is a bounded port parser, not the full original. */
int rf_vclip_definition_read(const void *text,uint32_t bytes,const char *name,rf_vclip_definition *result);
int rf_vclip_definition_load(rf_vpp *tables,const char *name,uint32_t scratch_budget,rf_vclip_definition *result);
/* 4c1a97..4c1ce6: one particle of a vclip's own burst. The original makes
 * particle_count x scale of them, rounded up (rf_vclip_particle_births). The
 * authored direction is used where the caller names none; "radius_in_multiples"
 * scales radii; each particle starts spawn_radius x scale along its own way.
 * Bitmap and frame count are the caller's. Errors preserve RNG and output. */
uint32_t rf_vclip_particle_births(const rf_vclip_definition *clip,float scale);
int rf_vclip_particle(const rf_vclip_definition *clip,const float position[3],const float *direction,
    float scale,rf_random_state *random,rf_particle_spawn *out);
/* 4c9320: the bubbles a bullet leaves along start..end under water. They thin
 * out by how far the end is from the barrel (origin), 4 a metre there and none
 * from 24.2 m, 100 at most
 * for one movement. The whole part of the result is made, at index 0 up.
 * Bitmap (bubble01_A.tga) is the caller's. */
float rf_bullet_bubbles(const float origin[3],const float start[3],const float end[3]);
int rf_bullet_bubble(const float start[3],const float end[3],float bubbles,uint32_t index,rf_random_state *random,rf_particle_spawn *out);
/* One of the thirty that leave the barrel of a gun fired under water (4c96f0). */
int rf_muzzle_bubble(const float muzzle[3],rf_random_state *random,rf_particle_spawn *out);
/* 4100c6: one of the 16 splinters a shot lamp throws, from its "light_prop" tag
 * or else its centre (base), along its up axis (object +54). Bitmap (glasshard_A.tga) is the caller's. */
int rf_prop_glass_shard(const float base[3],const float up[3],rf_random_state *random,rf_particle_spawn *out);
typedef struct rf_explosion_central {
    char emitter[64];uint32_t process_per_frame;float min_size,play_factor;
} rf_explosion_central;
typedef struct rf_explosion_recipe {
    char name[32];uint32_t flags,central_count;float play_time;
    rf_explosion_central central[6];
    char sparks[64],head[64],tail[64];int32_t sparks_count;
    uint32_t present; /* bits 0/1/2: sparks/head/tail authored. */
    float central_random,head_time,head_random;
} rf_explosion_recipe;
/* Ordered metadata reader using 48dd90 defaults, with six-slot bounds.
 * Optional absent records are zeroed and marked absent, not runtime defaults.
 * Central random is shared and overwritten by each central entry. Emitter
 * names are owned but not resolved. Error preserves output. */
int rf_explosion_recipe_read(const void *text,uint32_t bytes,const char *name,rf_explosion_recipe *result);
int rf_explosion_recipe_load(rf_vpp *tables,const char *name,uint32_t scratch_budget,rf_explosion_recipe *result);
typedef struct rf_explosion_definition {
    rf_explosion_recipe recipe;
    rf_particle_definition emitters[9]; /* central 0..5, sparks 6, head 7, tail 8 */
    uint32_t resolved,resident_bytes,peak_bytes;
} rf_explosion_definition;
/* Port-owned resolved metadata, with prepared directions and no asset pointers.
 * Missing central emitters fail; optional missing emitters leave mask bits clear.
 * Resolve allocates nothing. Load reuses one scratch buffer for both tables;
 * budget counts retained definition plus scratch, excluding stack and allocator
 * metadata. Output preserved on error. No images, live particles or scheduling. */
int rf_explosion_definition_resolve(const rf_explosion_recipe *recipe,const void *emitters,
    uint32_t bytes,rf_explosion_definition *result);
int rf_explosion_definition_load(rf_vpp *tables,const char *name,uint32_t budget,rf_explosion_definition *result);
/* 48e7c5..48e879 central size gate/scaling. Returns NOT_FOUND when below
 * minimum (also unordered) or unresolved; preserves output on non-success.
 * Copies velocity/radius/lifetime scaled by size, plus shared random extent.
 * Position, direction, allocation, random sampling and creation remain separate. */
int rf_explosion_central_prepare(const rf_explosion_definition *definition,uint32_t slot,float size,
    rf_particle_definition *particle,float *random_extent);
typedef struct rf_explosion_clock {
    float elapsed,size;uint32_t live,active;
} rf_explosion_clock;
typedef struct rf_explosion_clock_actions {uint32_t process,release;} rf_explosion_clock_actions;
/* Central-only timing from 48e290. Increment elapsed, select process slots,
 * then release all live slots on strict recipe expiry. Caller executes process
 * in slot order before release in slot order; callbacks may not mutate these
 * inputs during selection. Inactive clocks produce no actions. Finite time/size
 * domain; output/state preserved on error. Trail updates and list ownership
 * remain separate. No animation clock or particle processing is implemented. */
int rf_explosion_clock_tick(const rf_explosion_recipe *recipe,float dt,
    rf_explosion_clock *clock,rf_explosion_clock_actions *actions);
/* movemodes.tbl fields and name/reference tables from original 433670.
 * Bounded archive read, one scratch allocation; output preserved on failure. */
int rf_movement_descriptor_load(rf_vpp *tables,uint32_t index,uint32_t budget,rf_movement_descriptor *result);
/* game.tbl $Max Entity Jump Height from 433dd0/433e94. Decimal parser is
 * shared with authored class numbers; no NXDK strtod stub. Output preserved
 * on missing/duplicate/invalid height. Loader uses one bounded scratch block. */
/* game.tbl433dd0 hazard rates: output lava then acid. */
int rf_game_liquid_damage_read(const void *text,uint32_t bytes,float rates[2]);
int rf_game_liquid_damage_load(rf_vpp *tables,uint32_t budget,float rates[2]);
int rf_game_jump_height_read(const void *text,uint32_t bytes,float *height);
int rf_game_jump_height_load(rf_vpp *tables,uint32_t budget,float *height);
/* game.tbl433fb3 completion-credit music selection. One nonempty quoted
 * name, at most63 bytes; missing/duplicate/malformed input preserves output.
 * Reuses the table lexer; loader scratch is budgeted and never retained. */
int rf_game_main_menu_music_read(const void *text,uint32_t bytes,char name[64]);
int rf_game_main_menu_music_load(rf_vpp *tables,uint32_t budget,char name[64]);
/* Optional entity.tbl $JumpSnd: -> class120, resolved against434cb0's Foley
 * names. Missing/empty/unknown sound names yield-1. First case-insensitive
 * class match; duplicate/malformed fields preserve output. No allocation,
 * sample loading or retained text pointers. Absent class is NOT_FOUND. */
int rf_entity_jump_sound_group_read(const void *text,uint32_t bytes,const char *class_name,
    const rf_foley_owner *owner,int32_t *group);
/* Repeated $LandSnd: Foley names bind the group's material slot0..9.
 * Bounded-port contract: initialize slots to-1, ignore empty/unknown names,
 * reject duplicate resolved materials and preserve output on errors. First
 * case-insensitive class match; no allocation or resource playback. */
int rf_entity_land_sound_groups_read(const void *text,uint32_t bytes,const char *class_name,
    const rf_foley_owner *owner,int32_t groups[10]);

typedef struct rf_entity_movement_values {
    float speed,slow_factor,fast_factor,acceleration;
    float radius; /* Authored $Movement Radius; zero means absent. */
} rf_entity_movement_values;
/* Numeric class +50..5c fields at 41be39..41bea0; absent factors default to 1.
 * Also retains authored $Movement Radius separately from collision spheres. */
int rf_entity_movement_load(rf_vpp *tables,const char *name,uint32_t budget,rf_entity_movement_values *result);
/* Entity creation 422ef0..422f2f: body drag (physics +8c) is 100 when the class
 * speed (+50) is zero, else mass * acceleration (+5c) / (k * speed), k = 2 when
 * class flags (+724) have 0x40, else 1. The physics body default (10) is
 * replaced by this for every created entity; swim resistance and the speed-mode
 * setter read it. Nonfinite inputs return 100. */
float rf_entity_class_drag(float mass,float speed,float acceleration,uint32_t class_flags);
typedef struct rf_entity_class_physics {
    float mass;
    char material[64];
    uint32_t flags,flags2;
    uint32_t movement_index,use_kind;
    float use_radius;
    float collision_radius; /* Optional authored $Collision Radius; zero if absent. */
} rf_entity_class_physics;
/* Authored mass/material/flag/use metadata only; movement_index identifies the
 * original 16-name table, not a resolved active movement descriptor. Missing
 * use-kind/radius starts at zero for a fresh static class. Later class defaults and mutations
 * are not applied. Unknown flags fail; errors preserve output. No allocation. */
int rf_entity_class_physics_read(const void *text,uint32_t bytes,const char *name,
    rf_entity_class_physics *result);
typedef struct rf_entity_material {
    uint32_t index;
    float elasticity,friction,density,buoyancy,traction;
} rf_entity_material;
/* Bounded port table storage. Lookup follows original 468740: exact ASCII
 * case-insensitive prefix before the first underscore, first declaration wins.
 * Read requires all ten coefficient records; output unchanged on error. The
 * lookup takes a successfully parsed table and NUL-terminated texture name. */
typedef struct rf_surface_materials {
    rf_entity_material materials[10];
    uint32_t count;
    struct {char name[32];uint32_t material;} prefixes[64];
} rf_surface_materials;
int rf_surface_materials_read(const void *text,uint32_t bytes,rf_surface_materials *result);
uint32_t rf_surface_material_lookup(const rf_surface_materials *table,const char *texture);

/* Bounded materials.tbl metadata reader. Unknown names select Default as in
 * 4686c0. Requires all five finite coefficients; output unchanged on failure.
 * Does not load bitmap prefixes, debris or hit sounds. No allocation. */
int rf_entity_material_read(const void *text,uint32_t bytes,const char *name,
    rf_entity_material *result);
typedef struct rf_entity_sphere_declarations {
    uint32_t count;rf_entity_sphere_override items[8];
} rf_entity_sphere_declarations;
/* Bounded installed-table metadata reader for named sphere overrides, optional
 * radius and spring constant/length. Missing options use -1 (length bits zero
 * until a spring is supplied). No class defaults or model matching; errors
 * preserve output. This is not the original full table parser. */
int rf_entity_sphere_declarations_read(const void *text,uint32_t bytes,const char *class_name,
    rf_entity_sphere_declarations *result);
typedef struct rf_entity_physics_config {
    rf_entity_class_physics authored;
    rf_entity_material material;
    rf_entity_sphere_declarations spheres;
} rf_entity_physics_config;
/* Port-owned archive binding: reads entity.tbl once, then reuses the same
 * scratch allocation for materials.tbl. Budget caps that temporary allocation;
 * output is caller-owned and contains no archive pointers. Errors preserve it.
 * Does not resolve model spheres/poses or construct a gameplay body. */
int rf_entity_physics_config_load(rf_vpp *tables,const char *class_name,
    uint32_t scratch_budget,rf_entity_physics_config *result);
/* Additive SP class receipt from the existing class-initialization path.
 * Retains actual ordered CSPH model_index, radius and selected_scalar (1 by
 * default), using unchanged name-prefix overrides and physical X/Z centering.
 * Output contains eight initialized rows plus the admitted count; both remain
 * unchanged on failure. No allocation or actor/class qualification is added.
 * Later hit-location centers must be reposed from the raw model CSPH records,
 * not taken from these physical initialization centers. */
int rf_entity_class_spheres_resolve(const rf_model_file *model,const float (*matrices)[12],uint32_t bone_count,
    const rf_entity_physics_config *config,rf_entity_class_sphere spheres[8],uint32_t *sphere_count);
/* Existing actor class geometry path shared with NPC setup: pose up to eight
 * named CSPH records, apply class X/Z centering and authored overrides.
 * Caller supplies the first class-initialization pose, not each actor's later
 * animated pose. Outputs preserve on error; no allocation or class cache. */
int rf_entity_class_spheres_build(const rf_model_file *model,const float (*matrices)[12],uint32_t bone_count,
    const rf_entity_physics_config *config,rf_physics_sphere spheres[8],uint32_t *sphere_count);
/* Crouch sampling from423bd0 on private playback/resource copies. The caller
 * supplies the first class-initialization pose and its standing spheres; this
 * does not select that pose or establish first-user cache ownership. Samples
 * crouch after0.2 seconds at zero root displacement, applies class centering,
 * and optionally returns standing/crouching eye offsets. Inputs remain intact;
 * outputs preserve on failure. At most256 bones/eight spheres. Scratch budget
 * counts copied resources and bone matrices, excluding stack/allocator metadata.
 * Handles and resources use the same indices; archives must remain open. */
int rf_entity_class_stance_build(const rf_model_file *model,const rf_model_bone *bones,uint32_t bone_count,
    const rf_motion_playback_state *initial,const rf_motion_file *const *handles,
    const rf_motion_playback_resource *resources,uint32_t resource_count,int32_t crouch,
    const rf_entity_physics_config *config,const rf_physics_sphere *standing,uint32_t sphere_count,
    rf_physics_stance_cache *result,const rf_model_attachment *eye,const float eye_transform[12],
    float *eye_offsets,uint32_t scratch_budget);
/* Positive authored-mass creation subset used by the current actor: prepare
 * coefficients/flags, open fresh body, then install copied class spheres.
 * Generated mass, class-pose initialization and entity registration are separate.
 * Empty destination required; failure closes temporaries and preserves output.
 * Budget includes body and copied records; stack/allocator metadata excluded. */
int rf_entity_body_open(const rf_entity_physics_config *config,const rf_physics_sphere *spheres,
    uint32_t count,const float position[3],const float orientation[9],uint32_t creation_flags,
    uint32_t budget,rf_physics_body *result);
int rf_entity_body_open_accounted(const rf_entity_physics_config *config,const rf_physics_sphere *spheres,
    uint32_t count,const float position[3],const float orientation[9],uint32_t creation_flags,
    uint32_t budget,rf_physics_body *result,const rf_prepare_memory *memory);

typedef struct rf_entity_lod_distances {
    uint32_t count;float distances[4];
} rf_entity_lod_distances;
/* Authored $LOD Distances from41bad7..41bb30; retain first four, consume
 * surplus numbers. Missing list is empty; no sorting or runtime selection.
 * Bounded grammar rejects malformed/duplicate lists; errors preserve output. */
int rf_entity_lod_distances_read(const void *text,uint32_t bytes,const char *name,
    rf_entity_lod_distances *result);

/* Original41bd0d..41bd7c: eleven default1 factors, named overrides in order.
 * Name IDs follow48ab50/59f7b4; duplicate factors use the last value.
 * Selected class only, finite numbers, unknown names fail without output writes. */
int rf_entity_damage_factors_read(const void *text,uint32_t bytes,const char *name,float factors[11]);

typedef struct rf_entity_eye_limits {float minimum[3],maximum[3];} rf_entity_eye_limits;

/* Selected class metadata from41bb32..41bbb9. Empty model retains the source
 * instance; absent emitter has an empty name and lifetime -1. Names are owned,
 * not runtime model/emitter handles. Port parser requires ordered, unique corpse
 * fields and finite lifetime; selected-class errors preserve output.
 * Body temperature comes from41d4bc..41d4db, optional finite Fahrenheit,0 default. */
typedef struct rf_entity_corpse_config {
    char model[64],emitter[64];float emitter_lifetime,body_temperature;
} rf_entity_corpse_config;
int rf_entity_corpse_config_read(const void *text,uint32_t bytes,const char *name,
    rf_entity_corpse_config *result);

typedef struct rf_entity_rotation_values {float maximum_velocity,acceleration;} rf_entity_rotation_values;
/* Required authored Max Rot Vel / Rot Acceleration, original class60/64.
 * Finite signed values retained; malformed/duplicate/missing fields preserve output. */
int rf_entity_rotation_values_read(const void *text,uint32_t bytes,const char *name,rf_entity_rotation_values *result);

typedef struct rf_entity_seed_class {
    uint32_t record_index;
    char model[64];uint32_t model_kind;
    rf_entity_creation_vitals_class vitals;
    rf_entity_class_physics physics;
    rf_entity_lod_distances lod;
    float damage_factors[11];
    rf_entity_eye_limits eye_limits;
    rf_entity_corpse_config corpse;
    float unholster_delay; /* Original classf78, seconds; owned scalar. */
    rf_entity_rotation_values rotation;
} rf_entity_seed_class;
typedef struct rf_entity_seed {
    uint32_t class_index;
    rf_level_entity_spawn spawn;
} rf_entity_seed;
typedef struct rf_entity_seeds {
    rf_level_owned_entities records;
    rf_entity_seed *items;
    rf_entity_seed_class *classes;
    uint32_t class_count,resident_bytes,peak_bytes;
} rf_entity_seeds;
/* Port-owned construction inputs, not live actors. Empty destination required.
 * Budget includes owner, retained allocations and peak table scratch, excluding
 * stack/allocator overhead. Class names share owned records, compared ignoring
 * ASCII case. Archives may close after success. Failure preserves destination. */
int rf_entity_seeds_open(const rf_level *level,rf_vpp *tables,uint32_t budget,rf_entity_seeds *result);
void rf_entity_seeds_close(rf_entity_seeds *seeds);
/* One class's seeds_open fields read from tables' entity.tbl by name;
 * record_index is left zero. Failure preserves output. */
int rf_entity_seed_class_read(rf_vpp *tables,const char *name,rf_entity_seed_class *result);
typedef struct rf_entity_skeleton {
    char model[64];rf_model_bone *bones;uint32_t count;
} rf_entity_skeleton;
typedef struct rf_entity_skeletons {
    rf_entity_skeleton *items;uint32_t *class_indices;
    uint32_t count,class_count,resident_bytes,peak_bytes;
} rf_entity_skeletons;
/* Successful loaded-class setup424520/4246e0: only kind2 humanoid classes
 * select spine/head bones; all others resolve to -1. Does not model setup's
 * already-initialized flag or failed model loading. Failure preserves output. */
int rf_entity_class_death_bones(const rf_entity_seeds *seeds,const rf_entity_skeletons *skeletons,
    uint32_t class_index,int32_t out[3]);
/* Level-owned shared immutable bones for kind2 classes. Non-skeletal classes
 * map to UINT32_MAX. No per-actor pose, geometry, skins or animation ownership.
 * Requires successful seeds, empty output. Budget includes owner/heap/scratch,
 * excluding stack and allocator overhead. Errors preserve output; archives and
 * seeds may close after success. Close clears storage and is repeatable. */
int rf_entity_skeletons_open(const rf_entity_seeds *seeds,rf_vpp *meshes,uint32_t budget,rf_entity_skeletons *result);
void rf_entity_skeletons_close(rf_entity_skeletons *skeletons);
typedef struct rf_entity_render_model {
    rf_model_file file;rf_model_geometry *lods;float (*stored)[12];uint32_t bone_count;
    rf_model_collision_sphere collision_spheres[8];uint32_t collision_sphere_count;
} rf_entity_render_model;
typedef struct rf_entity_render_models {
    rf_entity_render_model *items;uint32_t count,resident_bytes;
} rf_entity_render_models;
/* One immutable copy of every model LOD and bind transform per shared skeleton.
 * Bone/skeleton index order must stay stable; file metadata borrows meshes for
 * later material reads. Geometry itself is resident. No textures, posed vertices
 * or render scratch. Budget includes owner/arrays, excludes allocator/stack.
 * Empty output required; failure preserves it. Close is repeatable. */
int rf_entity_render_models_open(const rf_entity_skeletons *skeletons,rf_vpp *meshes,uint32_t budget,rf_entity_render_models *result);
void rf_entity_render_models_close(rf_entity_render_models *models);
typedef struct rf_entity_collision_models {
    rf_model_skin_geometry *items;uint32_t *lod_indices;uint32_t count,resident_bytes,max_vertices;
} rf_entity_collision_models;
/* Own the original initial collision selection: last LOD of the first SUBM
 * per shared skeletal model, as54e200 reads it. No static fallback or dynamic
 * LOD selection. Budget includes owner/arrays/blobs/views, excludes scratch
 * and allocator overhead. Source render-model indices must stay stable. */
int rf_entity_collision_models_open(const rf_entity_render_models *models,uint32_t budget,rf_entity_collision_models *result);
void rf_entity_collision_models_close(rf_entity_collision_models *models);

typedef struct rf_entity_appearance {
    uint32_t skeleton,texture_count;char (*textures)[64];
} rf_entity_appearance;
typedef struct rf_entity_appearances {
    rf_entity_appearance *items;uint32_t *actor_indices;
    uint32_t count,actor_count,resident_bytes,peak_bytes;
} rf_entity_appearances;
/* Authored class/skin binding, shared by skeleton and ordered case-insensitive
 * replacement names. Empty skin uses base materials; non-skeletal actors map
 * to UINT32_MAX. This is port binding, not original dynamic skin switching.
 * Owns names/mappings; archives/seeds may close after success. Same skeleton
 * index order required. Budget includes table scratch and worst-case item slots.
 * Empty destination; failures preserve it; close is repeatable. No images. */
int rf_entity_appearances_open(const rf_entity_seeds *seeds,const rf_entity_skeletons *skeletons,
    rf_vpp *tables,uint32_t budget,rf_entity_appearances *result);
void rf_entity_appearances_close(rf_entity_appearances *appearances);
typedef struct rf_entity_pose {
    uint32_t skeleton,bone_count;rf_motion_playback_state playback;
    rf_motion_controller controller;
    float (*matrices)[12];uint16_t *generations;rf_model_bone_override *overrides;
} rf_entity_pose;
typedef struct rf_entity_collision_cache {
    float (*matrices)[12];uint16_t *generations;uint32_t bone_count,skeleton,allocated_bytes;
} rf_entity_collision_cache;
/* Separate per-model prepared skinning cache. Budget includes this owner and
 * one allocation of50 bytes per bone. Initial stamps differ from the pose's
 * current generation. No playback references are acquired. Close repeatable. */
int rf_entity_collision_cache_open(const rf_entity_pose *pose,uint32_t budget,rf_entity_collision_cache *cache);
void rf_entity_collision_cache_close(rf_entity_collision_cache *cache);
/* Bind an already evaluated pose to the owned collision cache. Every evaluated
 * stamp must be current; skeleton/count must match. Errors preserve the view.
 * Stable disjoint stored/evaluated/cache arrays required. A moved pose with the
 * same skeleton/count can reuse the cache; a replacement model needs reopen. */
int rf_entity_collision_cache_view(rf_entity_collision_cache *cache,const rf_entity_pose *pose,
    const float (*stored)[12],rf_collision_model_skin_pose *view);

typedef struct rf_entity_poses {
    rf_entity_pose *items;float (*matrices)[12];uint16_t *generations;
    uint32_t count,bone_count,resident_bytes;rf_model_bone_override *overrides;
} rf_entity_poses;
/* Separate playback/cache storage per authored skeletal actor; no active motions
 * or valid cached matrices initially. Non-skeletal entries have UINT32_MAX.
 * Skeleton index order must remain stable while using poses. Empty destination;
 * budget covers owner/arrays, excluding stack/allocator overhead. New instances
 * only, not a reset/release path for live motion references. Failure preserves
 * destination; close releases arrays. Original character limit is50 bones. */
int rf_entity_poses_open(const rf_entity_seeds *seeds,const rf_entity_skeletons *skeletons,uint32_t budget,rf_entity_poses *result);
void rf_entity_poses_close(rf_entity_poses *poses);
/* Original41ba4d classification of the last-dot extension: vfx=3,vcm=2,
 * otherwise1, ASCII-insensitive. Bounded port input; error preserves output. */
int rf_entity_model_kind(const char *model,uint32_t *kind);
/* Required entity.tbl $Life, $Envirosuit and $FOV metadata from41bcba.
 * field_764 contains binary32 cos(FOV * binary32(pi/180) *0.5).
 * Selected class only, ASCII-insensitive name, no allocation in read. Missing
 * or repeated required fields fail; FOV0..360 and finite numbers are the port
 * input domain. Loader owns one bounded scratch block. Outputs preserved on
 * error; this is a port parser, not execution of the full original loader. */
int rf_entity_vitals_config_read(const void *text,uint32_t bytes,const char *class_name,
    rf_entity_creation_vitals_class *result);
int rf_entity_vitals_config_load(rf_vpp *tables,const char *class_name,uint32_t scratch_budget,
    rf_entity_creation_vitals_class *result);
/* Required class718 seconds, original41c4ff..41c510. Selected declaration
 * only, finite nonnegative value, duplicate/missing clause rejects. */
int rf_entity_blind_pursuit_read(const void *,uint32_t,const char *,float *);
int rf_entity_blind_pursuit_load(rf_vpp *,const char *,uint32_t,float *);

typedef struct rf_entity_assets {
    char model[64];
    char textures[64][64];uint32_t texture_count;
} rf_entity_assets;
/* Metadata reader for installed entity.tbl syntax, not the original full table
 * parser. Caller-owned text, no allocation; class/skin comparisons ignore ASCII
 * case. Empty skin selects authored base materials. Preserves .vcm/.v3d names
 * verbatim: runtime compiled-filename resolution is separate. Empty model means
 * the class has no authored model (e.g. a camera). Output unchanged
 * on failure. Limits: token 255 bytes, asset 63 bytes, 64 skin replacements. */
int rf_entity_assets_read(const void *text,uint32_t bytes,const char *class_name,
    const char *skin,rf_entity_assets *assets);
/* Original41c2a5..41c461 numbered $Corona (Glare) metadata. Headlamp is
 * membership by glare class name, as in42351f..42356c, not by tag slot.
 * One-based ordinal, no allocation; absent class/ordinal returns NOT_FOUND.
 * Empty authored name is valid. Both outputs are preserved on failure. */
int rf_entity_corona_read(const void *text,uint32_t bytes,const char *class_name,
    uint32_t ordinal,char glare[64],uint32_t *headlamp);
/* Bounded clutter.tbl model/replacement metadata, with the same storage limits.
 * $Class Name selects the class; first matching skin wins (410d30).
 * Empty skin selects base materials. No glare lookup, compiled filename
 * conversion, full40f4f0 parser or4104a0 factory equivalence is claimed. */
int rf_clutter_assets_read(const void *text,uint32_t bytes,const char *class_name,
    const char *skin,rf_entity_assets *assets);
/* Same selection with the optional +Glare immediately following the skin's
 * replacement list. First case-insensitive class/skin wins; absent override
 * publishes empty name/present0. All three outputs preserved on failure.
 * Name is owned metadata, not a resolved runtime glare class ID. */
int rf_clutter_skin_assets_read(const void *text,uint32_t bytes,const char *class_name,
    const char *skin,rf_entity_assets *assets,char glare[64],uint32_t *present);
/* Load entity.tbl into temporary storage capped by table_budget; release it
 * before return. Output unchanged on failure. Port-owned archive integration. */
int rf_entity_assets_load(const char *tables_path,const char *class_name,
    const char *skin,rf_entity_assets *assets,uint32_t table_budget);
/* Select one authored +State motion from entity.tbl. Empty weapon selects only
 * the base block; a named weapon selects only that +Weapon Specific block.
 * No fallback, filename conversion or playback policy is inferred. ASCII case
 * insensitive keys; quoted empty motion is a valid explicit declaration.
 * Port metadata parser, not original table-parser equivalence. Output is a
 * zero-filled 64-byte name on success and unchanged on failure. */
int rf_entity_state_motion_read(const void *text,uint32_t bytes,const char *class_name,
    const char *weapon,const char *state,char motion[64]);
typedef struct rf_entity_action_declaration {char motion[64],sound[64];} rf_entity_action_declaration;
/* Selected +Action name, motion and sound-class label. Exact base/weapon group,
 * ASCII-insensitive selection, no fallback. Empty quoted values are retained.
 * Port parser, no allocation, errors preserve output; sound ID resolution and
 * one-shot registration are separate. */
int rf_entity_action_read(const void *text,uint32_t bytes,const char *class_name,
    const char *weapon,const char *action,rf_entity_action_declaration *result);
int rf_entity_state_motion_load(const char *tables_path,const char *class_name,
    const char *weapon,const char *state,char motion[64],uint32_t table_budget);
/* Port binding of one exact table declaration to a validated compiled motion.
 * No fallback or registration/cache policy. Absent/empty/missing motion returns
 * NOT_FOUND. Caller keeps motions archive open. Output unchanged on failure. */
int rf_entity_state_motion_open(const char *tables_path,const char *class_name,
    const char *weapon,const char *state,rf_vpp *motions,uint32_t table_budget,rf_motion_file *file);
typedef struct rf_entity_state_declaration {
    char motion[64];uint32_t marker_count;float marker_frames[2];
} rf_entity_state_declaration;
/* Exact state plus optional +Footstep Trigger pair in authored left/right order.
 * Bounded port parser, not original full-table parser equivalence. Duplicate
 * pairs, missing/invalid numbers and duplicate selected states fail unchanged. */
int rf_entity_state_declaration_read(const void *text,uint32_t bytes,const char *class_name,
    const char *weapon,const char *state,rf_entity_state_declaration *result);
typedef struct rf_entity_default_weapons {int32_t primary,secondary,melee;} rf_entity_default_weapons;
/* Required quoted primary/secondary and optional melee defaults. Empty and
 * unknown names map to -1 (41bf57..41c073); absent melee also maps to -1.
 * Duplicate or missing required fields fail unchanged. Metadata subset. */
int rf_entity_default_weapons_read(const void *text,uint32_t bytes,const char *class_name,
    const rf_weapon_names *weapons,rf_entity_default_weapons *result);
typedef struct rf_entity_state_set {
    int32_t states[23];uint32_t count;
    rf_motion_cache_record cache[68];rf_motion_file files[68];
    uint32_t cache_indices[68];uint8_t looping[68];int32_t actions[45];char action_sounds[45][64];
    uint32_t weapon_groups[2];rf_entity_default_weapons default_weapons;
    uint32_t marker_counts[23];float marker_frames[23][2];
    uint32_t action_declarations[2]; /* Present even when the declared motion is empty. */
} rf_entity_state_set;
typedef struct rf_entity_weapon_motion_group {
    uint32_t class_index,weapon,count;
    int32_t states[23],actions[45];char action_sounds[45][64];
    rf_motion_file *files;uint8_t *looping;char (*identities)[64];
    uint32_t action_declarations[2];
} rf_entity_weapon_motion_group;
/* Startup canonical declaration-name lookup; clip availability is separate.
 * Masks come from successful action declarations in the selected class/group. */
int rf_entity_action_declarations_read(const void *text,uint32_t bytes,const char *class_name,const char *weapon,uint32_t result[2]);
int32_t rf_entity_declared_action_lookup(const uint32_t declarations[2],uint32_t model,uint32_t model_kind,const char *name);
typedef struct rf_entity_base_motions {
    rf_entity_state_set *classes;uint32_t class_count,resident_bytes,peak_bytes;
    rf_weapon_names weapons;
    rf_entity_weapon_motion_group *groups;uint32_t group_count;
} rf_entity_base_motions;
/* Retain canonical base state and action mappings per skeletal class, reading the
 * table once. Motion files borrow the caller's open immutable motions archive.
 * Includes sparse declared skeletal weapon groups, retaining only their actual
 * resource counts. Base authored footstep pairs and sound labels retained; no
 * sound-ID resolution, initial selection or playback. Each group's states/actions share local indices;
 * identities retain authored cache names (last-dot stems), which must not be
 * inferred from compiled filenames (first-dot stems). cache_indices maps each
 * base resource to its cache record; compact groups own the corresponding names.
 * Identical files with different looping flags register distinct entries.
 * Budget includes owner/arrays/table scratch; errors preserve empty output.
 * Port ownership and local motion indices, not the original global registry. */
int rf_entity_base_motions_open(const rf_entity_seeds *seeds,rf_vpp *tables,rf_vpp *motions,uint32_t budget,rf_entity_base_motions *result);
void rf_entity_base_motions_close(rf_entity_base_motions *motions);
/* Exact group only, NULL if absent; fallback/state switching policy is external. */
const rf_entity_weapon_motion_group *rf_entity_weapon_motion_find(const rf_entity_base_motions *motions,uint32_t class_index,int32_t weapon);
typedef struct rf_entity_model_motion {
    rf_motion_file file;char identity[64];uint8_t looping;
    rf_motion_weight_envelope comparison; /* Track-zero envelope, as in existing playback adapter. */
    int32_t markers[2];uint32_t marker_mask;
} rf_entity_model_motion;
typedef struct rf_entity_model_motions {
    rf_entity_model_motion *items;rf_motion_marker_names *marker_names;uint32_t count;
} rf_entity_model_motions;
typedef struct rf_entity_motion_mapping {
    uint32_t class_index,skeleton;int32_t weapon,states[23],actions[45];
} rf_entity_motion_mapping;
typedef struct rf_entity_motion_catalog {
    rf_entity_model_motions *models;rf_entity_motion_mapping *mappings;
    uint32_t model_count,mapping_count,class_count,resident_bytes,peak_bytes;
} rf_entity_motion_catalog;
/* Stable per-skeleton indices across class base/weapon groups. Requires owners
 * returned by skeletons_open/base_motions_open for the same seeds. Classes are
 * visited in seed order, weapon groups before base (422360); resolved cache
 * identity + exact loop byte keys use 539be0/51cc42 helpers. Original global
 * cache order and selection are not reproduced here. Per-model marker_names
 * retain two bounded names per motion index in contiguous owned storage. Base footstep markers are
 * registered in class/state order and shared across model/loop identities.
 * First class_count mappings are base, followed by source weapon-group order.
 * Maps/resources survive closing inputs; motion archives and skeleton index
 * order must remain valid. Sounds stay in the source bindings. No playback.
 * Empty destination; budget includes owner/heap/workspace (not stack/allocator
 * overhead). Errors preserve output. Close is repeatable. */
int rf_entity_motion_catalog_open(const rf_entity_skeletons *skeletons,
    const rf_entity_base_motions *bindings,uint32_t budget,rf_entity_motion_catalog *result);
void rf_entity_motion_catalog_close(rf_entity_motion_catalog *catalog);
/* Before playback resources/poses are created only: append an authored clip
 * with stable existing indices, identity+loop deduplication, zero new markers.
 * Reallocation peak stays within budget; failure preserves catalog and index.
 * Archive is borrowed; this registers metadata, not resident motion payload. */
int rf_entity_motion_catalog_find(const rf_entity_motion_catalog *,uint32_t skeleton,
    const char *name,uint32_t loop,int32_t *index);
int rf_entity_motion_catalog_append(rf_entity_motion_catalog *,uint32_t skeleton,
    rf_vpp *,const char *name,uint32_t loop,uint32_t budget,int32_t *index);
/* Evaluate an actor's existing playback into its owned bone cache. Owners must
 * share stable skeleton indices; motion archives remain open. At most16 active
 * slots are projected into bounded stack scratch, with no heap allocation or
 * reference changes. Playback and catalog are read-only. Pending displacement
 * is consumed by evaluated roots. As with model_evaluate_playback, archive or
 * sampling failures may leave partial matrices/generations; caller must stop
 * using the failed pose. This does not select, advance or render an actor. */
int rf_entity_pose_evaluate(rf_entity_pose *pose,const rf_entity_skeletons *skeletons,
    const rf_entity_motion_catalog *catalog,float pending_displacement[3]);

typedef struct rf_entity_playback_model {
    rf_motion_playback_resource *resources;uint32_t *cache_ids;uint32_t count;
} rf_entity_playback_model;
typedef struct rf_entity_playback_resources {
    rf_entity_playback_model *models;rf_motion_playback_resource *resources;uint32_t *cache_ids;
    uint32_t model_count,resource_count,cache_count,resident_bytes,peak_bytes;
} rf_entity_playback_resources;
/* Shared mutable reference counters per catalog registration, initially zero.
 * Cache IDs join last-dot/case aliases across models and loop flags, using the
 * original cache key helper (at most800 unique identities). No lazy load/unload.
 * Budget includes retained arrays and temporary identity cache; excludes stack
 * and allocator overhead. Empty output required; errors preserve it. */
int rf_entity_playback_resources_open(const rf_entity_motion_catalog *catalog,uint32_t budget,rf_entity_playback_resources *result);
/* Level teardown only, after all actors using these counters have stopped. */
void rf_entity_playback_resources_close(rf_entity_playback_resources *resources);
/* Sum runtime references across all registrations of one cache identity.
 * Rejects negative counters/overflow without changing output. Does not release
 * any archive data; callers must not infer unloadability from a single slot. */
int rf_entity_playback_cache_references(const rf_entity_playback_resources *resources,uint32_t cache_id,uint32_t *references);
/* Advance existing actor playback, then refresh its owned pose cache. Shared
 * owners must correspond to the same catalog. Selection/weighting is external.
 * A sampling error can leave an advanced playback/partial pose; stop the actor
 * and release its slots before destroying these owners. No heap allocation. */
int rf_entity_pose_advance(rf_entity_pose *pose,const rf_entity_skeletons *skeletons,
    const rf_entity_motion_catalog *catalog,rf_entity_playback_resources *resources,float elapsed,float displacement[3]);
/* Port-owned sharing of identical fully stale skeletal evaluations within ONE
 * simulation tick. Playback/controllers/events still advance per actor. Reset
 * before every tick and before any skeleton/catalog payload changes or releases.
 * No heap allocation; 16 bounded entries (<44KiB on either supported build).
 * Enabled overrides and partially current generation caches use the ordinary
 * evaluator. Exact sampling keys include skeleton, active count and live
 * motion/tick/weight slots, primary slot and pending displacement; inactive
 * slots and post-update controller selectors are not pose inputs. Owners and
 * immutable motion payloads must outlive the batch. */
typedef struct rf_entity_pose_batch_entry {
    uint32_t skeleton,bone_count;
    rf_motion_slot_state active;
    float displacement[3],matrices[50][12];
} rf_entity_pose_batch_entry;
typedef struct rf_entity_pose_batch {
    const rf_entity_skeletons *skeletons;
    const rf_entity_motion_catalog *catalog;
    uint32_t count,next,hits,misses,bypasses;
    rf_entity_pose_batch_entry entries[16];
} rf_entity_pose_batch;
void rf_entity_pose_batch_reset(rf_entity_pose_batch *batch);
int rf_entity_pose_advance_shared(rf_entity_pose *pose,const rf_entity_skeletons *skeletons,
    const rf_entity_motion_catalog *catalog,rf_entity_playback_resources *resources,
    float elapsed,float displacement[3],rf_entity_pose_batch *batch);
/* Release exactly this actor's active references, reset playback and invalidate
 * bone cache stamps. Other actors sharing registrations retain their counters.
 * Empty playback is repeatable; invalid slots/counts preserve the owner/pose. */
int rf_entity_pose_release(rf_entity_pose *pose,rf_entity_playback_resources *resources);
/* Port-owned mutable model state for actor-to-corpse handoff. Immutable
 * skeleton/geometry/material/catalog data stay level-owned and must outlive it.
 * One allocation contains matrices and cache stamps; playback references move,
 * they are not duplicated. This is a storage adaptation for the original shared
 * model-instance transfer, not a reconstruction of502880's complete instance. */
typedef struct rf_entity_owned_pose {
    rf_entity_pose pose;void *storage;uint32_t allocated_bytes;
} rf_entity_owned_pose;
/* Empty result and disjoint valid source storage required. Budget covers the
 * new owner/cache allocation; existing level arrays remain charged separately.
 * On success source is consumed (skeleton UINT32_MAX, empty playback and invalid
 * cache stamps), with its level-owned backing pointers preserved for teardown.
 * Errors preserve source, result and shared reference counters. */
int rf_entity_pose_take(rf_entity_pose *source,const rf_entity_playback_resources *resources,
    uint32_t budget,rf_entity_owned_pose *result);
/* Move a registered pose without unlinking or changing model identity. The
 * published pointer and registration active list switch together on success.
 * Registration must belong to a caller-maintained valid ring. Errors preserve
 * registration, published/source pose, result and references. Retire the node
 * before closing the owned pose; immutable level resources must still exist. */
int rf_entity_registered_pose_take(rf_model_skeletal_registration *registration,
    rf_entity_pose **published,const rf_entity_playback_resources *resources,
    uint32_t budget,rf_entity_owned_pose *result);
/* Releases moved playback references exactly once, then cache storage. Empty
 * close is repeatable; invalid references preserve the owner for recovery. */
int rf_entity_owned_pose_close(rf_entity_owned_pose *pose,rf_entity_playback_resources *resources);

/* Initial unlinked, nonplayer actor selection from creation-cleared intent and
 * velocity, action0 and flags0. Uses base bindings before later weapon overlay.
 * Verified opening-class startup composition, not a complete actor constructor.
 * Resolves authored movement through the supplied16 loaded descriptors, using
 * the same creation mode/physics flags as retained bodies.
 * All poses must be fresh. On failure callers must release any active poses
 * before freeing shared resources; earlier actors may already be initialized. */
int rf_entity_poses_start_initial(const rf_entity_seeds *seeds,const rf_entity_skeletons *skeletons,
    const rf_entity_motion_catalog *catalog,rf_entity_playback_resources *resources,rf_entity_poses *poses,const rf_movement_descriptor descriptors[16],float elapsed);
/* Compose a base catalog map and an optional already-resolved weapon map using
 * the42ab20 overlay rule. Inputs must share class/skeleton; base weapon is-1.
 * Result keeps base entries when weapon entries are-1. Does not choose a weapon,
 * resolve its alias, alter playback or resolve sound labels. For an overridden
 * action use its weapon-group sound label; otherwise retain the base label.
 * Output may alias either input; invalid input leaves it unchanged. */
int rf_entity_motion_mapping_overlay(const rf_entity_motion_mapping *base,
    const rf_entity_motion_mapping *weapon,rf_entity_motion_mapping *result);
typedef struct rf_entity_motion_selection {
    rf_entity_motion_mapping mapping;const char *action_sounds[45];
    uint32_t action_declarations[2]; /* Names follow copied action records, not motion availability. */
} rf_entity_motion_selection;
/* Initial base selection, before runtime weapon overlays. Sound strings borrow
 * bindings; retain that owner while using the selection. No animation starts.
 * Catalog and bindings must originate from the same seeds; skeletal classes
 * only, non-skeletal returns NOT_FOUND. Errors preserve output. */
int rf_entity_motion_selection_base(const rf_entity_motion_catalog *catalog,
    const rf_entity_base_motions *bindings,uint32_t class_index,rf_entity_motion_selection *result);
/* Apply42ab20's weapon selection to the compact view: negative weapon is a
 * no-op; nonnegative IDs resolve machine-pistol-special to machine-pistol, then
 * restore base and overlay available records. Sound labels follow their action
 * record, including explicit empty labels. Does not grant/equip weapons, change
 * playback, or decide when selection should occur. Output is unchanged on error. */
int rf_entity_motion_selection_weapon(const rf_entity_motion_catalog *catalog,
    const rf_entity_base_motions *bindings,uint32_t class_index,int32_t weapon,
    rf_entity_motion_selection *result);
/* Normal-SP startup grants composed with concrete42ab20 animation selection.
 * Catalog/bindings/supply share weapon IDs. Selection is an existing base/live
 * view; negative primary preserves it. No model creation or playback advance. */
int rf_entity_startup_weapon_bindings_sp(rf_weapon_inventory *,rf_weapon_startup_state *,
    const int32_t defaults[3],const rf_weapon_supply_catalog *,
    const rf_entity_motion_catalog *,const rf_entity_base_motions *,uint32_t class_index,
    rf_entity_motion_selection *);

/* Register the 23 canonical state names (0x418030 order) from one exact base
 * or weapon block. Missing/empty declarations map to -1; missing referenced
 * files fail the whole operation. Distinct cache identities register once as
 * looping states. Port-owned composition, no fallback or playback transition.
 * Reads entity.tbl once; budget covers temporary table + working set, excluding
 * caller's output. Output unchanged on error. Result borrows motions archive;
 * no result heap allocation or close operation, caller retains archive lifetime. */
int rf_entity_state_set_open(const char *tables_path,const char *class_name,
    const char *weapon,rf_vpp *motions,uint32_t budget,rf_entity_state_set *result);
/* Skeletal loader 0x51ce60's .v3c specialization of 0x5142d0/0x514330.
 * This does not select the loader for arbitrary entity model types (.v3d etc.).
 * Replaces everything from the last dot, including dots in directory names;
 * otherwise appends .v3c. Case is preserved. Input must terminate within 64
 * bytes; output is at most 63 bytes plus NUL. Supports in-place use, preserves
 * output on failure. Callers must skip model-less entities: empty input here
 * deliberately produces .v3c, matching the original filename helper. */
int rf_entity_skeletal_filename(const char *authored,char compiled[64]);
typedef struct rf_level_actor_assets {
    rf_level_entity entity;
    rf_entity_assets assets;
    rf_vpp_entry mesh;
} rf_level_actor_assets;
typedef struct rf_entity_skeletal_assets {
    rf_entity_assets assets;
    rf_vpp_entry mesh;
} rf_entity_skeletal_assets;
/* Class/skin resource binding without a serialized level entity. Resolves only
 * authored .vcm models; no spawn, skin-index policy, mesh decoding or ownership
 * registration. Table budget caps scratch allocation. Output unchanged on
 * failure; caller retains meshes archive. Shares the level-actor resolver. */
int rf_entity_skeletal_assets_load(const char *tables_path,const char *class_name,
    const char *skin,rf_vpp *meshes,uint32_t table_budget,rf_entity_skeletal_assets *result);
/* Port-owned binding: select a validated UID, load its class/skin metadata,
 * resolve a .vcm declaration and find the compiled mesh. Only skeletal authored
 * models are supported; empty/other extensions return FORMAT. No aliasing,
 * spawning, animation selection or mesh decoding. Caller retains level/mesh
 * archives. table_budget caps temporary table bytes; output unchanged on error. */
int rf_level_actor_assets_load(const rf_level *level,int32_t uid,const char *tables_path,
    rf_vpp *meshes,uint32_t table_budget,rf_level_actor_assets *result);
/*41c48c..41c4ce: classf78 $Unholster Delay, default0 seconds. Read the
 * selected entity block; reject duplicate/malformed values, preserve output
 * on error. Numeric parsing uses the shared Xbox-compatible decimal reader. */
int rf_entity_unholster_delay_read(const void *text,uint32_t bytes,const char *name,float *seconds);
/*41bd7c..41be39: optional paired relative-eye PHB degrees converted to radians.
 * Absent pair defaults to(-pi/2,0,0)/(pi/2,0,0). Finite decimal vectors only;
 * malformed/duplicate pairs fail with output unchanged. Minimum bank bits
 * are the raw class74 word consumed by original death clearance. */
int rf_entity_eye_limits_read(const void *text,uint32_t bytes,const char *name,rf_entity_eye_limits *result);

#endif
