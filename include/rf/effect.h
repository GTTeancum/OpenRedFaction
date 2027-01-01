#ifndef RF_EFFECT_H
#define RF_EFFECT_H
#include "rf/random.h"
/*54b5b0 VSFX header through54bacb, before resource allocation. values follow
 * original owner offsets44,84,4c,54,64,5c,6c,74,7c,88,90,98,a0,a8,b0,b8,
 * c0,c8,d0,d8,e0,e8,f0,f8,100,108,110,118,120,128. Includes version defaults
 * and derived counts with original unsigned32 wrap. bytes is consumed prefix,
 * not the whole file length. Counts are untrusted until allocation budgets
 * validate them. No chunk, track, resource or playback decoding. */
typedef struct rf_vfx_header {uint32_t version,bytes,values[30];} rf_vfx_header;
/* Signed-positive versions>=30000 except40000..40004 (incompatible range).
 * Truncated/invalid inputs preserve output. No allocation. */
int rf_vfx_header_read(const void *data,uint32_t bytes,rf_vfx_header *result);
#include "rf/vpp.h"
/*53d277..53d474 SFXO face. Original offsets14/18/1c are indices,
 * 54..5c are nine color bytes,60/6c vectors,78 scalar,20 material,80..8c
 * four opaque words. Pre3000d UVs are deinterleaved into u[3],v[3]. */
typedef struct rf_vfx_face {
    uint32_t indices[3];float legacy_uv[6];unsigned char colors[12];
    float vector_60[3],vector_6c[3],scalar_78;uint32_t material,words_80[4],bytes;
} rf_vfx_face;
/* Complete serialized face,96 bytes or120 before3000d. Colors multiply by255
 * before truncating and retaining the low byte; padding is zero. Pre40000
 * material is decremented with unsigned wrap. Finite geometry/colors required;
 * scaled colors must fit signed32. No vertex lookup or material resolution.
 * Errors preserve output; trailing input is permitted for the next face. */
int rf_vfx_face_read(const void *,uint32_t bytes,uint32_t version,rf_vfx_face *);
typedef struct rf_vfx_mesh_timing {
    uint32_t flags,samples;float start,end;uint32_t bytes;
} rf_vfx_mesh_timing;
/*53d47a..53d553. Packed14-bit frame rate; pre40004 integer endpoints become
 * times, with inclusive sample count from3000c. Later versions store times
 * and sample count directly. Initial flag low2 bits retained; output flags
 * truncate to16 bits as original. Finite times required; errors preserve out. */
int rf_vfx_mesh_timing_read(const void *,uint32_t bytes,uint32_t version,uint32_t flags,rf_vfx_mesh_timing *);
typedef struct rf_vfx_mesh_prefix {
    char name[65],parent[65];
    uint32_t vertices,faces,face_offset;
    rf_vfx_mesh_timing timing;
    uint32_t bytes;
} rf_vfx_mesh_prefix;
/* SFXO payload through timing, before material count/list. Bounded names,
 * default Scene Root parent, first-dash prefix removal, enabled bit and
 * version-dependent legacy vertex span. Validate every face and vertex index.
 * No allocation or track/material decoding. bytes locates remaining payload;
 * output unchanged on errors. Frame/sample totals still need allocation bounds. */
int rf_vfx_mesh_prefix_read(const void *,uint32_t bytes,uint32_t version,rf_vfx_mesh_prefix *);
/* Decoded standalone MATL fields in original200-byte54ab20 layout. Bitmap
 * words4/17/45 stay-1 pending binding; bitmap_requests bits0..2 identify the
 * original lookup calls. Strings start at words5/18/36 (33 bytes each).
 * Array words32/47/49 are byte offsets into the borrowed input, not pointers;
 * counts are words31/46/48. Unassigned fields start zero. */
typedef struct rf_vfx_material_view {uint32_t words[50],bytes,bitmap_requests;} rf_vfx_material_view;
/* No allocation/resource lookup. Complete standalone MATL layout, not older
 * embedded mesh materials. Valid nonnegative array counts, bounded strings;
 * errors preserve output. Input must survive subsequent sample reads. */
int rf_vfx_material_read(const void *,uint32_t bytes,uint32_t version,rf_vfx_material_view *);
/* track0=clamped blend floats,1=raw color words,2=raw alpha words. */
int rf_vfx_material_sample(const void *,uint32_t bytes,const rf_vfx_material_view *,uint32_t track,uint32_t index,uint32_t *);
/*54a9e0/54aa80 scalar tracks;54a930 type1 uses the same arithmetic.
 * Caller selects track/default. Nonnegative rate, nonempty finite samples and
 * nonnegative time required; outputs clamped0..1, no allocation. */
int rf_vfx_material_track(const float *samples,uint32_t count,int32_t rate,float effect_frame,float *out);
/*54a630 (effect time) /54a6e0 (normalized time) bitmap frame selection.
 * Returns image-array index, not the original bitmap handle. Modes0/2 loop;
 * other modes clamp. One-frame textures return0 before examining the clock.
 * duration is the50f380 metadata value; start is signed authored offset, speed
 * is used only by54a630. Invalid inputs preserve output. */
/* Bitmap loader50f9cd and query50f380 rate rounding. Count1 ignores rate;
 * animated counts2..255 and signed-positive VBM rates required. */
int rf_vfx_texture_duration(uint32_t count,uint32_t rate,float *out);
/*4daff0 after scene-light accumulation: normalize overbright RGB, apply
 * gain (negative skips it), then truncate to bytes. VFX uses gain2. Ambient
 * supplies the floor for gain0..1. Finite nonnegative RGB, ambient0..1. */
int rf_vfx_light_rgb(const float accumulated[3],const float ambient[3],float gain,unsigned char out[3]);
/* Already-selected sources in surface coordinates; original types1..4. */
typedef struct rf_vfx_light_source {
    uint32_t type,profile;float position[3],end[3],axis[3],color[3];
    float radius,cone_scale,inner,outer;uint32_t squared;
} rf_vfx_light_source;
/* Authored constructor arguments for point2/cone3/segment4 lights.
 * Cone angles are radians (full angle), converted to negative half-angle cos.
 * Scene registration/visibility metadata is outside this shading descriptor. */
typedef struct rf_vfx_light_definition {
    uint32_t type,profile,light_class,squared;
    float position[3],end[3],axis[3],color[3];
    float radius,intensity,inner_angle,outer_angle,cone_scale;
} rf_vfx_light_definition;
/*4d99c0 spherical filtering of an already-cached candidate list. The two
 * bytes retain original4c(enabled)/4d(class); reserved bytes must be zero.
 * include_class/include_other are booleans after the caller's global gate.
 * Finite, bounded coordinates and nonnegative radii; nonzero segments must
 * have normal float lengths. Stable indices, storage >=count; errors preserve outputs.
 * Does not refresh room caches or mutate original active-list globals. */
typedef struct rf_vfx_light_candidate {
    rf_vfx_light_source source;unsigned char enabled,light_class,reserved[2];
} rf_vfx_light_candidate;
/*4d8ed0/4d8f80/4d9050 source-field initialization for a fresh source.
 * Enabled starts1; class/squared retain low bytes. Unused fields are zero.
 * Supported finite inputs only; invalid input preserves output. No allocation. */
int rf_vfx_light_create(const rf_vfx_light_definition *,rf_vfx_light_candidate *);
int rf_vfx_lights_sphere(const rf_vfx_light_candidate *,uint32_t count,
    const float center[3],float radius,uint32_t include_class,uint32_t include_other,
    uint32_t *indices,uint32_t capacity,uint32_t *selected);
/*4d9c00/4d9dd0 ordered box filtering. Same candidate/flag/output contract
 * as spherical filtering. Original point/cone test is an inclusive expanded
 * box, not a sphere-box distance test; segments intersect that expanded box. */
int rf_vfx_lights_box(const rf_vfx_light_candidate *,uint32_t count,
    const float minimum[3],const float maximum[3],uint32_t include_class,uint32_t include_other,
    uint32_t *indices,uint32_t capacity,uint32_t *selected);
/* Repeated box queries against one unchanged pool (port-owned): prepare
 * validates every light once and keeps the lights the filter admits; select
 * then returns exactly what rf_vfx_lights_box would for that box, falling
 * back to it whenever a bound could change its finite-value checks. */
typedef struct rf_vfx_lights_box_set {
    const rf_vfx_light_candidate *lights;const uint32_t *candidates;
    uint32_t count,candidate_count,include_class,include_other,ready;float max_radius;
} rf_vfx_lights_box_set;
int rf_vfx_lights_box_prepare(const rf_vfx_light_candidate *lights,uint32_t count,uint32_t include_class,uint32_t include_other,
    rf_vfx_lights_box_set *set,uint32_t *storage,uint32_t capacity);
int rf_vfx_lights_box_select(const rf_vfx_lights_box_set *set,const float minimum[3],const float maximum[3],
    uint32_t *indices,uint32_t capacity,uint32_t *selected);
/*4d96c0/4d9870 room/object candidate cache with caller-owned index storage.
 * Initialize count/valid to0 and provide capacity for the complete source list.
 * On generation change, refresh geometric membership without enabled/color/
 * class filtering. Equal generation preserves cached membership and skips inputs.
 * Caller must invalidate on source reorder/removal or bounds changes. No heap;
 * errors preserve cache and indices. Global/null-room cache is separate. */
typedef struct rf_vfx_light_cache {
    uint32_t generation,count,capacity;uint32_t *indices;uint32_t valid;
} rf_vfx_light_cache;
int rf_vfx_light_cache_refresh(rf_vfx_light_cache *,uint32_t generation,
    const rf_vfx_light_candidate *,uint32_t count,const float minimum[3],const float maximum[3]);
/* Query in source/world space: mode0 sphere(center,radius),1 box(center,
 * maximum). Optional transform moves selected sources into shading space. */
typedef struct rf_vfx_light_query {
    uint32_t mode,include_class,include_other,transformed;
    float center[3],maximum[3],radius,origin[3],basis[9];
} rf_vfx_light_query;
/* Join a valid candidate cache to filtering and source transforms. Storage
 * >=cache.count; stable order, no heap. selected becomes0 on failure; scratch
 * output may be partially written. Source/cache/query/output must not alias.
 * Global lighting gates and source-owner invalidation remain caller-owned. */
int rf_vfx_lights_prepare(const rf_vfx_light_candidate *,uint32_t source_count,
    const rf_vfx_light_cache *,const rf_vfx_light_query *,rf_vfx_light_source *out,
    uint32_t capacity,uint32_t *selected);
/* Caller-owned pool storage: capacity<=1100,80 bytes/source,16 bytes/link.
 * IDs are slot indices (first free slot reused), not generation-tagged handles.
 * world selects original879af8 list routing. Scene visibility callbacks remain
 * outside this owner. Initialization clears supplied arrays; no heap calls. */
typedef struct rf_vfx_light_link {int32_t references;uint32_t previous,next,list;} rf_vfx_light_link;
typedef struct rf_vfx_light_pool {
    uint32_t capacity,count,generation,active,active_count,first[2],last[2];
    rf_vfx_light_candidate *sources;rf_vfx_light_link *links;
} rf_vfx_light_pool;
int rf_vfx_light_pool_init(rf_vfx_light_pool *,rf_vfx_light_candidate *,rf_vfx_light_link *,uint32_t capacity);
int rf_vfx_light_pool_create(rf_vfx_light_pool *,const rf_vfx_light_definition *,uint32_t world,uint32_t *id);
int rf_vfx_light_pool_retain(rf_vfx_light_pool *,uint32_t id);
int rf_vfx_light_pool_release(rf_vfx_light_pool *,uint32_t id);
/*4d9130: notify before unlink, after reference decrement/generation advance.
 * On final release, class0 notifies only for update low byte1; other classes always notify.
 * Callback must not mutate/reenter this pool; source remains valid only during
 * the call. Existing release is the no-notification convenience wrapper. */
typedef void (*rf_vfx_light_release_notify)(void *,const rf_vfx_light_pool *,uint32_t id,uint32_t update);
int rf_vfx_light_pool_release_update(rf_vfx_light_pool *,uint32_t id,uint32_t update,
    rf_vfx_light_release_notify,void *context);
int rf_vfx_light_pool_move(rf_vfx_light_pool *,uint32_t id,const float position[3]);
/*4d93d0 scales RGB. Class0 advances generation; other classes request a
 * scene visibility update instead. Does not reset active selection. */
int rf_vfx_light_pool_color(rf_vfx_light_pool *,uint32_t id,float intensity,const float color[3],uint32_t *visibility_update);
int rf_vfx_light_pool_enable(rf_vfx_light_pool *,uint32_t id,unsigned char enabled);
/* Cache indices refer directly to pool slots; traverses original selected list.
 * Changing world mode requires caller invalidation, as do bounds changes. */
int rf_vfx_light_pool_cache(const rf_vfx_light_pool *,uint32_t world,
    const float minimum[3],const float maximum[3],rf_vfx_light_cache *);
/*4d8480 transform: directions rotate only; positions/endpoints subtract
 * origin first. Basis rows use original Z/Y/X dot order. Preserves non-vector
 * fields and unused vectors. In-place supported; errors preserve output. */
int rf_vfx_light_transform(const rf_vfx_light_source *,const float origin[3],const float basis[9],rf_vfx_light_source *out);

/*4da8b0 raw ordered accumulation with supplied normal and lighting enabled.
 * Optional per-light byte weights select one pixel from the original mask
 * planes; NULL means255. Zero weight skips the source. Weighted colors store
 * to float before geometry/falloff addition. No final RGB/gain/ambient pass.
 * Soften selects the original non-NULL zero-byte point/cone branch.
 * Selection, mask ownership, null-normal behavior and frame gates separate.
 * No allocation; output may alias initial; errors preserve output. */
int rf_vfx_light_accumulate(const float position[3],const float normal[3],const float initial[3],
    float directional_scale,const rf_vfx_light_source *,uint32_t count,const unsigned char *weights,uint32_t soften,float out[3]);
/* Ambient enabled, gain2, no per-light visibility weights (VFX caller).
 * Caller owns selection/order/transforms. No allocations; errors preserve out. */
int rf_vfx_lighting(const float position[3],const float normal[3],const float ambient[3],
    float directional_scale,const rf_vfx_light_source *,uint32_t count,unsigned char out[3]);
typedef struct rf_vfx_point_source {float position[3],color[3],radius;uint32_t profile;} rf_vfx_point_source;
/* Ordered, already-selected point sources in the same space as position/normal.
 * Composes4da8b0 type2 with4daff0 ambient enabled/gain2. No allocation.
 * This is not a mixed-type scene-light owner; callers must not discard other
 * light types to use it. Errors preserve output; count0 permits a null list. */
int rf_vfx_point_lighting(const float position[3],const float normal[3],const float ambient[3],
    const rf_vfx_point_source *,uint32_t count,unsigned char out[3]);


/* Original falloff table4da0b0/c0/e0/100 and4dadb4 RGB addition. Caller has
 * accepted the light and supplies its angular gain/weighted color. Profiles
 * 0 linear,1 squared,2 cosine,3 square root. No intermediate float falloff
 * store; output may alias accumulated. Finite0<=distance<=radius, radius>0. */
int rf_vfx_light_add(uint32_t profile,float distance,float radius,float gain,
    const float color[3],const float accumulated[3],float out[3]);

/*4dae50 point-light direction/radius test. soften selects the original
 * optional zero-byte branch; VFX's null argument selects0. Output is angular
 * factor then distance. Coincident points use direction(1,0,0), distance1.
 * Finite inputs and nonnegative radius required; errors preserve output. */
int rf_vfx_point_light(const float position[3],const float normal[3],const float light[3],
    float radius,uint32_t soften,float out[2]);
/*4daf30 cone geometry; output angular factor, cone-axis dot, distance.
 * Same radius/fallback rules as point lights, but softened normal is
 * (direction+normal)/2. Cone bounds and falloff are applied by the caller. */
int rf_vfx_cone_light(const float position[3],const float normal[3],const float light[3],
    const float axis[3],float radius,uint32_t soften,float out[3]);


/*553ee0 edge color after light query: brightness sets a rounded minimum,
 * mesh flag10 forces white, material type2 multiplies by authored RGB. The
 * lighting input is supplied by the caller; specular/glare passes are separate.
 * Lit brightness must be finite0..1. Output may alias lighting. */
int rf_vfx_material_color(const rf_vfx_material_view *,const unsigned char lighting[3],
    float brightness,uint32_t mesh_flags,unsigned char out[3]);

int rf_vfx_texture_frame(uint32_t count,float duration,int32_t start,float speed,
    uint32_t mode,float time,uint32_t normalized,uint32_t *out);

/* Evaluate borrowed serialized tracks (0 blend,1 brightness,2 opacity).
 * Blend samples clamp before interpolation, matching the original loader.
 * Empty tracks return NOT_FOUND; invalid spans (including embedded sentinel
 * offsets) fail without changing output. No allocation or invented defaults. */
int rf_vfx_material_evaluate(const void *,uint32_t bytes,const rf_vfx_material_view *,
    uint32_t track,float effect_frame,float *out);
typedef struct rf_vfx_embedded_material_view {
    rf_vfx_material_view material;uint32_t color_word;
} rf_vfx_embedded_material_view;
/* Pre40000 embedded mesh material (53d5d1..53d98e), with inherited packed
 * mesh flags/rate and sample count. Unlike standalone records, original-map
 * strings are ordinary bitmap requests. Color word defaults0 before30011;
 * opacity samples are reserved here and supplied later by mesh frame data.
 * words47/49 are UINT32_MAX (not serialized input spans). Blend track remains
 * input-backed and is read through rf_vfx_material_sample(track0).
 * No bitmap/array allocation; errors preserve output. */
int rf_vfx_embedded_material_read(const void *,uint32_t bytes,uint32_t version,
    uint32_t mesh_flags,uint32_t samples,rf_vfx_embedded_material_view *);
/* Original53d98e..53dc17 mesh bounds/edges, before frame allocation.
 * Edges retain original44-byte layout with word10 an input byte offset
 * to checked face indices instead of pointers. Other untouched words zero.
 * Views borrow input; no allocation. Errors preserve output. */
typedef struct rf_vfx_edge_view {uint32_t words[11],bytes;} rf_vfx_edge_view;
typedef struct rf_vfx_mesh_edges {
    float center[3],radius;uint32_t flags;float legacy[2];
    uint32_t count,edge_offset,mesh_flags,bytes;
} rf_vfx_mesh_edges;
int rf_vfx_edge_read(const void *,uint32_t bytes,uint32_t faces,rf_vfx_edge_view *);
/* initial_flags is owner114; mesh_flags is packed owner88 timing flags.
 * Face-to-edge references remain indices in rf_vfx_face.words_80[1..3];
 * later owned mesh binding must validate and resolve them. */
int rf_vfx_mesh_edges_read(const void *,uint32_t bytes,uint32_t version,
    uint32_t initial_flags,uint32_t mesh_flags,uint32_t faces,rf_vfx_mesh_edges *);
typedef struct rf_vfx_frame_config {
    uint32_t version,flags,mesh_flags,vertices,faces,index;float legacy[2];
} rf_vfx_frame_config;
typedef struct rf_vfx_frame_view {
    float vectors[6],extra[2];uint32_t vertex_offset,vertex_bytes,uv_offset,uv_bytes;
    float transform[10],opacity,direction[3];uint32_t present,bytes;
} rf_vfx_frame_view;
/* Serialized frame branch53ddb8..53e05d. Presence bits:1 vertex block,
 * 2 extra floats,4 raw direction,8 UVs,16 transform,32 opacity.
 * Input-backed vertex uint16 triples and interleaved UV floats stay borrowed.
 * Absent fields zero; later frames without data inherit shared owner data.
 * Direction is serialized, BEFORE original4fab70 normalization; normalize
 * when creating its owner. Does not parse following key tracks or allocate.
 * Finite floats and bounded spans required; errors preserve output. */
int rf_vfx_frame_read(const void *,uint32_t bytes,const rf_vfx_frame_config *,rf_vfx_frame_view *);
typedef struct rf_vfx_key_tracks {
    float base[10];uint32_t counts[3],offsets[3],bytes;
} rf_vfx_key_tracks;
typedef struct rf_vfx_key {uint32_t words[10];} rf_vfx_key;
/*53e080..53e424; call only for meshes with packed flag2. Track order:
 * translation, rotation, scale. Serialized records40 bytes each. Counts
 * retain original low16 truncation. Offsets borrow input. Before3000a,
 * caller supplies seven legacy position/quaternion defaults; scale defaults1.
 * Rotation output uses original20-byte layout (remaining20 bytes zero),
 * quaternion*16383 truncated to low16, five floats truncated to low8.
 * Other tracks retain40 bytes. Finite/range/span guards preserve output. */
int rf_vfx_key_tracks_read(const void *,uint32_t bytes,uint32_t version,
    const float *legacy_base7,rf_vfx_key_tracks *);
int rf_vfx_key_read(const void *,uint32_t bytes,uint32_t track,rf_vfx_key *);
typedef struct rf_vfx_mesh {
    rf_vfx_mesh_prefix prefix;rf_vfx_mesh_edges edges;rf_vfx_key_tracks keys;
    uint32_t version,materials,material_offset,bytes,allocated_bytes;
    rf_vfx_frame_view *frames;unsigned char *data;
} rf_vfx_mesh;
/* Own one complete SFXO payload plus frame views in a single allocation.
 * Budget includes owner, views and retained payload; excludes caller input,
 * stack/allocator overhead and future bitmaps. out must point to NULL.
 * Validate local material/edge references and external material IDs against
 * global_materials. Frames and key spans become offsets into owned data.
 * Source may be released on success. No bitmap, normalization or playback.
 * Failed opens leave out NULL; close is repeatable. */
int rf_vfx_mesh_open(const void *,uint32_t bytes,uint32_t version,
    uint32_t global_materials,const float *legacy_base7,uint32_t budget,rf_vfx_mesh **);
void rf_vfx_mesh_close(rf_vfx_mesh **);
/* Pre40000 mesh-local material tracks:0 blend,1 scalar brightness,2 frame
 * opacity. Uses retained mesh data; no allocation. Newer global material
 * references return NOT_FOUND for resolution by the effect owner. Errors
 * preserve output; empty/missing tracks return NOT_FOUND. */
int rf_vfx_mesh_material_evaluate(const rf_vfx_mesh *,uint32_t material,uint32_t track,
    float effect_frame,float *out);
typedef struct rf_vfx_frame_cursor {
    float position,fraction;uint32_t first,second,active;
} rf_vfx_frame_cursor;
/*53f060..53f12f. effect_frame uses original15Hz time units; mesh rate is
 * timing.flags>>2. Inclusive end gate; safe indices clamp terminal samples
 * to the last frame. Flag2 suppresses interpolation fraction. Zero samples
 * and nonfinite/overflowing inputs fail without modifying output. */
int rf_vfx_frame_select(const rf_vfx_mesh_timing *,uint32_t flags,float effect_frame,rf_vfx_frame_cursor *);
/*53cca0: signed16 components multiply scales, round to float, then add
 * origin. vectors stores origin[3],scale[3]. No pose/parent transform. */
int rf_vfx_vertex_decode(const void *,uint32_t bytes,const float vectors[6],float out[3]);
/* Read a dequantized vertex from owned mesh data, selecting shared frame0
 * unless mesh flag4 enables per-frame vertices. No interpolation/transform. */
int rf_vfx_mesh_vertex(const rf_vfx_mesh *,uint32_t frame,uint32_t vertex,float out[3]);
/*54010a..5402fa UV selection arithmetic, one face in u[3],v[3] layout.
 * Copy first when interpolate0; otherwise blend using the original extended
 * precision complement/products before final float rounding. */
int rf_vfx_uv_sample(const float first[6],const float second[6],float fraction,
    int interpolate,float out[6]);
/* Resolve legacy face UVs, shared frame0, animated frames or terminal copy
 * from owned input. Inactive cursor returns NOT_FOUND without changing out.
 * Cursor must come from this mesh's timing; no material UV transform here. */
int rf_vfx_mesh_uv(const rf_vfx_mesh *,const rf_vfx_frame_cursor *,uint32_t face,float out[6]);
typedef struct rf_vfx_morph_sample {float center[3],extra[2],vertex[3];} rf_vfx_morph_sample;
/* Flag4 vertex-animation branch53f7c3..53f9ab and terminal53f13d..53f23d.
 * Frame arrays contain origin[3],scale[3],extra[2]; vertex records are6 bytes.
 * Position vector products round before addition; extras round after sum.
 * No transformation/key animation or parent pose; errors preserve output. */
int rf_vfx_morph_read(const float first[8],const void *first_vertex,
    const float second[8],const void *second_vertex,float fraction,int interpolate,rf_vfx_morph_sample *);
/* Only vertex-animated meshes; non-flag4 or inactive cursors return NOT_FOUND.
 * Resolve owned frame spans and terminal copy without allocation. */
int rf_vfx_mesh_morph(const rf_vfx_mesh *,const rf_vfx_frame_cursor *,uint32_t vertex,rf_vfx_morph_sample *);
/* Original569f70/56a3f0 and cubic56a070/569d30. Serialized40-byte
 * translation/scale keys: signed time, position, incoming/outgoing controls.
 * Nondecreasing time keys required; empty track returns zero, matching both
 * original helpers. Callers supply base/default scale when no scale keys.
 * Endpoint copies and sequential float rounding preserved. No allocation. */
int rf_vfx_vector_key_sample(const void *,uint32_t bytes,uint32_t count,int32_t time,float out[3]);
/* track0 translation or2 scale; only packed-flag2 meshes. Integer key time
 * must already be computed by the animation caller. Rotation is separate. */
int rf_vfx_mesh_vector_key(const rf_vfx_mesh *,uint32_t track,int32_t time,float out[3]);
/*56a250/56a330 selection/easing using shared51a000/417e90 primitives.
 * Input is serialized40-byte rotation keys, with checked low-byte easing
 * controls (incoming15, outgoing16 in converted20-byte records). Empty
 * tracks return identity; singleton safely decodes directly. Nondecreasing
 * times and nonnegative easing required; errors preserve output. */
int rf_vfx_rotation_key_sample(const void *,uint32_t bytes,uint32_t count,int32_t time,float out[4]);
int rf_vfx_mesh_rotation_key(const rf_vfx_mesh *,int32_t time,float out[4]);
/*53f060 transform stages: position[3], quaternion[4], scale[3].
 * Scale, unnormalized5194c0 rotation, then translation; each stage rounds
 * separately. No key selection, interpolation or parent transform here.
 * Input/output may alias; failures preserve output. */
int rf_vfx_transform_point(const float transform[10],const float point[3],float out[3]);
/* Non-keyed transform animation53fd10/53f5c4, before parent processing.
 * Frame origin/scale/extra[8], packed vertex6; extra output zero if disabled. */
int rf_vfx_transform_sample(const float frame[8],const void *vertex,const float first[10],const float second[10],float fraction,int interpolate,uint32_t flags,rf_vfx_morph_sample *out);
int rf_vfx_mesh_transform(const rf_vfx_mesh *,const rf_vfx_frame_cursor *,uint32_t vertex,rf_vfx_morph_sample *out);
/* Resolved keyed transform: authored base followed by sampled key pose.
 * Same frame/vertex layout as transform_sample; disabled extras return zero. */
int rf_vfx_keyed_sample(const float frame[8],const void *vertex,const float base[10],const float key[10],uint32_t flags,rf_vfx_morph_sample *out);
/*53f9b7: frame/15 rounded to float; truncate each time*30*160 before subtracting. */
int rf_vfx_key_time(float effect_frame,float start_seconds,int32_t *out);
/* Owned keyed geometry at an already converted key time; active cursor
 * selection is the caller responsibility. Missing legacy fallbacks reject. */
int rf_vfx_mesh_keyed(const rf_vfx_mesh *,int32_t time,uint32_t vertex,rf_vfx_morph_sample *out);
/*53f060 geometry dispatch before UV/parent stages. Inactive returns
 * NOT_FOUND; all failures preserve output. No allocation or persistent state. */
int rf_vfx_mesh_sample(const rf_vfx_mesh *,float effect_frame,uint32_t vertex,rf_vfx_morph_sample *out);
typedef struct rf_vfx_instance {const rf_vfx_mesh *mesh;float *vertices,*uv;float center[3],extra[2];uint32_t active,allocated_bytes;} rf_vfx_instance;
/* Persistent53cde0 geometry/UV ownership, single allocation under budget.
 * Nonempty vertex mesh is borrowed and must outlive instance. Empty output required. */
int rf_vfx_instance_open(const rf_vfx_mesh *,uint32_t budget,rf_vfx_instance **);
void rf_vfx_instance_close(rf_vfx_instance **);
/* Local geometry only: no parent/material/draw. On failure/inactivity active
 * becomes0; buffers may contain partial work and must not be rendered. */
int rf_vfx_instance_update(rf_vfx_instance *,float effect_frame);
/*559f50 uncached face normal: (b-a) cross (c-b), then4faaf0.
 * Reject degenerate/nonfinite geometry without changing output. */
int rf_vfx_face_normal(const float vertices[9],float out[3]);
typedef struct rf_vfx_sort_record {float key[3];uint32_t item;} rf_vfx_sort_record;
/*53c840/53c950 descending gap sort; extended comparison checks all three
 * fields with original epsilon before falling back to key0. In-place, no
 * allocation; validates finite keys before mutation. Equal order not stable. */
int rf_vfx_sort(rf_vfx_sort_record *,uint32_t count,uint32_t extended);
/*554b0f depth-list append after culling: material*61 plus farthest depth.
 * Preserve destination key1/key2 as original; caller initializes list storage.
 * Finite depths required. Full/invalid list leaves records/count unchanged. */
int rf_vfx_face_append(const float depth[3],int32_t material,uint32_t item,rf_vfx_sort_record *records,uint32_t capacity,uint32_t *count);
/*5478f0 facing: perspective dot(origin-point,normal)>0; flat
 * dot(forward,normal)<=0. Finite inputs required, output preserved on error. */
int rf_vfx_face_facing(const float normal[3],const float point[3],const float origin[3],const float forward[3],uint32_t perspective,uint32_t *out);
typedef struct rf_vfx_face_input {float vertices[9],depth[3];uint32_t clip[3];float origin[3],forward[3];uint32_t perspective;int32_t material;} rf_vfx_face_input;
typedef struct rf_vfx_face_output {float normal[3],depth;uint32_t visible;} rf_vfx_face_output;
/*554a80 with already projected vertices: clip reject, uncached normal,
 * facing and biased depth. No projection cache or edge-cache mutation.
 * Rejected faces have visible0; errors preserve output. */
int rf_vfx_face_prepare(const rf_vfx_face_input *,rf_vfx_face_output *);
/*5402fa direct-parent branch: row-major basis9 then translation3.
 * Transform center/vertex, preserve extra bounds; no tag pose resolution.
 * Supports in-place output; errors preserve output. */
int rf_vfx_parent_sample(const rf_vfx_morph_sample *,const float parent[12],rf_vfx_morph_sample *out);
/*540365 skeletal tag branch with already evaluated bone matrices.
 * Reuses503230 bone query; virtual tags/lazy pose advancement are external. */
int rf_vfx_bone_parent_sample(const rf_vfx_morph_sample *,const float (*pose)[12],uint32_t count,int32_t index,rf_vfx_morph_sample *out);
typedef struct rf_vfx_chunk {uint32_t type,offset,bytes;} rf_vfx_chunk;
typedef struct rf_vfx_directory {
    rf_vpp *archive;rf_vpp_entry entry;rf_vfx_header header;
    rf_vfx_chunk *chunks;uint32_t count,allocated_bytes;
} rf_vfx_directory;
/* Stream a bounded directory: record size includes its four-byte size word,
 * excludes type. Stored ranges identify payload only. Keeps all record types
 * for later semantic decoding, including unknown types; does not emulate the
 * original unknown-record skip path. Header counts are not yet reconciled
 * with decoded objects. Archive is borrowed and must remain open/unchanged.
 * Budget includes owner+directory, excludes stack/archive/allocator overhead.
 * Empty owner required; two read-only passes; errors preserve output. */
int rf_vfx_directory_open(rf_vpp *,const char *name,uint32_t budget,rf_vfx_directory *);
/* Read within a single indexed payload; no reads into neighboring records. */
int rf_vfx_chunk_read(const rf_vfx_directory *,uint32_t index,uint32_t offset,void *,uint32_t bytes);
void rf_vfx_directory_close(rf_vfx_directory *);
/* Retained version0x40006 DMMY marker: nameZ,parentZ, opaque flag byte,
 * seven-float base pose, sample count and seven-float poses. No interpolation,
 * attachment evaluation or inferred flag semantics. One allocation; finite
 * floats and exact payload length required. Errors preserve output. */
typedef struct rf_vfx_dummy {
    char name[65],parent[65];uint32_t flag,count,allocated_bytes;
    float base[7];float *poses; /* count consecutive seven-float samples. */
} rf_vfx_dummy;
int rf_vfx_dummy_open(const void *,uint32_t,uint32_t,uint32_t,rf_vfx_dummy **);
void rf_vfx_dummy_close(rf_vfx_dummy **);
/* Bounded VFX composition for live projectile/cockpit presentation.
 * Owns up to96 decoded meshes and mutable geometry instances; archives may
 * close after success. Version4 also owns its global MATL bank and validates
 * mesh material references against its count. Version0x40006 additionally
 * retains up to32 DMMY markers; these and meshes must be Scene Root children
 * when DMMY exists because parent-chain evaluation is not implemented.
 * Legacy SFXO-only loading is preserved. No textures or rendering yet.
 * Rejects unsupported record types/versions rather than omitting content.
 * Budget covers retained owners, temporary chunk and directory accounting. */
enum { RF_VFX_ASSET_MESH_CAPACITY=96, RF_VFX_ASSET_DUMMY_CAPACITY=32 };
typedef struct rf_vfx_geometry_asset {
    rf_vfx_mesh *meshes[RF_VFX_ASSET_MESH_CAPACITY];rf_vfx_instance *instances[RF_VFX_ASSET_MESH_CAPACITY];
    uint32_t count,resident_bytes,peak_bytes,version;
    struct rf_vfx_material_bank *material_bank; /* Owned global MATL bank; NULL for legacy. */
    rf_vfx_dummy *dummies[RF_VFX_ASSET_DUMMY_CAPACITY];uint32_t dummy_count;
} rf_vfx_geometry_asset;
int rf_vfx_geometry_asset_open(rf_vpp *,const char *,uint32_t,rf_vfx_geometry_asset **);
void rf_vfx_geometry_asset_close(rf_vfx_geometry_asset **);

/* Retained standalone MATL records in directory order. One allocation owns
 * views and raw arrays; directory/archive can close after success. Array offsets
 * are rebased into data. Budget includes owner/views/payload, not allocator
 * overhead. Does not reconcile header counts or allocate bitmap resources. */
typedef struct rf_vfx_material_bank {
    uint32_t count,bytes,allocated_bytes;rf_vfx_material_view *views;unsigned char *data;
} rf_vfx_material_bank;
int rf_vfx_material_bank_open(const rf_vfx_directory *,uint32_t budget,rf_vfx_material_bank **);
void rf_vfx_material_bank_close(rf_vfx_material_bank **);
/* Resolve mesh-local indices through global IDs for newer meshes; older meshes
 * use embedded tracks. The bank is required only for global references. */
int rf_vfx_mesh_material_sample(const rf_vfx_mesh *,const rf_vfx_material_bank *,
    uint32_t material,uint32_t track,float effect_frame,float *out);



/* Original 4c1d00 scans all 64 vclip name slots; for ASCII names, returns
 * the first match. Empty/unknown names return -1. Names are NUL-terminated;
 * null slots represent unused empty names. Caller owns definition storage. */
int rf_vclip_name_lookup(const char *const names[64],const char *name);
typedef struct rf_particle_text_flags {
    unsigned emitter,particle,secondary;
} rf_particle_text_flags;
/* Original 497590 flag-string spans: case-insensitive ASCII substring matching.
 * Boolean and packed numeric fields are applied separately by the loader.
 * Both strings must be NUL-terminated; NULL arguments preserve output. */
int rf_particle_flags_read(const char *emitter,const char *particle,rf_particle_text_flags *result);
/* Original 497afe..497ba2: optional bounciness, stickiness, swirliness,
 * damage_factor values in that order. Presence bits 0..3 select fields;
 * each low nibble is ORed into existing flags, without clamping or clearing.
 * NULL arguments return RF_RANGE without modifying flags. */
int rf_particle_flags_pack(rf_particle_text_flags *flags,unsigned present,const int values[4]);
typedef struct rf_particle_cycle {
    float on_time,on_variance,off_time,off_variance;
} rf_particle_cycle;
/* 496f60/504db0: consume one CRT draw, use draw/32768, select on/off
 * timings by nonzero low byte, then clamp rounded duration to 0.1 seconds.
 * Finite authored timing domain. Errors preserve RNG and output. */
int rf_particle_cycle_duration(const rf_particle_cycle *cycle,unsigned enabled,
    rf_random_state *random,float *duration);
typedef struct rf_particle_emitter_clock {
    uint32_t flags,enabled;float elapsed,duration;
} rf_particle_emitter_clock;
typedef struct rf_particle_emitter_actions {uint32_t toggled,timer_checked,emit;} rf_particle_emitter_actions;
/* 4972f0 timing/emission decision, before parent attachment update. Supplied
 * timer_due is the result of the original timer query; continuous emitters
 * bypass it. Finite clock domain. Global enable and enabled use low bytes.
 * One toggle at most per update, discarding excess elapsed time. No emission
 * callback runs here; RNG advances only for a new phase. Errors preserve all
 * outputs/state. Parent motion, spawn timer reset and particles are separate. */
int rf_particle_emitter_tick(const rf_particle_cycle *cycle,uint32_t global_enabled,float dt,
    uint32_t timer_due,rf_random_state *random,rf_particle_emitter_clock *clock,
    rf_particle_emitter_actions *actions);
/* 49771b..4977c3: boolean low bytes must equal one. ORs emitter bits;
 * disabled alternation writes 1,0,1,0. Authored timing may alias output.
 * All pointers required; NULL arguments preserve outputs. */
int rf_particle_cycle_read(rf_particle_text_flags *flags,unsigned initially_on,
    unsigned alternate,const rf_particle_cycle *authored,rf_particle_cycle *result);
#include "rf/timer.h"
typedef struct rf_particle_definition {
    float position[3],direction[3]; /* Authored direction, before normalization. */
    float direction_random,min_velocity,max_velocity,spawn_radius;
    float min_spawn_delay,max_spawn_delay,min_life,max_life,min_radius,max_radius;
    float growth,acceleration,gravity_scale;
    rf_particle_cycle cycle;
    rf_particle_text_flags flags;
    char bitmap[64]; /* Owned filename; resource loading is separate. */
    uint8_t color[4],color_destination[4]; /* Authored RGBA components. */
    float age_to_finish_vbm;
    uint32_t has_age_to_finish_vbm;
} rf_particle_definition;
/* Bounded authored particle block ($pos through its last particle field).
 * No allocation; rejects unknown/duplicate fields, malformed or nonfinite
 * values and missing required fields. Output preserved on failure.
 * Accepts installed table labels with spaces/underscores, // comments.
 * This metadata reader is not the original general parser or resource loader.
 * Absent age is explicitly marked; no original runtime default is assumed. */
int rf_particle_definition_read(const void *text,uint32_t bytes,rf_particle_definition *result);
/* Prepare the authored direction through original 4faaf0 normalization.
 * Copies all other metadata unchanged; supports in-place preparation.
 * Zero/nonfinite vectors retain original IEEE NaN behavior, not a fallback
 * direction. No bitmap resolution, allocation or emitter creation. */
int rf_particle_definition_prepare(const rf_particle_definition *authored,
    rf_particle_definition *result);
/* Runtime spawn packet recovered from 496840. Resource/room/emitter values
 * are caller-owned 32-bit handles, never host pointers. copied_48 semantics
 * remain unknown and are deliberately preserved without interpretation. */
/* Original 4fadb0 local +Z cone sampler. cosine_min must be in [-1,1].
 * Two CRT draws even for a zero-angle cone; caller rotates to world direction.
 * Errors preserve both output and RNG. This is not emitter execution. */
int rf_particle_cone_sample(float cosine_min,rf_random_state *random,float direction[3]);
/* Original 4fae00: 4fcfa0 basis, local sampler, then 4facb0 rotation.
 * Preserves the original near-vertical snap and nonunit-axis behavior; caller
 * supplies the resolved emitter direction. Errors preserve output and RNG. */
int rf_particle_cone_oriented(const float axis[3],float cosine_min,
    rf_random_state *random,float direction[3]);

typedef struct rf_particle_spawn {
    float position[3],velocity[3],radius,growth,acceleration,gravity_scale,life;
    uint32_t bitmap,frame_count,color,color_destination,flags,secondary;
    float age_to_finish_vbm;
    uint32_t copied_48;
} rf_particle_spawn;
/*42e3d0 single blood billboard. Resolved bitmap/frame count supplied by caller.
 * Radius=sqrt(damage)*float0.05; life0.5, stationary gray particle. Unwritten
 * original stack fields are zeroed explicitly. Does not emit the accompanying
 * authored bloodsplat burst. Errors preserve output. */
int rf_particle_blood_prepare(const float position[3],float damage,uint32_t bitmap,
    uint32_t frame_count,rf_particle_spawn *result);
/* Authored bloodsplat burst subset of4c1bac..4c1cc4: unit +Z direction,
 * zero authored offset/spawn radius and no projected velocity flag. One drop
 * consumes five draws; allocation remains separate and may fail afterward.
 * Caller supplies resolved bitmap; errors preserve RNG/output. */
int rf_particle_blood_drop_prepare(const rf_particle_definition *definition,
    const float position[3],uint32_t bitmap,rf_random_state *random,rf_particle_spawn *result);
typedef struct rf_particle {
    uint32_t next,previous,owner;
    float position[3],velocity[3],age;
    uint32_t color,color_destination,color_current;
    float life,radius,growth,acceleration,gravity;
    uint32_t bitmap;
    uint16_t frame_count,secondary;
    uint8_t pool,reserved_51[3];
    float orientation;
    uint32_t flags;
    float age_to_finish_vbm;
    uint32_t copied_48,room,emitter;
    float previous_position[3];
} rf_particle;
/* Particles of an emitter that "damages" burn who they touch (49542f..4955f0,
 * 494d40). Of one list only each 16th that has not burned anyone yet is tried
 * in an update; turn counts them from 0. Returns whether it is this one's. */
enum {RF_PARTICLE_DAMAGES=1,RF_PARTICLE_SPENT=2,RF_PARTICLE_FIRE_DAMAGE=8};
uint32_t rf_particle_burn_turn(const rf_particle *particle,uint32_t *turn,float *amount);
typedef struct rf_particle_burn_target {
    uint32_t handle,material,immune,shielded; /* immune: hidden, dead, invulnerable or in a room that isn't drawn */
    float position[3],radius,armor,forward[3];
} rf_particle_burn_target;
uint32_t rf_particle_burns(const rf_particle *particle,float amount,const rf_particle_burn_target *target);
/* 496840 record initialization after a free node has been obtained. Preserves
 * list links and untouched bytes. Pool 0/1 only; caller supplies resolved
 * handles. No allocation, linking or count mutation. Null/invalid arguments
 * preserve output/RNG. Source and output must not overlap. */
int rf_particle_initialize(const rf_particle_spawn *spawn,uint32_t pool,
    uint32_t owner,uint32_t room,uint32_t emitter,rf_random_state *random,
    rf_particle *particle);

/* 494baf..494c8f frame selection, before bitmap binding/drawing. Returns a
 * zero-based frame; original signed frame counts <=1 select zero. Finite,
 * nonnegative age and valid positive denominators required for animation.
 * Unsupported conversion range preserves output. No resource access. */
int rf_particle_frame_index(const rf_particle *particle,uint32_t *frame);

typedef struct rf_particle_billboard_vertex {float position[3],uv[2];} rf_particle_billboard_vertex;
/*555b80 world beam quad before518360 transform and5159a0 submission.
 * Camera-facing side from normalized axis cross normalized camera-midpoint.
 * Original zero-length normalization falls back to +X. Finite inputs/output;
 * errors preserve vertices. No projection, clipping or graphics state. */
int rf_volume_beam_build(const float camera[3],const float end[3],const float start[3],
    float width,rf_particle_billboard_vertex vertices[4]);
/* Original5590f0 world quad before558d40. kind:0 rejected,1 billboard
 * fallback,2 quad. Camera/forward are original world camera and third view
 * row. Only kind2 writes vertices. Finite inputs required; errors preserve outputs. */
int rf_corona_oriented_build(const float camera[3],const float forward[3],
    const float first[3],const float second[3],float size,
    rf_particle_billboard_vertex vertices[4],uint32_t *kind);
/* 558e30 world-space stretched diamond, before 558d40 transform/submission.
 * forward is the original view matrix third row. Previous-current displacement
 * squared below 0.001 requests the ordinary zero-angle billboard fallback.
 * Finite input and nonnegative radius required; errors preserve outputs. */
int rf_particle_stretch_build(const float position[3],const float previous[3],
    const float forward[3],float radius,rf_particle_billboard_vertex out[4],uint32_t *fallback);
/* 5552a0..555483 camera-space quad before clipping/depth bias. Positive bitmap
 * dimensions; finite center/angle/radius/scales and nonnegative radius. Output
 * follows original polygon submission order. Caller supplies camera scale.
 * No projection, clipping, blending or velocity-stretch path here. */
int rf_particle_billboard_build(const float center[3],float angle,float radius,
    uint32_t width,uint32_t height,const float scale[2],rf_particle_billboard_vertex out[4]);

typedef struct rf_particle_clip_environment {
    uint32_t enabled,depth_enabled,far_enabled;
    float far_distance;
} rf_particle_clip_environment;
typedef struct rf_particle_clipped_vertex {rf_particle_billboard_vertex vertex;uint32_t clip;} rf_particle_clipped_vertex;
typedef struct rf_particle_billboard_packet {
    rf_particle_clipped_vertex vertices[4];
    float depth;
    uint32_t clip_and,clip_or;
} rf_particle_billboard_packet;
/* 555230 through corner classification: original 5475d0 clip masks and
 * 518660 radius-dependent submission depth. Center is already camera-space.
 * Output retains unbiased corner Z for clipping/projection; depth is applied
 * only afterward. clip_and != 0 rejects the whole quad; clip_or != 0 needs
 * polygon clipping when enabled. No clipped vertices, projection or drawing.
 * Finite inputs required; errors preserve output. */
int rf_particle_billboard_prepare(const float center[3],float angle,float radius,
    uint32_t width,uint32_t height,const float scale[3],
    const rf_particle_clip_environment *clip,rf_particle_billboard_packet *packet);

/* Convex billboard clipping, original 549e00/549bd0 with UV-only draw flags.
 * Input is a convex quad classified with the same clip environment, from
 * billboard_prepare or the verified box projector. Caller rejects nonzero
 * output clip_and before projection, even when output count is nonzero.
 * Fixed index arrays and a 48-slot temporary pool bound scratch storage;
 * no heap or host pointers. The original reuse order is retained.
 * Output follows original vertex order. Nonzero clip_and rejects the result.
 * Near/user planes 1/64 are not generated by billboard classification and
 * are unsupported here. Bit 128 is preserved, as in the original clipper. */
typedef struct rf_particle_clipped_polygon {
    uint32_t count;
    rf_particle_clipped_vertex vertices[12];
    float depth;
    uint32_t clip_and,clip_or;
} rf_particle_clipped_polygon;
int rf_particle_billboard_clip(const rf_particle_clip_environment *environment,
    const rf_particle_billboard_packet *packet,rf_particle_clipped_polygon *polygon);

typedef struct rf_particle_projection {
    uint32_t clamp;
    float depth_offset,half_width,half_height;
    int32_t origin_x,origin_y;
} rf_particle_projection;
typedef struct rf_particle_projected_point {
    float camera[3],screen[2],reciprocal_z;
    uint8_t clip,flags,reserved[2];
} rf_particle_projected_point;
/* 5477a0 center/corner projection. Flags 1/2 cache projected/rejected state.
 * Clamping rejects z<=0 and bounds normalized XY to [0,2]. Depth offset
 * affects reciprocal Z only above its original 20*offset threshold; screen
 * coordinates retain the unbiased reciprocal. Finite input domain, no clip
 * polygon construction or raster depth conversion. Errors preserve point. */
int rf_particle_project(const rf_particle_projection *projection,rf_particle_projected_point *point);
/* 5475d0: which sides of the view a camera-space point is beyond. */
uint32_t rf_particle_clip_code(const rf_particle_clip_environment *clip,const float position[3]);

/* 54f160 render-state tail, after cache/texture-stage handling. State/value
 * numbers retain original D3D8 encoding; backends must translate explicitly.
 * No allocation. Unknown modes preserve selector values and emit no writes
 * for that category. Caller retains GPU state for omitted writes. This does
 * not implement texture stages, mode caching, batching or GPU submission. */
/* Original startup 50be10/50be40, and selection 494c8f..494cbc. Callers
 * may supply runtime mode replacements; flag 0x2000 clears only depth mode. */
#define RF_PARTICLE_NORMAL_MODE 0x00118c42u
#define RF_PARTICLE_GLOW_MODE 0x06110c42u
/* VFX opaque textured faces reuse the bounded particle vertex path: original
 * selector encoding with blend0 and depth4 (test/write). Not a HUD mode. */
#define RF_VFX_OPAQUE_MODE ((RF_PARTICLE_NORMAL_MODE&~((31u<<15)|(31u<<20)))|(4u<<20))
/* Opaque sky backdrop: blend0, depth-test only. Xbox assigns constant far Z;
 * this is a world-only mode, never a HUD overlay. */
#define RF_SKYBOX_MODE (RF_PARTICLE_NORMAL_MODE&~(31u<<15))
/* Original50f9cd rate conversion and50f500 frame clock. Unsigned millisecond
 * subtraction wraps; output is zero-based, -1 for finished nonlooping playback.
 * Count1..255, nonnegative signed fps domain and int32 phase required. Mode2
 * preserves the original odd-remainder reversal. Errors preserve output. */
int rf_bitmap_animation_frame(uint32_t now,uint32_t started,uint32_t fps,
    uint32_t count,uint32_t loop,int32_t *frame);
uint32_t rf_particle_render_mode(uint32_t flags,uint32_t normal_mode,uint32_t glow_mode);
typedef struct rf_particle_texture_states {
    uint32_t count;
    struct {uint32_t stage,state,value;} writes[12];
} rf_particle_texture_states;
/* Original texture-source cases 1 (coronas) and 2 (particle defaults). lod_bias
 * is the raw float bit pattern passed as D3D8 MIPMAPLODBIAS. Other texture
 * sources return RF_NOT_FOUND preserving output. No GPU or cache mutation. */
int rf_particle_texture_decode(uint32_t mode,uint32_t lod_bias,rf_particle_texture_states *states);

typedef struct rf_particle_render_environment {
    uint32_t blend_caps,depth_kind,fog_enabled,fog_kind;
} rf_particle_render_environment;
typedef struct rf_particle_render_states {
    uint32_t count;
    struct {uint32_t state,value;} writes[10];
    uint32_t vertex_color,vertex_alpha,vertex_fog;
} rf_particle_render_states;
int rf_particle_render_decode(uint32_t mode,const rf_particle_render_environment *environment,
    rf_particle_render_states *states);

typedef struct rf_particle_screen_vertex {
    float camera[3],screen[2],reciprocal_z,uv[2];
} rf_particle_screen_vertex;
typedef struct rf_particle_screen_polygon {
    uint32_t count;
    rf_particle_screen_vertex vertices[12];
} rf_particle_screen_polygon;
/* 5587c0 UV-only billboard path through 551900 submission: trivial rejection,
 * optional polygon clipping, point projection, then billboard depth override.
 * A rejected polygon returns RF_OK with count zero. Invalid inputs preserve
 * output. Zero override depth retains original IEEE infinity behavior.
 * No GPU call, texture binding, color conversion or batching occurs here. */
int rf_particle_billboard_project(const rf_particle_projection *projection,
    const rf_particle_clip_environment *environment,const rf_particle_billboard_packet *packet,
    rf_particle_screen_polygon *polygon);

typedef struct rf_particle_vertex_environment {
    uint32_t rgba,vertex_color,vertex_alpha,color_transform;
    float depth_scale,reciprocal_scale,uv_scale[2],fog_scale,color_scale[3];
} rf_particle_vertex_environment;
typedef struct rf_particle_draw_vertex {
    float screen[2],depth,reciprocal_w;
    uint32_t argb,fog;
    float uv[2];
} rf_particle_draw_vertex;
/* 551900 UV-only draw flag 1: current color, optional 550780 transform,
 * original 52fc70 fog rounding, reciprocal/depth and texture scales.
 * Represents the first 32 written bytes of the original 40-byte GPU record;
 * unused secondary UVs are excluded. No upload or renderer state changes. */
int rf_particle_vertex_encode(const rf_particle_vertex_environment *environment,
    const rf_particle_screen_vertex *vertex,rf_particle_draw_vertex *output);

typedef struct rf_effect_switch {
    uint8_t enabled,reserved[3]; /* Original +140; reserved bytes preserved. */
    int32_t started; /* +154 deadline. */
} rf_effect_switch;
typedef struct rf_effect_pair {
    rf_effect_switch *objects[2][2]; /* Default / override pair. */
} rf_effect_pair;
/* 48f130 with 4973b0/4973d0. Nonzero low byte of override selects pair 1.
 * Both objects must exist or neither is changed. enabled is an int boolean;
 * enabling stamps now only when the object's byte was not exactly one.
 * Disabling leaves timestamps intact. Table ownership/rendering are separate.
 * Bounds checks reject original out-of-table indices. */
int rf_effect_set_enabled(rf_effect_pair *pairs,uint32_t count,int32_t index,
    uint32_t override_mode,int32_t enabled,int32_t now_ms);
/* 4980f0: the specks that drift around an eye under water, in rooms whose
 * liquid has plankton. They live in a box of 6.6 units around the eye; one
 * that leaves it returns on a face 6 units away. */
#define RF_PLANKTON_COUNT 1024u
typedef struct rf_plankton_mote {float position[3],velocity[3],radius;unsigned char color[4];} rf_plankton_mote; /* r,g,b,a */
struct rf_physics_force_region;
void rf_plankton_start(rf_plankton_mote *motes,uint32_t count,rf_random_state *random);
/* The water's own push, and after how long to choose another. */
int rf_plankton_drift(rf_random_state *random,float drift[3],uint32_t *milliseconds);
/* Moves one speck. Returns 1 when it is ahead, under the surface and bright
 * enough to draw, with its color's alpha set. */
uint32_t rf_plankton_step(rf_plankton_mote *mote,const float eye[3],const float forward[3],float surface_y,const float drift[3],
    const struct rf_physics_force_region *regions,uint32_t region_count,float seconds,rf_random_state *random);
#endif
