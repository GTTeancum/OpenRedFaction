#ifndef RF_EVENT_H
#define RF_EVENT_H
#include "rf/timer.h"
#include "rf/event_cycle.h"
#include "rf/event_threshold.h"
#include "rf/entity.h"
#include "rf/physics.h"
#include "rf/level.h"
#include "rf/object_registry.h"
#include "rf/level_particles.h"
#include "rf/campaign.h"
/* Original 4bd700: case-insensitive authored name to type 0..89; -1 for
 * unknown/NULL. Name must be NUL-terminated. Type recognition does not imply
 * that the corresponding runtime action has been reconstructed. */
int32_t rf_event_type_id(const char *name);
typedef struct rf_switch_state {
    uint32_t disabled;int32_t limit;uint32_t unlimited,activations;int32_t mode;
} rf_switch_state;
/* 462626 -> 4b83e0: authored words[0:2] are disabled/limit, values[0]
 * truncates toward zero to mode, flags[0] supplies unlimited. Count starts
 * at zero. Nonfinite/out-of-range mode leaves output unchanged. This does
 * not allocate/load the authored texts[0] sound or initialize link targets. */
int rf_event_switch_init(rf_switch_state *state,uint32_t disabled,int32_t limit,
    float mode,uint32_t unlimited);
/* Original 4bc520 on-action. Effects 0=linked update, 1=activation sound,
 * 2=rejection sound. Successful effects see toggled state and old count;
 * count increments afterward with 32-bit wrap. Mode1 forbids disabling,
 * mode2 forbids enabling. Limit comparison is signed; unlimited uses its
 * low byte. Callback must preserve state/lifetime. Off-action is a no-op.
 * Link target lookup, audio ownership and initialization remain caller-owned. */
typedef void (*rf_switch_effect)(void *context,const rf_switch_state *state,uint32_t effect);
int rf_event_switch_on(rf_switch_state *state,rf_switch_effect effect,void *context);
typedef struct rf_trigger_gate {
    uint32_t flags;int32_t activations,limit,deadline;
    uint32_t filter;int32_t attached;uint32_t allowed_count;
    const uint32_t *allowed_handles;
} rf_trigger_gate;
typedef struct rf_trigger_actor_facts {
    uint32_t handle,kind;
    uint32_t test_4895d0,test_48aaf0,entity_present,test_429990;
    uint32_t owner_test_48aaf0,test_4290d0,attached_present;
} rf_trigger_actor_facts;
/* 4c06d0 eligibility with resolved actor/registry predicates. Predicate names
 * identify original helpers; byte-valued results retain low-byte semantics.
 * Facts must describe one stable snapshot, without callback mutation. Original
 * cooldown and signed activation-limit comparison are retained. No contact
 * geometry, registry traversal, firing, or trigger-state mutation. */
int rf_trigger_eligible(const rf_trigger_gate *gate,const rf_trigger_actor_facts *actor,
    int32_t now,uint32_t input,uint32_t *eligible);

/* 4bf620: actor center versus trigger sphere, inclusive boundary. No actor
 * radius or swept contact. Finite coordinates/radius required; signed radius
 * is squared as in the original. Errors preserve contact. */
int rf_trigger_sphere_contact(const float center[3],float radius,
    const float actor_center[3],uint32_t *contact);

/* 4c0a80: ordinary box uses actor_start/end; flag 0x20 tests the forward
 * face with displacement actor_end-actor_center and origin actor_start.
 * Preserves original two-triangle coverage. Finite data/nonnegative sizes;
 * errors preserve contact. No actor lookup, dwell timing or activation. */
int rf_trigger_box_contact(const float center[3],const float matrix[3][3],
    const float size[3],uint32_t flags,const float actor_center[3],
    const float actor_start[3],const float actor_end[3],uint32_t *contact);

typedef struct rf_trigger_contact_timer { float seconds;int32_t deadline; } rf_trigger_contact_timer;
/* 4bfc60 contact-delay stage after resolved eligibility/contact. Accepted is
 * boolean. A positive delay arms then returns waiting even if rounded to 0ms;
 * rejection clears only positive delays. Ready means proceed to key/activation
 * handling, not that an event fired. Errors preserve timer/ready. */
int rf_trigger_contact_delay(rf_trigger_contact_timer *timer,int32_t now,
    uint32_t accepted,uint32_t *ready);

/* Resolve 4c06d0 actor predicates using existing compact entity views and an
 * ordered snapshot of player entity handles. owner_handle is object +30;
 * attached_handle is trigger +304 (requires object type4). Views remain stable.
 * No actor allocation or mutation; errors preserve facts. */
int rf_trigger_actor_resolve(const rf_entity_registry *registry,const rf_entity_view *actor,
    int32_t owner_handle,int32_t attached_handle,const int32_t *players,uint32_t player_count,
    rf_trigger_actor_facts *facts);

typedef struct rf_trigger_volume {
    uint32_t shape;float center[3],radius,matrix[3][3],size[3];
} rf_trigger_volume;
/* Optional caller-owned memo of pure sphere/box contact, not eligibility or
 * dwell state. Zero initialize once. Every geometry input is compared exactly;
 * changed actor poses, translated/rotated volumes, restores and slot reuse all
 * miss without an external invalidation hook. No pointers or gameplay state. */
typedef struct rf_trigger_contact_cache {
    uint32_t valid,flags,contact;
    rf_trigger_volume volume;float pose[3][3];
} rf_trigger_contact_cache;
typedef struct rf_trigger_occupant { uint32_t handle,flags;float position[3]; } rf_trigger_occupant;
typedef void (*rf_trigger_occupant_wake)(void *context,uint32_t handle);
/* 46a1e0 actor scan / 46a280 actor-then-item scan, after source-trigger lookup
 * and hold-open mode/flag gates. NULL volume means missing trigger. Actors
 * with flag4000 are skipped; first overlapping actor returns immediately.
 * Otherwise every overlapping item requests wake in list order. Sphere uses
 * original approximate magnitude and strict radius; box boundaries inclusive.
 * Other shapes follow the original sphere branch. No allocation or mutation
 * of snapshots. Wake effects before a later malformed record are not undone. */
int rf_trigger_occupancy(const rf_trigger_volume *volume,
    const rf_trigger_occupant *actors,uint32_t actor_count,
    const rf_trigger_occupant *items,uint32_t item_count,
    rf_trigger_occupant_wake wake,void *context,uint32_t *occupied);
/* v180 465510 / 4bf970 volume preparation: disk forward/right/up becomes
 * runtime right/up/forward; disk dimensions 1/0/2 become runtime X/Y/Z.
 * No normalization. Finite active fields and nonnegative box sizes required;
 * signed sphere radius preserved. Unused fields zeroed; errors preserve output. */
int rf_trigger_volume_init(const rf_level_trigger *record,rf_trigger_volume *volume);
/* First-pass interaction helper, not original trigger contact semantics.
 * Finds a nearby point inside a volume; caller owns eligibility and occlusion. */
int rf_trigger_reach_point(const rf_trigger_volume *volume,const float origin[3],
    float reach,float point[3],uint32_t *found);
/* SP 4bfc60 eligibility/contact/delay stage, before key and activation gates.
 * Actor pose is +3c, +e4, +f0 in that order. Flag4 skips geometry; unknown
 * shape rejects contact otherwise. Timer/ready are unchanged on errors.
 * Stable caller-resolved facts; does not dispatch or mutate actor/gate. */
int rf_trigger_contact_poll(const rf_trigger_gate *gate,const rf_trigger_actor_facts *actor,
    const rf_trigger_volume *volume,const float pose[3][3],rf_trigger_contact_timer *timer,
    int32_t now,uint32_t input,uint32_t *ready);

typedef struct rf_event_state {
    uint32_t type;float delay;int32_t deadline;
    uint32_t actor,source,flags,mode;
} rf_event_state;
typedef struct rf_unhide_state {
    int32_t deadline;
    uint8_t on,off;
} rf_unhide_state;
typedef struct rf_runtime_event {
    uint32_t object_kind,handle;
    rf_event_state state;
    const rf_level_owned_event *authored;
    rf_level_link_target *links;
    rf_switch_state *switch_state; /* type32 only; shares the owner's allocation */
    uint32_t death_fired,death_time; /* When_Dead one-shot poll, per scene. */
    rf_unhide_state unhide;
    rf_event_cycle cycle; /* Type20: scene-clock-zero initialization; checkpoint separately. */
    rf_event_threshold threshold; /* Types87/88 one-shot monitor; per scene. */
    uint32_t countdown_armed,countdown_fired; /* Type84: threshold crossing per scene. */
    uint32_t retired; /* Storage retained after Remove_Object until scene close. */
    /* Alarm_Siren45: persistent active latch, transient nonnegative audio ID.
     * A completed successful ID stays retained until OFF; it is not a loop. */
    uint32_t siren_active;int32_t siren_voice;
    int32_t shield_deadline; /* Make_Invulnerable24: timed protection ends here; -1 none. */
} rf_runtime_event;
typedef struct rf_campaign_countdown {
    float remaining;
    uint32_t expiry_pending,difficulty; /* Difficulty 0..3; scene owns lifetime. */
} rf_campaign_countdown;
/* Frame simulation, independent of HUD and wall clock. Crossing exactly zero
 * emits expiry once (an intentional correction to original4332d2). */
int rf_campaign_countdown_step(rf_campaign_countdown *countdown,float seconds);
typedef struct rf_runtime_events {
    rf_level_owned_events decoded;
    rf_runtime_event *items;
    rf_object_registry *registry;
    uint32_t count,allocated_bytes;
} rf_runtime_events;
/* Own decoded records and runtime objects, registering in authored order into
 * a caller-owned, initialized registry. Budget includes owners and payloads,
 * excluding registry/allocator overhead. Destination must be empty. Registry
 * must remain alive and registrations must stay owned here until close.
 * Includes initialized persistent Switch state for type32, with no link/audio
 * side effects at allocation time. Other type-specific state remains separate.
 * Source archive may close after success; close removes handles before freeing.
 * Invalid inputs, insufficient budget/capacity preserve output and registry. */
int rf_runtime_events_open(const rf_level *level,rf_object_registry *registry,
    uint32_t budget,rf_runtime_events *result);
void rf_runtime_events_close(rf_runtime_events *events);
/* Same ordered UID resolver contract as rf_runtime_triggers_resolve. */
int rf_runtime_events_resolve(rf_runtime_events *events,
    const rf_level_uid_object *objects,uint32_t object_count,
    const rf_level_uid_key *keys,uint32_t key_count);
/* Type69 only: replace authored link UIDs with first matching navigation
 * indices once after level navigation opens. Missing links stay inert. */
int rf_runtime_events_bind_navigation(rf_runtime_events *events,
    const rf_level_owned_navigation *navigation);
/* action=0 off, 1 on, 2 propagate. Callbacks may mutate state, which must
 * remain alive throughout the call. No registration or event actions supplied.
 * Callback mode is the raw low byte; action selection follows original rules. */
typedef void (*rf_event_callback)(void *context,rf_event_state *state,uint32_t action,
    uint32_t source,uint32_t actor,uint32_t mode);
/* Invalid clock, nonfinite active delay or out-of-range duration returns
 * RF_RANGE before mutation/callbacks. Callback effects cannot be rolled back.
 * Activation normalizes mode to its low byte; disabled events still record
 * source/actor. State fields mirror the common event fields, not object layout. */
int rf_event_activate(rf_event_state *state,int32_t now,uint32_t source,uint32_t actor,
    uint32_t mode,rf_event_callback callback,void *context);
/* Common timer prefix only; type-specific per-frame updates remain external. */
int rf_event_tick(rf_event_state *state,int32_t now,rf_event_callback callback,void *context);
typedef struct rf_event_links {
    uint32_t count;
    const uint32_t *handles;
} rf_event_links;
enum { RF_SWITCH_TRIGGER,RF_SWITCH_CONTROLLER,RF_SWITCH_SOUND,RF_SWITCH_LIGHT,
    RF_SWITCH_EVENT,RF_SWITCH_OBJECT };
typedef struct rf_switch_target {uint32_t token,event_type,renderable;} rf_switch_target;
typedef struct rf_switch_request {
    uint32_t family,token,enabled,source,actor,flags_only;
} rf_switch_request;
typedef int (*rf_switch_lookup)(void *context,uint32_t family,uint32_t link,rf_switch_target *target);
typedef int (*rf_switch_dispatch)(void *context,const rf_switch_request *request);
/* Original4bc340 routing. Lookup returns RF_NOT_FOUND to continue to the next
 * family, RF_OK with a live token, or an error. First four families are
 * exclusive; event and renderable-object effects may both run. Type17 event
 * uses flags_only, including during initialization; other events are skipped
 * when initial's low byte is nonzero. Light accepts disabled0/1 only.
 * Caller owns lookup namespaces and effects. Owners and ordered links must
 * remain alive/stable; callbacks may change switch/common state, which is
 * reread for each effect. Errors stop dispatch without rolling back effects. */
int rf_event_switch_links(const rf_switch_state *state,const rf_event_state *event,
    const rf_event_links *links,uint32_t initial,rf_switch_lookup lookup,
    rf_switch_dispatch dispatch,void *context);
/* Original 4b8b00 ordered propagation. Dispatch receives on=1 only when the
 * incoming mode low byte equals 1; otherwise off with suppress_movers=1.
 * Source/actor are passed unchanged to generic dispatch (which owns target-
 * specific routing). Callback may replace the list/count; both are reread on
 * each iteration. List storage must cover count entries and stay valid while
 * read; the owner must survive callbacks. No target lookup or recursion here. */
typedef void (*rf_event_link_callback)(void *context,uint32_t handle,uint32_t source,
    uint32_t actor,uint32_t on,uint32_t suppress_movers);
int rf_event_links_propagate(rf_event_links *links,uint32_t source,uint32_t actor,
    uint32_t mode,rf_event_link_callback callback,void *context);
/* Single-player 4c0320 resolved-link routing. Kind8 requests controller
 * activation unless suppress_movers low byte is nonzero; kind6 requests event
 * activation; kind5 enables a linked trigger without firing it. Missing/stale/
 * other objects are ignored. Effects are supplied by
 * caller; no activation implementation, multiplayer or entity backlink here.
 * Callback receives kind5/6/8 and registered handle, preserving authored order.
 * Registry and list ownership must survive callbacks; list/count are reread. */
typedef int (*rf_trigger_link_effect)(void *context,uint32_t kind,uint32_t handle,
    uint32_t source,uint32_t actor);
int rf_trigger_links_dispatch(const rf_object_registry *registry,rf_event_links *links,
    uint32_t source,uint32_t actor,uint32_t suppress_movers,rf_trigger_link_effect effect,void *context);
/* Set_Gravity (type 44), authored values[0] -> runtime +2b8. Invoke for
 * common callback action 0/1; propagation action 2 is handled by the caller.
 * On applies 4bcc00, off preserves gravity. No event registration or links. */
int rf_event_gravity_action(rf_physics_gravity *gravity,float value,uint32_t action);
typedef struct rf_event_damage_state {
    rf_event_links links;int32_t rate;uint32_t kind,actor;float frame_seconds;
} rf_event_damage_state;
typedef struct rf_event_damage_target {
    uint32_t present,entity_handle,exclude_a,exclude_b,feedback,feedback_handle;
} rf_event_damage_target;
typedef struct rf_event_damage_request {
    uint32_t target;float amount;uint32_t source,other,kind,flags,owner,enabled;
} rf_event_damage_request;
typedef struct rf_event_damage_backend {
    /* stage0=object presence,1=actor entity/exclusions,2=post-damage feedback.
     * Exclusions use low byte exactly1; feedback uses low byte nonzero. */
    int (*lookup)(void *context,uint32_t handle,uint32_t stage,rf_event_damage_target *target);
    void (*damage)(void *context,const rf_event_damage_request *request);
    void (*feedback)(void *context,uint32_t handle,float first,float second);
    void *context;
} rf_event_damage_backend;
/* Original4bb4d0 request dispatch and type17 off no-op. Backend and event/link
 * storage must remain stable through callbacks; target facts refresh at each
 * lookup. Missing actor entity/post-damage object is RF_NOT_FOUND (unverified
 * original lifetime path). Effects already dispatched are not rolled back.
 * Does not apply health changes, schedule repeats or register world actors. */
int rf_event_continuous_damage_action(const rf_event_damage_state *state,uint32_t action,
    const rf_event_damage_backend *backend);

typedef struct rf_event_explode_state {
    uint32_t geometry_flag,room;
    float position[3];int32_t effect;
    float scale,secondary;
} rf_event_explode_state;
typedef struct rf_event_explode_request {
    uint32_t geometry;int32_t effect;uint32_t room;
    float position[3],direction[3],scale,secondary;
} rf_event_explode_request;
/* Request only: geometry means 467020(scale,-1,room,pos,unit_x,0,1);
 * otherwise 436490(effect,room,0,pos,scale,secondary,0). The callback may
 * mutate state, which is reread before the second request, but must retain it.
 * Request storage lives only through the callback. No effects or lookup here. */
typedef void (*rf_event_explode_callback)(void *context,const rf_event_explode_request *request);
int rf_event_explode_action(rf_event_explode_state *state,uint32_t action,
    rf_event_explode_callback callback,void *context);

typedef struct rf_auto_trigger_state {
    uint32_t flags,count;
    int32_t deadline,cooldown_ms;
    uint32_t activation_time_bits,handle;
} rf_auto_trigger_state;
typedef struct rf_trigger_activation {
    rf_auto_trigger_state state;int32_t limit;uint32_t object_flags;
} rf_trigger_activation;
typedef struct rf_runtime_trigger {
    uint32_t object_kind,handle;
    union {rf_auto_trigger_state state;rf_trigger_activation activation;};
    rf_trigger_volume volume;rf_trigger_contact_timer contact_timer;
    const rf_level_owned_trigger *authored;
    rf_level_link_target *links;
} rf_runtime_trigger;
/* Session checkpoint policy: pause cooldown/contact deadlines while away.
 * Rebuild runtime handles/volume/links normally; preserve activation state only. */
int rf_runtime_trigger_save(const rf_runtime_trigger *,int32_t now,rf_campaign_trigger_state *);
int rf_runtime_trigger_restore(rf_runtime_trigger *,int32_t now,const rf_campaign_trigger_state *);
/* Borrowed Switch resources. Lookup consumes resolved link values, including
 * retained auxiliary UIDs. Trigger/event tokens must be registry handles;
 * those effects run internally. Other effects and sound remain caller-owned.
 * sound effect1=activation,2=rejection and observes pre-increment state.
 * Attach after opening the trigger owner. All callbacks and context must
 * survive dispatch; no owner destruction. Link initialization is separate. */
typedef struct rf_runtime_switch_backend {
    rf_switch_lookup lookup;rf_switch_dispatch dispatch;
    int (*sound)(void *context,const rf_runtime_event *event,uint32_t effect,int32_t now);
    void *context;
} rf_runtime_switch_backend;
/* Borrowed Continuous_Damage services. The caller updates frame_seconds to
 * the current simulation step before activation/tick. Callbacks and resolved
 * event links stay alive and unchanged during dispatch; no automatic repeats. */
typedef struct rf_runtime_damage_backend {
    rf_event_damage_backend effects;
    float frame_seconds;
} rf_runtime_damage_backend;
/* Deferred port-owned handoff: first accepted exit wins until the platform
 * consumes/resets it after scene teardown. No archive I/O during dispatch. */
typedef struct rf_level_transition_request {
    uint32_t pending,uid,source,actor;char level[64],entrance[256];uint32_t words[2],flags[2];
    char anchor[256];float anchor_position[3];
} rf_level_transition_request;
int rf_level_transition_enqueue(rf_level_transition_request *,const rf_level_event *,uint32_t source,uint32_t actor);
/* Arrival translation from matching named event anchors (original4bd740).
 * The marker's outbound target and action type do not govern arrival lookup.
 * Ambiguity/malformed coordinates fail without changing offset. Missing names return NOT_FOUND.
 * No placement, rotation or geometry clearance is implied by this lookup. */
int rf_level_transition_offset(const rf_level_transition_request *,const rf_level *,float offset[3]);
/* Translate a departing entity-origin pose into destination spawn coordinates.
 * When authored flags[0]'s low byte is nonzero, retain the destination player
 * start position and facing instead (original4bbc01/435e0a). Otherwise facing
 * is retained. No body clearance, room lookup or rotation between levels;
 * those remain caller responsibilities. Failure preserves the level spawn. */
int rf_level_transition_place(const rf_level_transition_request *,rf_level *,
    const float position[3],const float orientation[9]);

typedef struct rf_runtime_triggers {
    rf_level_owned_triggers decoded;
    rf_runtime_trigger *items;
    rf_object_registry *registry;
    uint32_t count,allocated_bytes;
    /* Original local-player flags +10: boarding and attempted-exit one-shot
     * pulses. The scene produces them before the ordered event tick. */
    uint32_t vehicle_pulses,vehicle_player_present;
    /* Never_Leave_Vehicle80 changes only ordinary player-use exit admission. */
    int (*set_vehicle_exit_lock)(void *,uint32_t handle,uint32_t locked);
    void *vehicle_exit_lock_context;
    const rf_runtime_switch_backend *switch_backend;
    const rf_runtime_damage_backend *damage_backend;
    /* Borrowed Set_Friendliness service; RF_NOT_FOUND skips unsupported objects. */
    int (*set_friendliness)(void *context,uint32_t handle,uint32_t value);
    void *friendliness_context;
    /* Heal/Armor: signed amount; UINT32_MAX selects the explicit player option. */
    int (*adjust_vitals)(void *,uint32_t,int32_t,uint32_t);
    void *vitals_context;
    int (*give_item)(void *,const char *name);
    void *give_item_context;
    int (*strip_weapons)(void *);
    void *strip_weapons_context;
    /* Holster_Weapon64 ON-only linked entity state; OFF has no inverse.
     * NOT_FOUND skips unsupported owners; inventory remains unchanged. */
    int (*holster_npc_weapon)(void *context,uint32_t handle);
    void *holster_weapon_context;
    int (*load_level)(void *context,const rf_level_event *,uint32_t source,uint32_t actor);
    void *load_level_context;
    rf_campaign_goals *goals; /* Borrowed campaign owner; survives scene teardown. */
    rf_campaign_countdown *countdown; /* Borrowed across campaign sections. */
    const char *countdown_level; /* Borrowed current level name. */
    /* When_Dead object query by authored UID. Unknown objects return NOT_FOUND
     * and defer the watcher; missing known actors report present=alive=0. */
    int (*death_query)(void *context,uint32_t uid,uint32_t *present,uint32_t *alive);
    void *death_context;
    /* Borrowed controller activation; on links only, no owner destruction. */
    int (*activate_mover)(void *context,uint32_t handle,uint32_t source,uint32_t actor,int32_t now);
    void *mover_context;
    /* Reverse_Mover89: authored low byte selects the active direction to flip. */
    int (*reverse_mover)(void *context,uint32_t handle,uint32_t authored_direction);
    void *reverse_mover_context;
    /* Mover_Pause72 toggles bit 0x80; ordinary OFF links stop linked movers. */
    int (*pause_mover)(void *context,uint32_t handle,uint32_t paused);
    void *pause_mover_context;
    int (*stop_mover)(void *context,uint32_t handle);
    void *stop_mover_context;
    /* Detach58 ON removes a registered child from its moving-group parent. */
    int (*detach_object)(void *context,uint32_t handle);
    void *detach_context;
    int (*move_npc)(void *context,uint32_t handle,const rf_level_event *event,uint32_t on);
    void *move_context;
    int (*play_animation)(void *,uint32_t,const rf_level_event *);
    void *animation_context;
    /* Cutscene55 requests scene-owned camera/timeline playback on ON only. */
    int (*start_cutscene)(void *,const rf_level_event *,int32_t now);
    void *cutscene_context;
    /* Attack38: authored attacker UID plus ordered resolved target links. */
    int (*attack_npc)(void *context,const rf_level_event *event,const rf_level_link_target *links,uint32_t on);
    void *attack_context;
    /* Shoot_At8 assigns linked NPCs an authored fixed world-space fire point. */
    int (*shoot_at)(void *context,const rf_level_event *event,const rf_level_link_target *links,uint32_t on);
    void *shoot_at_context;
    /* Shoot_Once9: linked actor fires one shot with its authored primary (0)
     * or secondary (1) weapon; scene may decline unsupported weapon families. */
    int (*shoot_once)(void *context,uint32_t handle,uint32_t mode,uint32_t event_uid);
    void *shoot_once_context;
    /* Fire_Weapon_No_Anim79 requests a single linked actor primary shot while
     * suppressing only its firing animation. */
    int (*fire_no_animation)(void *context,uint32_t handle,uint32_t event_uid);
    void *fire_no_animation_context;
    /* Alarm46: linked NPC wake requests plus one shared timed siren. */
    int (*alarm)(void *,const rf_level_event *,const rf_level_link_target *,int32_t,uint32_t);
    void *alarm_context;
    /* First-pass visibility service. NOT_FOUND skips unsupported targets. */
    int (*set_visible)(void *context,uint32_t handle,uint32_t visible);
    void *visibility_context;
    /* 4bcdf0: may a linked target appear now? 0 keeps the UnHide request
     * pending for its next 500 ms retry. Optional; absent admits everything. */
    uint32_t (*unhide_admits)(void *context,uint32_t handle);
    int (*set_invulnerable)(void *context,uint32_t handle,uint32_t enabled);
    void *invulnerability_context;
    /* Borrowed deletion service for non-event objects; owns their lifetime or
     * retirement policy, including any registry removal. */
    int (*remove_object)(void *context,uint32_t handle);
    void *removal_context;
    /* Remove_Object2 may name a placed item with no registry handle. */
    int (*remove_item)(void *context,uint32_t authored_uid);
    void *removal_item_context;
    int (*slay_object)(void *context,uint32_t handle,uint32_t source,int32_t now);
    const char *slay_action; /* Death animation named by the firing Slay_Object1; borrowed for the call. */
    void *slay_context;
    /* Play_Sound0 service; on/off owns a voice keyed by authored event UID. */
    int (*play_sound)(void *,const rf_level_event *,int32_t,uint32_t);
    void *sound_context;
    /* Music_Start/Stop share one nonspatial streamed music owner. */
    int (*music)(void *,const rf_level_event *,int32_t,uint32_t);
    void *music_context;
    /* Enable_Navpoint69 receives a post-load navigation index, not a registry handle. */
    int (*navpoint)(void *,uint32_t index,uint32_t on);
    void *navpoint_context;
    /* Bolt_State43 uses authored bolt-emitter UIDs, not registry handles. */
    int (*bolt_state)(void *,const uint32_t *uids,uint32_t count,uint32_t on);
    void *bolt_context;
    /* Monitor_State49 configures linked screens and adds linked cameras on ON. */
    int (*monitor_state)(void *,const rf_level_event *,const uint32_t *uids,uint32_t count);
    void *monitor_context;
    /* Force_Monitor_Update60 invalidates the linked screens on ON. */
    int (*monitor_force)(void *,const uint32_t *uids,uint32_t count);
    /* Skybox_State59: ON updates authored axis/rate, OFF has no inverse. */
    int (*skybox_state)(void *,const rf_level_event *,int32_t);
    void *skybox_context;
    /* Fog_State57: ON brings the level's fog back, OFF takes it away. */
    void (*fog_state)(void *,uint32_t on);
    void *fog_context;
    /* Shake_Player18: local camera, authored percent strength and duration. */
    int (*shake_player)(void *,const rf_level_event *,int32_t);
    void *shake_context;
    /* Black_Out_Player; the scene owns the timed visual state. */
    int (*black_out_player)(void *,const rf_level_event *,int32_t,uint32_t);
    void *blackout_context;
    /* Endgame71: named failure after a fade, or immediate call_credits. */
    int (*endgame)(void *,const rf_level_event *,int32_t);
    void *endgame_context;
    /* Defuse_Nuke86 opens the campaign's modal final puzzle on ON. */
    int (*defuse_nuke)(void *,const rf_level_event *,int32_t);
    void *defuse_context;
    /* Clear_Endgame_If_Killed67 clears on activation and restores on deactivation. */
    int (*clear_endgame_if_killed)(void *,uint32_t handle,uint32_t clear);
    void *clear_endgame_context;
    /* Explode10 world service; authored clip/scale values, never rocket defaults. */
    int (*explode)(void *,const rf_level_event *,int32_t,uint32_t);
    void *explode_context;
    /* Play_Vclip70: ON-only authored presentation; ordinary links still run. */
    int (*play_vclip)(void *,const rf_level_event *,int32_t);
    void *vclip_context;
    /* Look_At7: ordered linked actors receive an on/off gaze target. */
    int (*look_at)(void *,const rf_level_event *,const rf_level_link_target *,uint32_t);
    void *look_at_context;
    /* Borrowed message presentation service; links identify speakers, not actions. */
    int (*show_message)(void *context,const rf_level_event *event,int32_t now,uint32_t on);
    void *message_context;
    /* Teleport_Player63 on-action; authored disk orientation remains explicit.
     * RF_NOT_FOUND skips unavailable player/vehicle owners. */
    int (*teleport_player)(void *context,const rf_level_event *event);
    void *teleport_context;
    /* Live entity health(0)/armor(1); NOT_FOUND skips unavailable handles. */
    int (*query_vitals)(void *,uint32_t handle,uint32_t armor,float *value);
    void *query_vitals_context;
    /* Event76 actor814 bit20 toggle; no armor refill or generic invulnerability. */
    int (*set_nano_shield)(void *,uint32_t handle,uint32_t enabled);
    void *nano_shield_context;
    /* Type34 receives translated runtime action, not the authored enum. */
    int (*set_ai_mode)(void *,uint32_t handle,int32_t action,int32_t now);
    void *ai_mode_context;
    /* Go_Undercover47 has no linked actor targets; ON chooses the authored
     * player form and OFF restores the normal form. */
    int (*set_player_form)(void *,uint32_t variant,uint32_t enabled,int32_t now);
    void *player_form_context;
    /* Non-consuming object7c read for When_Hit; clear signals after all observers. */
    int (*query_hit_flags)(void *,uint32_t handle,uint32_t *flags);
    void *hit_flags_context;
    /* Teleport4 ON: ordered generation-valid links; backend admits NPC owners.
     * Authored disk orientation is unchanged; NOT_FOUND skips other owners.
     * Complete relocation/reset before common downstream event propagation. */
    int (*teleport_npc)(void *context,uint32_t handle,const rf_level_event *event);
    void *npc_teleport_context;
    /* Drop_Weapon81 / Ignite_Entity82: ON-only linked entity effects.
     * NOT_FOUND skips unsupported owners; ordinary propagation follows. */
    int (*drop_npc_weapon)(void *context,uint32_t handle);
    void *drop_weapon_context;
    int (*ignite_npc)(void *context,uint32_t handle);
    void *ignite_context;
    /* Item_Pickup_State54: ordered authored item UIDs, including unregistered
     * placed items. ON enables collection (original item2bc bit0 clear); OFF
     * disables it (bit0 set). NOT_FOUND skips non-item/retired UIDs. The scene
     * owns item state; normal event propagation follows the item changes. */
    int (*set_item_pickup_state)(void *context,uint32_t uid,uint32_t enabled);
    void *pickup_state_context;
    /* Turn_Off_Physics62: ON requests enabled0, OFF enabled1. Ordered live
     * object handles; backend owns physics sleep/wake and vehicle detach.
     * NOT_FOUND skips unsupported owners; common propagation follows. */
    int (*set_physics_enabled)(void *context,uint32_t handle,uint32_t enabled);
    void *physics_state_context;
    /* Headlamp_State53 ON/OFF, original4b92e0/4ba0e0. Scene owns entity810
     * bit4000, marked glare children and linked-entity parent traversal. */
    int (*set_headlamp)(void *context,uint32_t handle,uint32_t enabled);
    void *headlamp_context;
    /* Historical Make_Fly26 name: original4b9540 calls428030(entity,0),
     * the existing slow/standing transition. ON only; no flight is implied. */
    int (*set_actor_slow)(void *context,uint32_t handle);
    void *actor_slow_context;
    /* Alarm_Siren45: start/stop sample28 at this event, without NPC effects.
     * The service updates the transient voice ID; audio failure leaves -1. */
    int (*alarm_siren)(void *,const rf_level_event *,int32_t *voice,uint32_t on);
    void *alarm_siren_context;
    /* ON of Set_Light_State31, Holster_Player_Weapon65 and
     * Modify_Rotating_Mover66; they do nothing when turned off. */
    int (*scene_action)(void *context,const rf_runtime_event *event);
    void *scene_action_context;
} rf_runtime_triggers;
/* Declare authored goals before any startup trigger runs. */
int rf_runtime_goals_initialize(const rf_runtime_events *events,rf_campaign_goals *goals);
/* Same ownership/budget/registry contract as rf_runtime_events_open. Retains
 * raw ordered UID links plus initially unresolved runtime targets. */
int rf_runtime_triggers_open(const rf_level *level,rf_object_registry *registry,
    uint32_t budget,int32_t now,rf_runtime_triggers *result);
void rf_runtime_triggers_close(rf_runtime_triggers *triggers);
/* Apply one registered Switch's initial linked state (original4bc330 ->
 * 4bc340(initial=1)). Requires live resolved links and lookup/dispatch backend;
 * no sound callback required. Does not toggle/count/schedule this Switch or
 * activate ordinary linked events. Caller owns ordering in the larger level
 * initialization lifecycle; repeated calls reapply effects. No rollback. */
int rf_runtime_switch_initialize(rf_runtime_triggers *triggers,uint32_t handle);
/* Rebuild targets from retained UIDs using original object-first/key-fallback
 * resolution. Views must follow original lookup order and stay stable during
 * the call. Missing targets retain the UID with kind 0. No dispatch, entity
 * backlinks or registry insertion. Resolver views must not alias owner data. */
int rf_runtime_triggers_resolve(rf_runtime_triggers *triggers,
    const rf_level_uid_object *objects,uint32_t object_count,
    const rf_level_uid_key *keys,uint32_t key_count);
struct rf_level_trigger;
/* v180 loader flags/timing and 4bf970 initial bookkeeping. Borrowed authored
 * record; handle comes from registration. No registration or shape creation.
 * Positive cooldowns above one timer period are defensively rejected. */
int rf_auto_trigger_init(rf_auto_trigger_state *state,const struct rf_level_trigger *record,
    uint32_t handle,int32_t now);
typedef void (*rf_auto_trigger_callback)(void *context,const rf_auto_trigger_state *state,
    uint32_t actor,uint32_t suppress_movers);
/* Single-player 4c01b0/4c0220 auto activation. Caller supplies global/script
 * eligibility, owns registration/ordered links, and invokes in trigger-list
 * order at level startup. Auto bit 8 required; disabled bit 16 rejects.
 * Existing cooldown, fired bit 64 and activation limit do not gate the sweep.
 * Dispatch sees old state; count/timer/time/flag updates follow it. Callback
 * may change flags (enable/disable), but must not change other fields or release
 * this state. No allocation or link effects here.
 * Invalid input preserves state and does not dispatch. clock_bits is the raw
 * float game-clock representation, independent of timer milliseconds. */
int rf_auto_trigger_fire(rf_auto_trigger_state *state,int32_t now,uint32_t clock_bits,
    int eligible,rf_auto_trigger_callback callback,void *context);
typedef void (*rf_trigger_activation_callback)(void *context,rf_trigger_activation *trigger,
    uint32_t actor,uint32_t suppress_movers);
/* SP 4c0220 bookkeeping around linked dispatch. blocked is resolved global /
 * player-field gating. Dispatch runs first, then count++, limit mark (+7c bit2),
 * positive cooldown, clock bits and fired bit64. No eligibility/contact checks.
 * Callback may mutate flags/count/limit/object_flags, but must preserve all
 * other fields and object lifetime. Caller supplies stable clock values.
 * Invalid inputs preserve state and do not dispatch; fired is boolean. */
int rf_trigger_fire_sp(rf_trigger_activation *trigger,int32_t now,uint32_t clock_bits,
    uint32_t blocked,uint32_t actor,uint32_t suppress_movers,
    rf_trigger_activation_callback callback,void *context,uint32_t *fired);

typedef struct rf_startup_events_report {
    uint32_t triggers,events,gravity_actions,unsupported_actions,unresolved_targets;
    uint32_t other_targets,script_gates,pending_links,delayed_events;
} rf_startup_events_report;
typedef struct rf_trigger_contact_filter {
    uint32_t kind;int32_t attached;uint32_t allowed_count;const uint32_t *allowed_handles;
} rf_trigger_contact_filter;
/* Prepare actor filters0..4 from the authored selector and current resolved
 * link values. Filter2 borrows at most one matching word: eligibility asks only
 * membership of this actor. Rebuild for each actor; keep links stable through
 * contact. Caller resolves attached_handle and other actor/key/script gates.
 * Filter5 uses a separate point-event path and returns RF_NOT_FOUND. */
int rf_trigger_contact_filter_authored(const rf_runtime_trigger *trigger,
    uint32_t actor_handle,int32_t attached_handle,rf_trigger_contact_filter *result);
/* Poll an owned trigger's current volume, activation state and persistent
 * contact timer. Filter handles and actor facts must describe one resolved
 * snapshot in the same namespace. No automatic dispatch or key-gate bypass. */
int rf_runtime_trigger_contact(rf_runtime_triggers *triggers,uint32_t handle,
    const rf_trigger_actor_facts *actor,const float pose[3][3],
    const rf_trigger_contact_filter *filter,int32_t now,uint32_t input,uint32_t *ready);
/* Identical registry, gate, ordering and timer behavior, with optional exact
 * geometry reuse. NULL cache follows the ordinary uncached path. */
int rf_runtime_trigger_contact_cached(rf_runtime_triggers *triggers,uint32_t handle,
    const rf_trigger_actor_facts *actor,const float pose[3][3],
    const rf_trigger_contact_filter *filter,int32_t now,uint32_t input,uint32_t *ready,
    rf_trigger_contact_cache *cache);
/* Fused authored-filter preparation and cached contact for one stable actor
 * visit. The filter comes from filter_source; its handle is still resolved
 * through the registry before touching the target volume/state/timer. Live
 * eligibility and dwell run on every visit, including rejected contacts.
 * No callbacks, allocations, retained filter state or new save state. */
int rf_runtime_trigger_contact_authored_cached(rf_runtime_triggers *triggers,
    const rf_runtime_trigger *filter_source,const rf_trigger_actor_facts *actor,
    const float pose[3][3],int32_t attached,int32_t now,uint32_t input,uint32_t *ready,
    rf_trigger_contact_cache *cache);
/* Explicit runtime activation after caller-resolved contact/key/player gates.
 * Uses the shared registry/link dispatcher and SP bookkeeping on the owned
 * trigger. The same supported action families as startup are available;
 * reports expose unsupported/unresolved effects. No actor polling here.
 * Effects already dispatched are not rolled back on a later dispatch error. */
int rf_runtime_trigger_fire(rf_runtime_triggers *triggers,uint32_t handle,
    uint32_t actor,int32_t now,uint32_t clock_bits,uint32_t blocked,uint32_t suppress_movers,
    rf_physics_gravity *gravity,rf_level_particles *particles,
    rf_physics_force_collection *forces,rf_startup_events_report *report,uint32_t *fired);
/* Activation with caller-owned event/controller backends. Resolved links retain
 * authored order; only registry types6 and8 dispatch (type8 respects low-byte
 * suppress_movers). Unresolved/stale links and other types are skipped as in
 * 4c0320. Contact/key/player gates remain caller-owned. No allocation.
 * Owners remain stable through callbacks; state bookkeeping follows effects.
 * A backend error stops subsequent effects but does not roll back bookkeeping
 * or prior effects; fired may therefore be1 alongside an error. */
int rf_runtime_trigger_fire_links(rf_runtime_triggers *triggers,uint32_t handle,
    uint32_t actor,int32_t now,uint32_t clock_bits,uint32_t blocked,uint32_t suppress_movers,
    rf_trigger_link_effect effect,void *context,uint32_t *fired);
/* Activate one registered event through the supported runtime action backend.
 * Unsupported actions and delayed work remain visible in report/state. */
int rf_runtime_event_fire(rf_runtime_triggers *triggers,uint32_t handle,
    uint32_t source,uint32_t actor,int32_t now,rf_physics_gravity *gravity,
    rf_level_particles *particles, rf_physics_force_collection *forces,rf_startup_events_report *report);
/* Partial single-player startup dispatcher: follows resolved trigger links,
 * activates common event state and implements Set_Gravity. Other actions,
 * event targets recurse in order and trigger targets toggle disabled bit 16.
 * Non-event/trigger targets and nonempty script eligibility remain unsupported.
 * Other event actions remain pending; rf_runtime_events_tick updates the
 * verified common-tick types. An optional owned particle runtime enables
 * Particle_State actions using authored UID links. An optional force owner
 * enables Push_Region_State through the same authored UID namespace. Immediate recursion
 * above 64 events fails RF_RANGE defensively; effects are not rolled back.
 * No full campaign completion claim.
 * Owners share one registry and stay alive throughout; clocks are caller-owned.
 * Dispatch may mutate state before an error; effects are not rolled back. */
int rf_runtime_startup_events(rf_runtime_triggers *triggers,rf_physics_gravity *gravity,
    int32_t now,uint32_t clock_bits,rf_level_particles *particles, rf_physics_force_collection *forces,rf_startup_events_report *report);
/* Ordered delayed update for verified common-tick types Invert/Set_Gravity/Delay/Particle_State/Push_Region_State.
 * A NULL particle/force owner leaves its corresponding state events pending.
 * A complete attached Switch backend enables delayed type32 actions.
 * A complete attached damage backend enables delayed type17 actions with the
 * current frame_seconds; missing services leave the deadline pending.
 * Other scheduled types remain pending and are counted, not cleared. Reports
 * describe this call only. Owners share a live registry; no removal/reordering
 * during callbacks. Recursive dispatch has the same limit as startup. */
int rf_runtime_events_tick(rf_runtime_events *events,rf_runtime_triggers *triggers,
    rf_physics_gravity *gravity,int32_t now,rf_level_particles *particles, rf_physics_force_collection *forces,rf_startup_events_report *report,
    uint32_t *unsupported_pending);

/* Callback resolves each handle at visitation time and applies visibility.
 * Return zero only for an existing target denied unhide eligibility; missing
 * targets count as processed. Hide ignores the return value. Links/state must
 * remain alive and links must remain unchanged during the call. */
typedef int (*rf_unhide_target_callback)(void *context,uint32_t handle,int unhide);
int rf_unhide_init(rf_unhide_state *state,int32_t now);
int rf_unhide_request(rf_unhide_state *state,int unhide);
/* Original 4bcdf0 scheduling, with target eligibility/effects supplied by caller.
 * This replaces the common tick for type 50; it does not execute that prefix. */
int rf_unhide_tick(rf_unhide_state *state,int32_t now,const uint32_t *links,
    uint32_t count,rf_unhide_target_callback callback,void *context);
#endif
