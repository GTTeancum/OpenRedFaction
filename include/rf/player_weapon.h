#ifndef RF_PLAYER_WEAPON_H
#define RF_PLAYER_WEAPON_H
#include "rf/model_file.h"
#include "rf/motion_file.h"
#include "rf/material.h"
#include "rf/entity_assets.h"
/* First-pass weapon resource owner, shared by PC/Xbox. Archives can close after
 * success. Fixed50-bone/four-clip bound; no playback-time file I/O. The budget
 * conservatively includes embedded descriptors and loader scratch, not allocator overhead. */
/* The clips of a view: the four of the gameplay layout, then those that only
 * show. RUN is a state; the others are actions (5a0b00). */
#define RF_PLAYER_WEAPON_EXTRA_CLIP 65536u /* port limit for one of the latter */
enum {RF_PLAYER_WEAPON_RUN=4,RF_PLAYER_WEAPON_DRAW,RF_PLAYER_WEAPON_HOLSTER,RF_PLAYER_WEAPON_JUMP,RF_PLAYER_WEAPON_FIRE_FAIL,
    RF_PLAYER_WEAPON_IDLE_1,RF_PLAYER_WEAPON_IDLE_3=RF_PLAYER_WEAPON_IDLE_1+2,RF_PLAYER_WEAPON_CUSTOM,RF_PLAYER_WEAPON_CLIPS};
typedef struct rf_player_weapon {
    rf_model_geometry geometry;rf_model_materials materials;
    rf_model_bone bones[50];uint32_t bone_count;
    float stored[50][12];rf_motion_file clips[RF_PLAYER_WEAPON_CLIPS];void *payloads[RF_PLAYER_WEAPON_CLIPS];
    rf_motion_playback_state playback;rf_motion_playback_resource resources[RF_PLAYER_WEAPON_CLIPS];
    rf_motion_controller states;int32_t loop;uint32_t action; /* loop: the held-fire clip or -1; action: the clip played over the states, or 0 */
    float pose[50][12],prepared[50][12];uint16_t generations[50],prepared_generations[50];
    /* current: clip 1 to 3, DRAW, HOLSTER or FIRE_FAIL while it plays, else 0,
     * also during the clips that hold nothing up. clip_count: of the first four. */
    uint32_t current,initialized,resident_bytes,peak_bytes,clip_count,extra_bytes;
    /* Retained authored normal first-person placement; pose/skinning remain in
     * model space. Scene placement consumes this once, after animation. */
    float position[3],fov;
    uint32_t infrared; /* Weapon screen.tga shows the 4aeef0 infrared view. */
    /* 4aacf8..4aad20 ammo_digit_1/ammo_digit_2 tags (assault rifle clip readout);
     * ammo_digits is set only when both exist with a valid parent bone. */
    rf_model_attachment digit_tags[2];uint32_t ammo_digits;
    /* 425dab..425dc7: player rounds start at the view model's Muzzle_1 tag
     * (player+40); has_muzzle only when it exists with a valid parent bone. */
    rf_model_attachment muzzle_tag;uint32_t has_muzzle;
    /* 4c8ca0 (cached at info+0x518): the view model's "weapon" tag, where
     * 4abd12..4abd89 draws the remote charge held in the hand. */
    rf_model_attachment weapon_tag;uint32_t has_weapon_tag;
    /* 4c8c30, 4c8dc0: shell_eject_1, shell_eject_2, clip_eject_1 (else the first). */
    rf_model_attachment eject_tag[3];uint32_t has_eject_tag[3];
    /* fork_1 (4abe07), thruster_1 (4c8d60) or pilot_light_1 (4ab9bf); cart_1 (4abe1d). */
    rf_model_attachment effect_tag[2];uint32_t has_effect_tag[2];
} rf_player_weapon;
int rf_player_weapon_open_view(rf_vpp *meshes,rf_vpp *motions,rf_vpp *maps,uint32_t map_count,
    const rf_weapon_view_definition *definition,uint32_t budget,rf_player_weapon **result);
/* Compatibility pistol entry point; live scene uses the table definition. */
int rf_player_weapon_open(rf_vpp *meshes,rf_vpp *motions,rf_vpp *maps,uint32_t map_count,
    uint32_t budget,rf_player_weapon **result);
/* Gameplay-only resource receipt. Validates actual model bones (at most50),
 * then each authored state's motion header, skeleton-sized tracks and keys.
 * Scratch owns one model/bone workspace, freed before sequential motion loads;
 * every motion payload is freed before loading the next. Budget counts owned
 * heap scratch, excluding fixed stack/archive/allocator overhead. No geometry,
 * materials, playback or retained pose/resources. Empty no-FP metadata succeeds
 * with mask0; otherwise success sets all authored-state bits. Errors preserve
 * valid_mask. This does not change the renderer's four-slot action layout. */
int rf_player_weapon_state_validate(rf_vpp *meshes,rf_vpp *motions,
    const rf_weapon_fp_state_definition *definition,uint32_t budget,uint32_t *valid_mask);
/* 4aa3a0 after 41a830: the state of the player's own weapon. Logical states are
 * 0 idle, 1 run, 2 loop_fire. Anything but 2 asks for 0 first, so a steady run
 * swings between idle and run every .4 s, which is the bob. */
typedef struct rf_player_weapon_motion {
    uint32_t firing,running; /* 41a830; 429ff0 or 40a130 */
    float command[3];        /* entity+714 */
} rf_player_weapon_motion;
int rf_player_weapon_choose(rf_motion_controller *controller,const int32_t motions[23],const rf_player_weapon_motion *motion);
/* One frame, as 4aa230 and 4a9380 do it: idle, run and held fire are states
 * that change over .2 s; an action starts over them at once, in place of any
 * other, and ends by itself. request -1 goes on, 0 ends held fire and cuts any
 * action, 1 and up start that clip, as held fire where it loops. Missing clips
 * return RF_RANGE and change nothing. motion NULL: standing still. Call with
 * initialized cleared to start afresh. Private playback references, no
 * allocation or I/O. Prepared skinning matrices stay valid until the next step
 * or close. */
int rf_player_weapon_advance(rf_player_weapon *weapon,int32_t request,const rf_player_weapon_motion *motion,float elapsed);
int rf_player_weapon_step(rf_player_weapon *weapon,int32_t request,float elapsed); /* motion NULL */
void rf_player_weapon_close(rf_player_weapon **weapon);
#endif
