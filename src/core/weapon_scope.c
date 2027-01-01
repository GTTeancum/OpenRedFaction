#include "rf/weapon_scope.h"
#include "rf/weapon.h"
#include <math.h>
int rf_weapon_scope_step(rf_weapon_scope *state,uint32_t alternate,uint32_t selected,
    uint32_t alive,uint32_t blocked,float seconds,float world_fov,rf_weapon_scope_result *out)
{
    rf_weapon_scope next;rf_weapon_scope_result result={0};double slow;
    if(!state || !out || state->active>1 || state->held>1 || state->closing>1 || !isfinite(state->zoom) ||
       alternate>1 || selected>1 || alive>1 || blocked>1 || !isfinite(seconds) || seconds<0 ||
       !isfinite(world_fov) || world_fov<1 || world_fov>179)return RF_RANGE;
    next=*state;next.held=alternate;
    if(!selected || !alive){next.active=next.closing=0;next.zoom=0;if(state->active)result.sound=RF_WEAPON_SCOPE_STOP;}
    else {
        if(alternate && !state->held && !blocked) { /* 4ad662..4ad687 */
            next.closing=next.active && !next.closing;next.active=1;result.sound=RF_WEAPON_SCOPE_START;
        }
        if(next.active) {
            if(!next.closing) {
                if(alternate)next.zoom=(float)((double)seconds*15+next.zoom);
                else if(state->held)result.sound=RF_WEAPON_SCOPE_STOP;
            } else {
                next.zoom=(float)(next.zoom-(double)seconds*80);
                if(!(next.zoom>1)){next.active=next.closing=0;result.sound=RF_WEAPON_SCOPE_STOP;}
            }
            next.zoom=!next.active?0:next.zoom<1?1:next.zoom>RF_WEAPON_SCOPE_MAXIMUM?RF_WEAPON_SCOPE_MAXIMUM:next.zoom;
        }
    }
    result.active=next.active;result.changed=next.active!=state->active;
    result.horizontal_fov=next.active?world_fov/next.zoom:world_fov;
    result.projection_scale=next.active?(float)(tan(world_fov*0.008726646259971648)/tan(result.horizontal_fov*0.008726646259971648)):1;
    /* 4309a8..4309ca */
    slow=next.zoom>1?((double)next.zoom-1)*.09090909361839294*30:0;
    result.look_scale=slow>1?(float)(1/slow):1;
    *state=next;*out=result;return RF_OK;
}
