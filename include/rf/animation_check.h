#ifndef RF_ANIMATION_CHECK_H
#define RF_ANIMATION_CHECK_H
#include "rf/vpp.h"
#include "rf/preview.h"
#include "rf/model.h"
#include "rf/entity_assets.h"
#include "rf/physics.h"
/* Shared PC/Xbox diagnostic, not a game loop. Output: status, bones, frames,
 * pose hash, playback/controller/reference hash, cache hash, eye hash,
 * temporary bone payload bytes. Uses scripted logical requests and overrides.
 * All entry points own a fixed 27 KiB bone/pose heap workspace; the legacy
 * fixture also owns a 496-byte motion descriptor cache. Campaign player streams
 * optionally retain at most 128 KiB of active clip payloads and a small private
 * descriptor owner, falling back to archive reads when unavailable. All are
 * freed on every exit; preview budget controls mesh storage, not total memory. */
int rf_animation_check(const char *meshes_path, const char *motions_path, uint32_t out[8]);
/* Inspection fixture: one scripted pose through recovered render/triangle stages.
 * Fixed close camera, raw model material indices; caller resolves texture slots.
 * Zero-initialize mesh; caller closes it. Not a world renderer or playback loop. */
int rf_animation_preview(const char *meshes_path,const char *motions_path,uint32_t frame,
    rf_preview_mesh *mesh,uint32_t budget);
/* Stream all 64 scripted frames through one reusable mesh allocation. The sink
 * consumes each borrowed mesh synchronously and may remap its material slots.
 * A nonzero sink status stops playback and releases producer resources. */
typedef int (*rf_animation_frame_sink)(void *context,uint32_t frame,rf_preview_mesh *mesh);
int rf_animation_stream(const char *meshes_path,const char *motions_path,uint32_t budget,
    rf_animation_frame_sink sink,void *context);
/* Published after the first pose evaluation, borrowed during frame callbacks.
 * Producer clears publication before releasing any referenced storage. */
typedef struct rf_animation_model_view {
    const rf_model_file *model;const rf_model_bone *bones;uint32_t bone_count;
    const float (*matrices)[12];const rf_motion_playback_state *playback;
} rf_animation_model_view;
typedef struct rf_animation_placement {
    const rf_animation_model_view **published_model; /* Empty on entry; cleared on return. */
    const char *model_name; /* Borrowed compiled mesh name; NULL keeps the miner diagnostic default. */
    uint32_t *model_bone_count; /* Optional owner telemetry, set after the selected skeleton is decoded. */
    const uint32_t *player_form; /* Optional [active,variant] live form request. */
    uint32_t *player_model_state; /* Optional [class,compiled bytes,bones,swaps] publication. */
    const rf_entity_state_set *form_states[3]; /* Borrowed miner/suit/scientist motion sets. */
    const rf_entity_physics_config *form_configs[3]; /* Borrowed class physics metadata. */
    uint32_t *player_eye_flags,*player_movement_flags,*player_material;
    rf_model_projection world_view;
    float position[3],orientation[9];
    rf_model_clip_planes planes;
    rf_model_clip_projection clip_projection;
    const rf_entity_physics_config *physics_config;
    rf_physics_body *physics_body; /* Open body's pose drives rendering each frame. */
    uint32_t suppress_mesh; /* Fixed for this call: retain pose/physics/callbacks; omit mesh/render allocations. Sink receives an empty mesh with NULL vertices. */
    uint32_t campaign_player; /* Opt-in player fixture: sample neutral class pose independently of player playback. Not full actor ownership. */
    rf_physics_stance_cache *stance_cache; /* Optional cache from diagnostic initial pose. */
    int32_t *initial_eye_tag; /* Actual model attachment index. */
    float *initial_eye_offsets; /* Optional six floats: standing/crouching model-space eye, with class axis flags. Requires stance_cache. */
    uint32_t frame_count; /* Stream length; zero preserves the 64-frame diagnostic default. */
    uint32_t animation_timing_wrap; /* Nonzero uses a bounded timing ring indexed by absolute frame modulo capacity. */
    uint32_t animation_timing_capacity; /* Zero means legacy 64 records when timing is supplied. */
    float step_seconds; /* Zero keeps standalone 1/30 step; configured actors share physics time after initialization. */
    int (*begin_frame)(void *context,uint32_t frame); /* RF_NOT_FOUND: clean stop before frame. */
    void *frame_context;
    const uint32_t *crouch_request; /* Optional live eligibility; otherwise scripted. */
    int (*prepare_view)(void *context,uint32_t frame,const rf_motion_controller *controller,rf_model_projection *view);
    void *view_context;
    const uint32_t *stance_flags;
    /* Apply original selector physics effect before controller advancement.
     * Eligibility remains scripted in this diagnostic. Called once per frame. */
    int (*stance_effect)(void *context,uint32_t frame,const rf_motion_stance_decision *decision,
        const rf_motion_controller *controller);
    void *stance_context;
    int (*player_stance)(void *context,uint32_t frame,rf_motion_controller *controller,const int32_t motions[23]);
    /* Optional movement selector after stance effects, when stance is unhandled. */
    int (*movement_select)(void *context,uint32_t frame,rf_motion_controller *controller,const int32_t motions[23]);
    uint32_t (*animation_timing)[3]; /* Per-frame delta, resulting phase and generation; caller supplies capacity. */
    uint32_t *initial_animation; /* Seed phase/generation, first controller and active slot (12 words). */
    uint32_t *physics_diagnostic; /* Eight words; optional integrated fixture. */
    const uint32_t *diagnostic_checksums; /* NULL/enabled preserves full diagnostics; zero omits hashes and hash-only pose/vertex probes. Borrowed for this call. */
    /* Two-player split screen: called with enter 1 after the primary player's
     * prepare_view each frame; a positive return makes the second human live
     * (the owner exchanges player state), and the driver runs that human's
     * stance, movement, playback, pose and prepare_view with its own playback
     * state, controller and resources on the shared model, then calls enter 0.
     * NULL or zero: one player. Campaign players with authored states only. */
    int (*secondary_select)(void *context,uint32_t frame,uint32_t enter);
    void *secondary_context;
    /* Optional: the second human's pose after its first pass; cleared on return. */
    const rf_animation_model_view **secondary_model;
} rf_animation_placement;
/* Placed streams honor frame_count (zero defaults to 64) without restarting
 * controller, playback or cache state. Fixed authored fixture requests repeat
 * every 64 frames unless a movement callback supplies them.
 * World/entity inputs are read each frame, allowing the owner to update them
 * synchronously in its sink. Viewport settings must agree between the two
 * projection descriptions. Empty visible meshes are valid. Lighting remains
 * the diagnostic ambient fixture; this does not load/spawn a level entity. */
int rf_animation_stream_placed(const char *meshes_path,const char *motions_path,uint32_t budget,
    const rf_animation_placement *placement,rf_animation_frame_sink sink,void *context);
/* Authored miner state-set inspection: stand, walk, crouch, stand requested at
 * frames 0/16/32/48 through the recovered controller. All registered state
 * handles come from the supplied set; scheduling remains diagnostic. No actions
 * or footstep markers. Caller keeps the immutable set and its archive alive. */
int rf_animation_stream_states(const char *meshes_path,const char *motions_path,uint32_t budget,
    const rf_animation_placement *placement,const rf_entity_state_set *states,
    rf_animation_frame_sink sink,void *context);
/* Diagnostic world-camera adapter: raw level spawn, 640x480 / 90-degree
 * horizontal FOV matching rf_preview_build. Uses authored entity transform.
 * Not the recovered gameplay eye. The placed diagnostic explicitly classifies
 * its 0.1 near plane before passing triangles to the recovered clipper. */
int rf_animation_placement_from_level(const rf_level *level,const rf_level_entity *entity,
    rf_animation_placement *placement);
/* One scripted miner frame at supplied placement; fully culled output is valid.
 * Same ownership/budget as preview. Caller must bind miner.v3c geometry. */
int rf_animation_preview_placed(const char *meshes_path,const char *motions_path,
    const rf_animation_placement *placement,uint32_t frame,rf_preview_mesh *mesh,uint32_t budget);
#endif
