#ifndef RF_VISIBILITY_H
#define RF_VISIBILITY_H
#include "rf/vpp.h"
#include "rf/effect.h"
#include "rf/geometry.h"
#include "rf/collision.h"
typedef struct rf_light_dirty_face {
    float minimum[3],maximum[3];uint32_t flags;int32_t property_34,lighting_index;
} rf_light_dirty_face;
typedef int (*rf_light_bounds_test)(void *,const float minimum[3],const float maximum[3],uint32_t *hit);
/*4d86d0 accepted-node/solid face pass, in supplied linked-list order.
 * mode0 ORs face flag40000 without a per-face bounds test. Other modes use
 * the low-byte update flag to select shared dirty bit1/2, then assign1/3 on
 * a bounds hit. Positive signed-word property34 skips; negative light index
 * skips shared state. Callback errors retain earlier progress. No allocation. */
int rf_visibility_light_faces(rf_light_dirty_face *faces,uint32_t count,
    unsigned char *dirty,uint32_t dirty_count,uint32_t mode,uint32_t update,
    rf_light_bounds_test test,void *context);

/*4d86d0 after root collection: reverse root order, node faces before children,
 * right child before left; a bounds miss prunes the whole subtree. Nodes use
 * collision-tree layout but face ranges address the supplied dirty views.
 * Each root must describe an acyclic tree; repeated roots are retained. Errors
 * preserve earlier updates; caller supplies bounded stack. No allocation or root gathering. */
int rf_visibility_light_tree(const rf_collision_node *nodes,uint32_t node_count,
    const uint32_t *roots,uint32_t root_count,rf_light_dirty_face *faces,uint32_t face_count,
    unsigned char *dirty,uint32_t dirty_count,uint32_t mode,uint32_t update,
    uint32_t *stack,uint32_t capacity,rf_light_bounds_test test,void *context);

typedef struct rf_light_dirty_room {
    float minimum[3],maximum[3];uint32_t root,first_child,child_count;
} rf_light_dirty_room;
/*4d86d0 root collection: ordered primary rooms, then each accepted parent's
 * ordered immediate detail children. No recursive detail descent or skip-byte
 * gate. Root tokens are copied unchanged; tree traversal resolves them.
 * Errors preserve selected, scratch/callback progress may remain. No allocation. */
int rf_visibility_light_roots(const rf_light_dirty_room *rooms,uint32_t room_count,
    const uint32_t *primary,uint32_t primary_count,const uint32_t *children,uint32_t child_count,
    uint32_t *roots,uint32_t capacity,uint32_t *selected,rf_light_bounds_test test,void *context);

typedef struct rf_light_update_view {
    struct rf_light_update_view *next;uint32_t solid,position,matrix;
} rf_light_update_view;
typedef struct rf_light_update_backend {
    int (*dirty)(void *,uint32_t source,uint32_t solid,uint32_t update);
    int (*enter)(void *,uint32_t position,uint32_t matrix);
    int (*transform)(void *,uint32_t source);
    int (*leave)(void *);void *context;
} rf_light_update_backend;
/*4d8660: low-byte mode/main gate, main update, then each linked view in order.
 * Accepts null-terminated or head-circular lists; head is re-read after calls.
 * Successful enter is paired with leave even on later callback failure; first
 * error wins. Earlier updates remain. Caller supplies bounded list/service state. */
int rf_visibility_light_dispatch(uint32_t mode,uint32_t source,uint32_t main_solid,uint32_t update,
    rf_light_update_view **views,uint32_t capacity,const rf_light_update_backend *backend);

typedef struct rf_visibility_view_state {
    float render_basis[9],render_origin[3],light_basis[9],light_origin[3];
} rf_visibility_view_state;
typedef struct rf_visibility_view_stack {
    rf_visibility_view_state current,*saved;uint32_t depth,capacity;
    unsigned char color_marker;
} rf_visibility_view_stack;
/*5473f0/547540 transform state; caller owns saved[capacity]. Push marks color
 * state ff, saves96 bytes and composes both transforms. Pop restores exactly.
 * No renderer-mode gate or allocation. Errors preserve stack/current state. */
int rf_visibility_view_push(rf_visibility_view_stack *,const float position[3],const float basis[9]);
int rf_visibility_view_pop(rf_visibility_view_stack *);

typedef struct rf_light_dirty_storage {
    rf_light_dirty_face *faces;unsigned char *dirty;uint32_t face_count,dirty_count,allocated_bytes;
} rf_light_dirty_storage;
/* Bind retained collision bounds/flags/property34 to authored mapping indices
 * (signed low16 bits, original face+36). One budgeted allocation, dirty bytes
 * start at1 as4ee210 finishes each mapping. No vertex/image duplication.
 * source_indices maps retained face order to file order; NULL means identity.
 * Copies all required data; failure preserves a NULL output. */
int rf_visibility_light_storage_open(const rf_geometry *,const rf_collision_face *,const uint32_t *source_indices,
    uint32_t count,uint32_t budget,rf_light_dirty_storage **);
/* Concatenate room-tree face order with one shared mapping array. */
int rf_visibility_light_world_storage_open(const rf_geometry *,const rf_geometry_collision_world *,
    uint32_t budget,rf_light_dirty_storage **);
void rf_visibility_light_storage_close(rf_light_dirty_storage **);

typedef struct rf_object_render_backend {
    int (*white)(void *);
    int (*model_kind)(void *,uint32_t,uint32_t *);
    int (*prepare)(void *,uint32_t);
    int (*render)(void *,uint32_t);
    void *context;
} rf_object_render_backend;
/*488b20 dispatch: hidden bit2 skips all services; with a model, object
 * flag0x4000 (40a110) skips after white setup. Model kind3 prepares before
 * family rendering.
 * Successful render publishes flag0x10 using the current flags (callbacks
 * may mutate them). Errors preserve earlier callback progress, omit marker.
 * Caller supplies actual graphics/model/family services and their ownership.
 * No marker clearing, room ordering, draw implementation or allocation. */
int rf_object_render_dispatch(uint32_t *flags,uint32_t kind,uint32_t model,
    const rf_object_render_backend *backend);

typedef struct rf_visibility_projection {
    float origin[3],matrix[9],flat_depth;uint32_t perspective;
    rf_particle_clip_environment clip;
    rf_particle_projection projection;
} rf_visibility_projection;
typedef struct rf_visibility_screen_bounds {uint32_t visible;float rectangle[4];} rf_visibility_screen_bounds;
/* 515d00/518bf0 box corners, six clipped faces and screen extrema. Original
 * view matrix/clip/projection values must be supplied. Reuses shared clipping
 * arithmetic; no allocation. Rejected boxes retain caller rectangle values.
 * Supported renderer path is original mode 0x66. Errors preserve output. */
int rf_visibility_box_project(const rf_visibility_projection *view,const float minimum[3],
    const float maximum[3],rf_visibility_screen_bounds *output);
typedef struct rf_room_visibility {
    uint32_t visible,visited,depth;
    float rectangle[4];
} rf_room_visibility;
/* Borrowed arrays, capacity count; initialize rooms to zero before first use.
 * Begin-render clears prior render eligibility (4d2f80). Begin-view clears
 * traversal state (4d4be0/4d4760), retaining eligibility across player views.
 * Visit is the nonrecursive bookkeeping in 4d4860, after room predicates.
 * Caller performs portal clipping/eligibility. Rect order: left, top, right,
 * bottom. Repeated visits union bounds and move the room to the list tail.
 * No allocation. Errors preserve state. Arrays must not overlap. */
typedef struct rf_visibility {
    rf_room_visibility *rooms;
    uint32_t *order,count,visible_count;
} rf_visibility;
int rf_visibility_begin_render(rf_visibility *state);
int rf_visibility_begin_view(rf_visibility *state);
int rf_visibility_visit(rf_visibility *state,uint32_t room,const float rectangle[4],uint32_t depth);
typedef struct rf_visibility_room_links {
    uint32_t first,count,blocked,detail;
} rf_visibility_room_links;
typedef struct rf_visibility_portal {
    uint32_t rooms[2],rejected;
    float rectangle[4];
} rf_visibility_portal;
typedef struct rf_visibility_plane {float normal[3],distance;uint32_t corner;} rf_visibility_plane;
typedef struct rf_light_visibility_volume {
    uint32_t type;float position[3],end[3],radius;rf_visibility_plane planes[6];
} rf_light_visibility_volume;
typedef struct rf_light_dirty_solid {
    float minimum[3],maximum[3];
    const rf_light_dirty_room *rooms;uint32_t room_count;
    const uint32_t *primary;uint32_t primary_count;
    const uint32_t *children;uint32_t child_count;
    const rf_collision_node *nodes;uint32_t node_count;
    rf_light_dirty_face *faces;uint32_t face_count;
    unsigned char *dirty;uint32_t dirty_count;
    uint32_t *roots,root_capacity,*stack,stack_capacity;
} rf_light_dirty_solid;
/*4d86d0 world-space composition. With primary rooms, collect roots then walk
 * trees; otherwise test solid bounds and its ordered flat face list. Borrows
 * all state/scratch. No allocation; errors retain prior dirty-state progress.
 * Alternate-view transforms and lifecycle registration are separate. */
int rf_visibility_light_solid(const rf_light_visibility_volume *,rf_light_dirty_solid *,uint32_t mode,uint32_t update);
typedef struct rf_light_world_scratch {
    rf_light_dirty_room *rooms;uint32_t *face_offsets,*roots;
    uint32_t room_capacity,root_capacity;
} rf_light_world_scratch;
/* Adapt retained per-room trees without copying geometry/nodes. Storage must
 * come from this world's storage_open and retain its concatenated face order.
 * Borrows tree stacks and scratch: calls must be serialized with collision.
 * No allocation. Prior dirty-state progress is retained on traversal errors. */
int rf_visibility_light_world(const rf_light_visibility_volume *,const rf_geometry_collision_world *,
    rf_light_dirty_storage *,uint32_t mode,uint32_t update,rf_light_world_scratch *);

/* Resolve authored point/cone/segment geometry, including segment radius bias.
 * Bounds callback plugs directly into root/tree/face passes; it applies no
 * enabled/color/class filter. Cone planes use the authored outer angle.
 * No allocation; errors preserve output. */
int rf_visibility_light_volume(const rf_vfx_light_definition *,rf_light_visibility_volume *);
/* Live source geometry, already carrying the constructor's segment radius bias.
 * outer_angle is retained authored metadata, required only for cone sources.
 * No reconstruction of position/end/radius and no second radius bias. */
int rf_visibility_light_source_volume(const rf_vfx_light_source *,float outer_angle,rf_light_visibility_volume *);
/*4d8480 resolved view transform followed by the same volume preparation.
 * Transform position/end as points, axis as a direction; no radius scaling. */
int rf_visibility_light_volume_view(const rf_vfx_light_definition *,const float origin[3],
    const float basis[9],rf_light_visibility_volume *);
int rf_visibility_light_bounds(void *volume,const float minimum[3],const float maximum[3],uint32_t *hit);
/*4d86d0 spotlight preparation: resolved position/axis and stored radius/half-width.
 * Six planes in original order; no room traversal or allocation. Errors preserve out. */
int rf_visibility_light_cone_planes(const float position[3],const float axis[3],
    float radius,float half_width,rf_visibility_plane planes[6]);
/*4d9520 stored width followed by4d86d0 planes, using the authored outer angle
 * in radians. Signed finite nonzero widths are supported, including float pi. */
int rf_visibility_light_cone_prepare(const float position[3],const float axis[3],
    float radius,float outer_angle,rf_visibility_plane planes[6]);
/*4d81d0: six prepared spotlight planes; reject when the selected minimum
 * box-corner signed distance is greater than double -0.001. Plane construction
 * and room traversal are separate. Finite inputs required; errors preserve out. */
int rf_visibility_light_cone_box(const rf_visibility_plane planes[6],
    const float minimum[3],const float maximum[3],uint32_t *visible);
/* Plane constructors underlying 547b90/547b40, including 5398a0's minimum
 * distance box-corner selector. Normal-point preserves normal magnitude;
 * three-point normalizes (b-a) cross (c-b). Finite, nondegenerate point planes
 * required. No allocation; errors preserve output. */
int rf_visibility_plane_normal(const float normal[3],const float point[3],rf_visibility_plane *plane);
int rf_visibility_plane_points(const float a[3],const float b[3],const float c[3],rf_visibility_plane *plane);
typedef struct rf_visibility_view {
    float origin[3],basis[9],scale[3],far_distance,near_distance;
    uint32_t perspective,far_enabled;
} rf_visibility_view;
typedef struct rf_visibility_frustum {
    rf_visibility_plane planes[6];uint32_t masks[6],count;
    float scaled_far,scaled_near;
} rf_visibility_frustum;
/* 546a40: four side planes, perspective near and optional far plane; flat
 * views use four normal-point planes. Basis rows are right/up/forward. Positive
 * finite scales required. Unused plane slots retained; errors preserve output.
 * Input is resolved view state, not FOV/window-to-view setup. */
int rf_visibility_frustum_build(const rf_visibility_view *view,rf_visibility_frustum *frustum);
/* 5186a0 sphere rejection against the camera's unscaled world planes.
 * Tangency is accepted; signed finite radius is preserved, not clamped.
 * Up to six planes, finite coefficients/position. Errors preserve output. */
int rf_visibility_sphere_reject(const rf_visibility_frustum *frustum,const float position[3],
    float radius,uint32_t *rejected);
typedef struct rf_render_queue_record {
    uint32_t object;float position[3],radius;
    uint8_t sorted,drawn,grouped,lighting,lighting_flag,reserved[3];
    uint32_t plane,minimum,maximum;float distance;uint32_t callback;
} rf_render_queue_record;
/* 4d3560 after resolving the position used for culling (world/instance
 * transforms are caller-owned). Identifiers are opaque uint32_t values.
 * Cull first; a zero callback accepts without appending; full queue rejects.
 * Append resets drawn/grouped, preserves destination distance/reserved bytes.
 * Caller owns capacity records, count and accepted; capacity <=2048.
 * No allocation. Errors preserve outputs; all inputs/outputs disjoint. */
int rf_render_queue_append(const rf_visibility_frustum *frustum,const float cull_position[3],
    const rf_render_queue_record *entry,rf_render_queue_record *records,uint32_t capacity,
    uint32_t *count,uint32_t *accepted);
typedef struct rf_visibility_viewport {
    int32_t width,height,x,y;float pixel_aspect,fov,far_distance;uint32_t perspective;
} rf_visibility_viewport;
typedef struct rf_visibility_view_scale {
    float scale[3],half[2],center[2],flat_depth,inverse_depth_scale;
} rf_visibility_view_scale;
/* 547150 viewport/FOV/far arithmetic. Perspective FOV <2 is already scaled;
 * otherwise degrees are converted with the original float constant. Flat FOV
 * is halved. Positive dimensions/aspect/FOV, FOV<180 in perspective required.
 * No view matrix mutation or graphics-state setup; errors preserve output. */
int rf_visibility_view_scale_build(const rf_visibility_viewport *viewport,rf_visibility_view_scale *scale);
typedef struct rf_visibility_camera_parameters {
    rf_visibility_viewport viewport;float origin[3],basis[9],near_distance;
    uint32_t clip_enabled,far_enabled,projection_clamp;float depth_offset;
} rf_visibility_camera_parameters;
typedef struct rf_visibility_camera {
    rf_visibility_view view;rf_visibility_frustum frustum;rf_visibility_projection projection;
} rf_visibility_camera;
/*554a80 with518360 camera transform and clip codes. Cached storage remains
 * caller-owned; no material submission or projection to screen pixels. */
int rf_vfx_world_face(const rf_visibility_camera *,const float vertices[9],int32_t material,rf_vfx_face_output *out);
/* Prepare authored faces from active persistent geometry and sort visible IDs.
 * Caller owns capacity face outputs and sort records (36 bytes/face total).
 * Initialize secondary sort fields before first use. No allocation. On errors
 * count becomes0; buffers may be partial. No parent/lighting/material draw. */
int rf_vfx_instance_faces(const rf_visibility_camera *,const rf_vfx_instance *,rf_vfx_face_output *faces,rf_vfx_sort_record *order,uint32_t capacity,uint32_t *count);
/* Shared composition of verified 547150/546a40 math. Keeps an unscaled camera
 * basis and scales a copy's rows for 518bf0. Caller supplies clip/clamp/depth
 * state not assigned by 547150. No rendering globals, allocation or graphics
 * calls. Initialize output before use; errors preserve it and unused planes. */
int rf_visibility_camera_setup(const rf_visibility_camera_parameters *parameters,rf_visibility_camera *camera);
/* 555ac0 world billboard: 518bf0 transform, center projection acceptance,
 * 555230 preparation and 5587c0 clipped submission. Uses the same resolved
 * camera as portal projection. No allocation or render-state mutation.
 * Finite world position, angle and nonnegative radius; positive bitmap size.
 * Rejection returns an empty polygon; errors preserve output. Velocity-stretch
 * particles use a different original path and must not use this helper. */
int rf_particle_world_billboard(const rf_visibility_camera *camera,const float position[3],
    float angle,float radius,uint32_t width,uint32_t height,rf_particle_screen_polygon *polygon);
/* 555dc0: a streak between two points, as wide at each end as given there and
 * never thinner than a pixel. It lies flat on the screen; one shorter than it
 * is wide is drawn as long as wide. Empty when an end is behind the eye or both
 * are off the same side. */
int rf_particle_laser(const rf_visibility_camera *camera,const float head[3],float head_width,
    const float tail[3],float tail_width,rf_particle_screen_polygon *polygon);
/* Original558d40 four-vertex world transform, clipping and projection.
 * Shared by stretched particles and corpse surface quads. No depth override,
 * color conversion, texture binding or allocation. Errors preserve output. */
/* Compose555b80 beam geometry with shared world projection/clipping. */
int rf_volume_beam_project(const rf_visibility_camera *camera,const float end[3],const float start[3],
    float width,rf_particle_screen_polygon *out);
int rf_particle_world_quad(const rf_visibility_camera *camera,const rf_particle_billboard_vertex vertices[4],
    rf_particle_screen_polygon *polygon);
/* Full 558e30/558d40 stretched particle, including zero-motion billboard
 * fallback and 5587c0 clipping/projected submission. No forced common depth:
 * stretched corners retain individual camera Z and reciprocal depth. */
int rf_particle_world_stretch(const rf_visibility_camera *camera,const float position[3],
    const float previous[3],float radius,uint32_t width,uint32_t height,rf_particle_screen_polygon *polygon);

typedef struct rf_render_sphere {float position[3],radius;uint32_t sorted;} rf_render_sphere;
/* Ordinary (no plane association / room split) 4d3c40 queue ordering.
 * Unsorted entries dispatch first in insertion order; sorted entries use
 * distance, negative-radius sentinel and the original descending Shell sort.
 * Equal keys are not promised stable ordering. At most 2048 entries.
 * Caller provides disjoint count-element order and distance scratch arrays;
 * distances for unsorted entries are zero. No allocation, callbacks or culling.
 * Input errors preserve outputs. Plane-associated groups and room-plane splits
 * must be handled separately, not flattened into this ordinary queue. */
int rf_render_sphere_order(const rf_render_sphere *entries,uint32_t count,const float camera[3],
    uint32_t *order,float *distances);
typedef struct rf_render_group_entry {
    rf_render_sphere sphere;uint32_t has_plane;float plane[4];
} rf_render_group_entry;
/* 4d43e0 grouping and 4d3c40 dispatch without a room-plane split. Sorted
 * plane entries collect ordinary entries on the opposite side from camera.
 * Groups sort by distance; children keep insertion order and dispatch once,
 * even if associated with several groups. Remaining ordinary entries sort
 * afterward. Unsorted entries still dispatch first. Plane is normal XYZ + D.
 * Scratch is 2*count uint32_t words; order/distances have count elements.
 * No allocation; all arrays disjoint and inputs stable. Errors preserve outputs.
 * This does not replace the separate room-plane partition/geometry pass. */
int rf_render_group_order(const rf_render_group_entry *entries,uint32_t count,const float camera[3],
    uint32_t *order,float *distances,uint32_t *scratch);
typedef struct rf_render_room_entry {
    rf_render_group_entry group;
    uint32_t bounds;float minimum_y,maximum_y; /* Bits 1/2 replace sphere edges. */
} rf_render_room_entry;
typedef struct rf_render_room_split {uint32_t enabled;float base_y,height;} rf_render_room_split;
/* Complete non-debug 4d3c40 queue order around the room surface pass, with
 * resolved queue inputs. before_surface is the number of callbacks preceding
 * that pass; caller decides whether surface geometry exists. Groups retain
 * their children across the split, with global duplicate suppression.
 * Scratch is 3*count words; order/distances each count, max 2048. No allocation.
 * Disjoint arrays, stable inputs; input errors preserve outputs. No culling,
 * graphics dispatch or room-data loading. NULL split disables partitioning. */
int rf_render_room_order(const rf_render_room_entry *entries,uint32_t count,const float camera[3],
    const rf_render_room_split *split,uint32_t *order,float *distances,uint32_t *scratch,
    uint32_t *before_surface);

typedef struct rf_visibility_portal_cache {
    float minimum[3],maximum[3];uint32_t valid;
} rf_visibility_portal_cache;
typedef struct rf_visibility_portal_view {
    const rf_visibility_camera *camera;
    rf_visibility_portal_cache *cache;
    rf_visibility_portal *portals;
    uint32_t count;int32_t width,height; /* Full render dimensions (50c640/50c650), not viewport extents. */
} rf_visibility_portal_view;
/* 4d4c20 clears only validity, retaining previous rejection/rectangle values.
 * Bounds, endpoints and initial rectangles are initialized by the owner. */
int rf_visibility_portals_begin_view(rf_visibility_portal_cache *cache,uint32_t count);
enum {RF_PORTAL_PROJECT=0,RF_PORTAL_FULL_VIEW=1,RF_PORTAL_REJECT=2};
/* 4d4860 preprojection branch using 507ba0 (inclusive one-unit expanded box)
 * and 518750 (strict positive plane distance at supplied extreme corner).
 * Planes/corner selectors come from the original view-plane setup; this does
 * not derive them or calculate the projected rectangle. Errors preserve action. */
int rf_visibility_portal_classify(const float camera[3],const float minimum[3],const float maximum[3],
    const rf_visibility_plane *planes,uint32_t count,uint32_t *action);
typedef struct rf_visibility_frame {
    uint32_t room,cursor,depth;float rectangle[4];
} rf_visibility_frame;
/* 4d4860 traversal using caller-resolved portal screen rectangles. Begin-view
 * first. Scratch has 257 frames (7196 bytes); no recursion or allocation.
 * Room links and adjacency list preserve authored order. This does not compute
 * portal projection/cache results. Flags bit 1 disables traversal. The special
 * room bypasses the detail-room stop. Errors may follow earlier visits. */
int rf_visibility_traverse(rf_visibility *state,const rf_visibility_room_links *rooms,
    const uint32_t *links,uint32_t link_count,const rf_visibility_portal *portals,
    uint32_t portal_count,uint32_t start,uint32_t special,uint32_t flags,
    const float rectangle[4],rf_visibility_frame scratch[257]);
/* Same walk, computing a portal's cache on first eligible encounter using
 * 507ba0, 518750 and 515d00. Full-view rectangles are [0,0,width,height],
 * independent of viewport offset. Reset caches once per view, not per walk.
 * Unencountered caches stay untouched. Errors may follow earlier visits;
 * a failed calculation leaves that portal unchanged. No allocation. */
int rf_visibility_traverse_projected(rf_visibility *state,const rf_visibility_room_links *rooms,
    const uint32_t *links,uint32_t link_count,rf_visibility_portal_view *view,
    uint32_t start,uint32_t special,uint32_t flags,const float rectangle[4],
    rf_visibility_frame scratch[257]);

typedef struct rf_level_visibility {
    void *storage;rf_geometry_portal_graph graph;rf_visibility state;
    rf_visibility_room_links *rooms;uint32_t *primary,primary_count;
    rf_visibility_portal_cache *cache;rf_visibility_portal *portals;
    rf_visibility_frame *scratch;uint32_t resident_bytes;
} rf_level_visibility;
/* Own initial authored room flags, ordered primary list, portals and fixed
 * traversal scratch. Geometry may close after success. Budget includes owner
 * and all requested storage, excluding allocator overhead and input geometry.
 * Zero-initialize output; close before reuse. Failure preserves output.
 * Initial detail routing only: runtime list/flag mutations remain caller work. */
int rf_level_visibility_open(const rf_geometry *geometry,uint32_t budget,rf_level_visibility *output);
void rf_level_visibility_close(rf_level_visibility *state);
/* Clear all-room eligibility once at render start (4d2f80), after simulation. */
int rf_level_visibility_begin_render(rf_level_visibility *state);
/* Reset primary traversal state and portal caches per view, retaining render
 * eligibility across views. UINT32_MAX denotes missing start/special room.
 * Missing start, <=1 primary room or disabled portals visits all primary rooms
 * with traversal disabled (4d4760). Other room/visibility globals are excluded.
 * Errors can follow partial visits. No allocation. */
int rf_level_visibility_view(rf_level_visibility *state,const rf_visibility_camera *camera,
    int32_t width,int32_t height,uint32_t start,uint32_t special,uint32_t flags,uint32_t portals_enabled);
#endif
