#ifndef RF_WEAPON_SCOPE_H
#define RF_WEAPON_SCOPE_H
#include <stdint.h>
/* The sniper and precision rifle sight, RF.exe 4ad5e0 (press), 4ad2d0 (each
 * frame) and 4ad8a0 (drop). A press of alternate fire raises the sight at 1x;
 * held, it closes in at 15 a second up to 12x and stays where it is released.
 * The next press backs out at 80 a second. The view is the world's angle
 * divided by the magnification (431b82). */
#define RF_WEAPON_SCOPE_WORLD_FOV 90.0f
#define RF_WEAPON_SCOPE_MAXIMUM 12.0f
/* active: looking through the sight, backing out included. */
typedef struct rf_weapon_scope {uint32_t active,held,closing;float zoom;} rf_weapon_scope;
enum {RF_WEAPON_SCOPE_QUIET,RF_WEAPON_SCOPE_START,RF_WEAPON_SCOPE_STOP};
typedef struct rf_weapon_scope_result {
    uint32_t active,changed,sound; /* sound: the weapon's zoom sound begins or ends */
    float horizontal_fov,projection_scale,look_scale;
} rf_weapon_scope_result;
/* Call every input tick, even when another weapon is selected or dead. Losing
 * selected or alive drops the sight but still consumes held input (no
 * accidental zoom when switching back while held). blocked (reloading) only
 * keeps a press from counting. Zero initialize on new scene/load/respawn.
 * projection_scale applies around viewport center to WORLD projection, not
 * HUD/viewmodel; look_scale slows aiming as 4309a2..4309ca does.
 * No ammo, rendering, allocation or input ownership. Errors preserve outputs. */
int rf_weapon_scope_step(rf_weapon_scope *,uint32_t alternate,uint32_t selected,
    uint32_t alive,uint32_t blocked,float seconds,float world_fov,rf_weapon_scope_result *);
#endif
