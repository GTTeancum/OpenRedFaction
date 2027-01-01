#ifndef RF_EYE_H
#define RF_EYE_H
#include "rf/vpp.h"
#include "rf/random.h"
#include "rf/physics.h"
typedef struct rf_eye_input {
    float position[3], orientation[3][3], standing_offset[3], crouching_offset[3];
    uint32_t flags;
    int32_t eye_tag, current_state, previous_state;
    float transition_duration, transition_elapsed;
} rf_eye_input;
/* Reconstructs the non-linked branch of RF.exe 0x4194e0. Caller supplies
 * entity/model data; RF_NOT_FOUND means the animated eye-tag branch is needed.
 * State ids 8/9/10 select crouching; transitions are not clamped. */
int rf_eye_position(const rf_eye_input *input, float result[3]);
typedef struct rf_first_person_pose {
    float position[3],body_orientation[3][3],eye_orientation[3][3];
} rf_first_person_pose;
/* 40d88c..40d8be: camera pose before 40db70 effects and 48a190 commit.
 * Copies distinct body/eye orientations. Caller supplies the computed eye;
 * this does not derive an eye height, resolve a player handle or apply effects.
 * Finite inputs only; errors preserve output, input/output may alias. */
int rf_first_person_pose_copy(const float eye[3],const float body_orientation[3][3],
    const float eye_orientation[3][3],rf_first_person_pose *result);
typedef struct rf_camera_effect_state {float strength,duration;int32_t deadline;} rf_camera_effect_state;
/* Resolved player portion of 416450/50cc40: packed bytes at player+10d0,
 * full alpha word at +10d4. 4a7520 supplies (255,0,0,128) for damage.
 * This sets state only; flash decay, compositing and player lifetime are separate. */
typedef struct rf_screen_flash {uint8_t rgba[4];uint32_t alpha;} rf_screen_flash;
/* 4a34e5..4a3523 player construction: black RGBA with byte alpha255,
 * independent full alpha0 (inactive). This is not the setter with alpha0. */
int rf_screen_flash_reset(rf_screen_flash *state);
int rf_screen_flash_set(rf_screen_flash *state,uint32_t red,uint32_t green,uint32_t blue,uint32_t alpha);
/* 4163c0 state/draw decision: positive signed alpha draws BEFORE decay.
 * draw is a color snapshot (its alpha byte comes from the current full word),
 * active=0 preserves draw. Low-byte freeze suppresses decay but not drawing.
 * Caller composites the snapshot as a full-viewport rectangle. Nonnegative
 * finite frame_seconds required; errors preserve all outputs. */
int rf_screen_flash_step(rf_screen_flash *state,float frame_seconds,uint32_t freeze,
    rf_screen_flash *draw,uint32_t *active);
/* Damage direction arrows. 43a1c0: a side marked in flag bits 13..16 (front,
 * left, back, right) goes to full, the rest fall at one a second, and the marks
 * are spent. 50d570: corner k of a width x height picture turned clockwise. */
void rf_damage_direction_step(float level[4],uint32_t *flags,float frame_seconds);
void rf_damage_direction_corner(const float centre[2],float width,float height,float radians,
    uint32_t corner,float screen[2]);
/* Resolved actor portion of 40e0b0: stores strength/duration and sets deadline
 * from trunc(duration*1000). Signed duration supported within one timer period.
 * Caller resolves view/player/actor ownership. Errors preserve state. */
int rf_camera_effect_start(rf_camera_effect_state *state,float strength,float duration,int32_t now_ms);
/* 41d980 per-player reset: deadline=now, not disabled (-1). */
int rf_camera_effect_reset(rf_camera_effect_state *state,int32_t now_ms);
/* 40db70 before 4fae00/4fc960. Returns the cone cosine from PRE-decay strength.
 * Active effects decay strength by original binary32 factor when <1000ms
 * remain. Expired effects preserve cosine and state. No random direction or
 * orientation rebuild is performed here. Errors preserve every output. */
int rf_camera_effect_step(rf_camera_effect_state *state,int32_t now_ms,float *cosine,uint32_t *active);
/* Complete resolved-entity 40db70 effect, including 4fae00 and 4fc960.
 * draw0/draw1 are the two original rand() outputs (0..32767), used only if
 * active. This does not own or advance a global RNG. Orientation is row-major
 * right/up/forward. Finite inputs required; nonfinite/degenerate generated
 * forward is a port error.
 * Errors preserve state/orientation/active. Expired effects ignore draws. */
int rf_camera_effect_apply(rf_camera_effect_state *state,int32_t now_ms,
    uint32_t draw0,uint32_t draw1,float orientation[9],uint32_t *active);
/* State-owning adapter: exactly two draws when active, none when expired.
 * Caller supplies the same stream used by other original-thread consumers.
 * No seed choice is inferred. Errors preserve state, RNG, orientation, active. */
int rf_camera_effect_apply_random(rf_camera_effect_state *state,int32_t now_ms,
    rf_random_state *random,float orientation[9],uint32_t *active);
/* Scalar portion of 49de50 through 49dfcd. Radians; positive finite dt.
 * Pending pitch/yaw are consumed; rotation command is cleared. Body pitch/
 * roll and eye yaw/roll are reset. Matrix rebuild and physics commit are caller
 * work; this API does not implement mouse/controller acquisition. */
typedef struct rf_look_state {
    float command[3],pending_pitch,pending_yaw;
    float body_angles[3],eye_angles[3],angular_velocity[3];
} rf_look_state;
int rf_look_update(rf_look_state *state,float angular_speed,float dt);
typedef struct rf_spawn_look_angles {float body[3],eye[3];} rf_spawn_look_angles;
typedef struct rf_eye_angle_state {
    float vector_870[3],angles_87c[3],delta_888[3],offset_894[3];
    float minimum_1434[3],maximum_1440[3];
} rf_eye_angle_state;
/* Full49cf40 with class724 predicate42d7b0. Flags401200 enable exp(-3*dt)
 * offset decay, vector870 addition and offset Y reset. Always add delta888,
 * clamp each eye angle, then wrap by at most one turn. Reversed limits retain
 * original ordered comparisons. Finite reached inputs; dt nonnegative when
 * decay is active. Errors preserve state. No matrix rebuild or allocation. */
int rf_eye_angles_step(rf_eye_angle_state *state,uint32_t class_flags,float dt);
/*49fe7a..49feb3: copy physics orientation, rotate up about right by pitch,
 * rebuild forward, then rotate up about forward by roll and rebuild right.
 * Angles include offset894+87c and offset89c+884; yaw is not applied here.
 * Finite nondegenerate axes required. Errors preserve output; alias allowed. */
int rf_eye_physics_orientation(const float body[9],const rf_eye_angle_state *state,float output[9]);
/*49d0a0 ordinary committed eye matrix: add body angles and eye87c with
 * one binary32 store per component, then use original4a0d70. Includes eye
 * yaw; finite roll is accepted but ignored by4a0d70. No eye step, offset894,
 * clamp, wrap, contact or publication. The combined-angle domain matches
 * ordinary commit, not rf_look_orientation's narrower body-angle domain.
 * Errors preserve output; output may alias either input. */
int rf_ordinary_eye_orientation(const float body_angles[3],const float eye_angles[3],float output[9]);
typedef struct rf_angular_prediction {
    float body_delta[3],next_angles[3],orientation[9],next_orientation[9],eye_delta[3];
} rf_angular_prediction;
/*49f566..49f634 after angular velocity preparation, for the ordinary branch.
 * Splits scaled velocity by descriptor refs, clamps pitch and wraps yaw/roll
 * once via49f2a0, then constructs both4a0d70 matrices. Does not commit angles,
 * change velocity or dispatch other49f3c0 branches. Positive/zero dt; current
 * angles must satisfy rf_look_orientation's domain. Errors preserve output. */
int rf_angular_predict(const float angles[3],const float velocity[3],float dt,
    const uint32_t rotation[3],rf_angular_prediction *result);
typedef struct rf_angular_velocity_state {float velocity[3],force[3];} rf_angular_velocity_state;
/* Ordinary49f485..49f565 with resolved drive predicate. Class command target
 * uses rate/acceleration exponential response; undriven uses linear damping.
 * Force is divided by mass IN PLACE, then added to velocity. Flag1000000
 * bypasses this preparation entirely. No special-mode dispatch or prediction.
 * Finite reached inputs, positive mass/rate/acceleration when used. */
int rf_angular_velocity_step(rf_angular_velocity_state *state,const float command[3],
    float rate,float acceleration,float mass,float dt,uint32_t flags,uint32_t driven);
typedef struct rf_ordinary_motion_state {
    rf_physics_body_state body;rf_eye_angle_state eye;
    float body_angles[3],published_orientation[9],eye_orientation[9];
} rf_ordinary_motion_state;
/*49d0a0 ordinary (body4000 clear) commit, after collision permits acceptance.
 * Copies predicted position, updates eye/body angles and matrices, rebuilds
 * world tensor, resets contact fraction to1 and rebuilds radius bounds.
 * Does not resolve collisions or publish object position3c. Errors preserve
 * the whole state; rigid-body branch is rejected explicitly. */
int rf_ordinary_motion_commit(rf_ordinary_motion_state *state,uint32_t class_flags,float dt);
/* Ordinary partial-contact prefix49ffd2..4a011b, fraction in [0,1).
 * Returns time remaining BEFORE contact backoff; does not publish object/eye
 * matrices or dispatch427550/49d7e0. Errors preserve state and remaining. */
int rf_ordinary_motion_partial(rf_ordinary_motion_state *state,float time,
    const uint32_t rotation[3],float *remaining);
typedef struct rf_ordinary_motion_services {
    void *context;
    int (*contact)(void *context,rf_ordinary_motion_state *state,float *time,uint32_t *decision);
    int (*response)(void *context,rf_ordinary_motion_state *state,float *time);
} rf_ordinary_motion_services;
/* Complete49fe40 ordinary branch at explicit427550/49d7e0 boundaries.
 * Callbacks see partial updates and may mutate retained state; their successful
 * effects survive later errors. Final remaining time overrides callback time.
 * No object-position publication or rigid-body branch. */
int rf_ordinary_motion_resolve(rf_ordinary_motion_state *state,float *time,
    uint32_t class_flags,float dt,const uint32_t rotation[3],const rf_ordinary_motion_services *services);
/* 422e2c..422e82: original matrix angle extraction, yaw-only body, and
 * physics-frame projection filtered by rotation reference == 1. No command
 * clearing, pose construction or factory ownership. Finite inputs required;
 * errors preserve result. Matrices are row-major right/up/forward. */
int rf_look_spawn_angles(const float orientation[9],const float physics_orientation[9],
    const uint32_t rotation[3],rf_spawn_look_angles *result);
/* Original 4a0d70 eye matrix, including 4fc500 orthogonalization.
 * Pitch within +/-pi/2, yaw within +/-2pi; finite roll accepted but ignored.
 * Errors preserve output; angles/output may alias. */
int rf_look_orientation(const float angles[3],float orientation[9]);
typedef struct rf_look_pose {
    rf_look_state state;
    float body_orientation[9],eye_orientation[9];
} rf_look_pose;
/* 49de50 through 49e02c: angle update and distinct body/eye orientation.
 * Does not commit physics or auxiliary entity vectors. Error preserves result;
 * state may point into result. */
int rf_look_update_pose(const rf_look_state *state,float angular_speed,float dt,rf_look_pose *result);
/* 438a90: the brackets around a switch the player can use. Center is where the
 * switch's middle shows, edge where .6 of its radius up and to the viewer's
 * right shows, or opposite (then mirrored is set). They swell by three pixels,
 * 7 radians a second. Eight lines, each a fifth of a side: x,y to x,y. */
void rf_switch_brackets(const float center[2],const float edge[2],uint32_t mirrored,float seconds,float lines[8][4]);
/* 439610: the box of a radio message. Its fade is at once full, and falls to
 * its target by 4/3 a second. Top is hud.tbl row 30's Y, lowered is row 36's Y
 * in any vehicle but the APC (else 0). Colors are 0xAARRGGBB of hud.tbl. */
typedef struct rf_persona_box {
    struct {int32_t x,y,width,height;uint32_t color;} rects[6]; /* behind the portrait, four edges, behind the words */
    int32_t name_center[2],text[2],image[2];uint32_t name_color,text_color; /* the portrait takes the text's */
} rf_persona_box;
float rf_persona_fade(float fade,float target,float seconds);
void rf_persona_box_layout(float fade,int32_t top,int32_t lowered,int32_t screen_width,
    uint32_t background,uint32_t message,uint32_t plain,rf_persona_box *out);
typedef struct rf_hud_persona {char name[35],display[35],image[35];} rf_hud_persona;
/* hud_personas.tbl (4391e0): $Name:, $Display Name: (may be missing), $Image:,
 * up to #End. Names over 34 characters are cut, as there. */
int rf_hud_personas_read(const void *text,uint32_t bytes,rf_hud_persona *rows,uint32_t capacity,uint32_t *count);
#endif
