#ifndef RF_SCENE_ROUND_WALLS_INC
#define RF_SCENE_ROUND_WALLS_INC
/* What a piercing round does at a wall: 4c9bf0, called at 4c504d. Only metal
 * lets it on (a weapon with "pierces_all" passes anything): struck flat enough
 * it glances off (4c9d30), otherwise it comes out behind when the far side is
 * nearer than its remaining power (4987b0), which that depth uses up. The
 * flight then goes on from there with the next update.
 * scene_weapon_impact_world meets the wall; the round being stepped is the one
 * in scene_wall_round_now. */
static rf_random_state scene_round_wall_random={1};
uint32_t rf_scene_round_walls[4]; /* met, glanced off, passed, stopped */
/* 4987b0: movers in list order, then the rooms of the world. */
static int scene_round_exit(const scene_stream *s,const float point[3],const float way[3],float power,float *depth,float normal[3],uint32_t *object)
{
    float delta[3],limit=power,reach=power;uint32_t i,j,k,r,found;int status;
    for(k=0;k<3;k++)delta[k]=way[k]*power;
    *object=UINT32_MAX;
    for(i=0;i<campaign_movers.count;i++) {
        const rf_collision_solid_view *m=campaign_movers.views+i;float offset[3],start[3],turned[3],local[3],low,high;
        for(k=0;k<3;k++) {
            low=fminf(point[k],point[k]+delta[k]);high=fmaxf(point[k],point[k]+delta[k]);
            if(low>m->maximum[k]+.05f || high<m->minimum[k]-.05f)break;
            offset[k]=point[k]-m->input_origin[k];
        }
        if(k<3)continue;
        for(k=0;k<3;k++)for(start[k]=turned[k]=0,j=0;j<3;j++){start[k]+=m->input_matrix[k][j]*offset[j];turned[k]+=m->input_matrix[k][j]*delta[j];}
        found=0;
        if(!m->room_count){status=rf_collision_exit_faces(m->flat_faces,m->flat_count,start,turned,&limit,local,NULL,&found);if(status)return status;}
        for(r=0;r<m->room_count;r++)if(m->rooms[r].tree) {
            status=rf_collision_exit_faces(m->rooms[r].tree->faces,m->rooms[r].tree->face_count,start,turned,&limit,local,NULL,&found);if(status)return status;
        }
        if(found){*object=i;reach=limit*power;for(k=0;k<3;k++)for(normal[k]=0,j=0;j<3;j++)normal[k]+=m->output_matrix[k][j]*local[j];}
    }
    for(r=0;r<s->collision->room_count;r++) {
        const rf_collision_room_view *room=s->collision->views+r;
        for(k=0;k<3;k++)if(fminf(point[k],point[k]+delta[k])>room->maximum[k]+.05f || fmaxf(point[k],point[k]+delta[k])<room->minimum[k]-.05f)break;
        if(k<3 || !room->tree)continue;
        found=0;status=rf_collision_exit_faces(room->tree->faces,room->tree->face_count,point,delta,&limit,normal,NULL,&found);if(status)return status;
        if(found){*object=UINT32_MAX;reach=limit*power;}
    }
    *depth=(float)((double)reach+(double).02f);return RF_OK;
}
/* Decides for the round at this contact. Returns the kind of mark it leaves. */
static uint32_t scene_round_wall_meet(scene_stream *s,int32_t weapon,const rf_collision_solid_hit *solid,uint32_t material)
{
    const rf_collision_ray_hit *hit=&solid->hit;rf_geometry_face face;scene_wall_round *r=scene_wall_round_now;float normal[3]={0},depth;uint32_t k,bounced,object;
    if(!r || r->weapon!=weapon || weapon<0 || weapon>=64 || !scene_tracer_weapons[weapon].pierces || !r->power)return 0;
    ++rf_scene_round_walls[0];r->onward=0;
    if(!(*r->power>0))return 0;
    if(!scene_tracer_weapons[weapon].pierces_all) {
        if(material!=2){*r->power=0;++rf_scene_round_walls[3];return 0;}
        if(rf_round_ricochet(r->way,hit->normal,scene_tracer_weapons[weapon].ricochet,&scene_round_wall_random,r->next,&bounced))return 0;
        if(bounced) {
            memcpy(r->from,hit->point,12);for(k=0;k<3;k++)r->from[k]+=hit->normal[k]*.001f;
            r->onward=1;++rf_scene_round_walls[1];return 1;
        }
    }
    if(scene_round_exit(s,hit->point,r->way,*r->power,&depth,normal,&object) || !rf_round_pierce(r->power,depth)){++rf_scene_round_walls[3];return 0;}
    for(k=0;k<3;k++){r->from[k]=hit->point[k]+r->way[k]*depth;r->next[k]=r->way[k];}
    r->onward=1;++rf_scene_round_walls[2];
    scene_decal_weapon_mark(s,weapon,r->way,r->from,normal,object,0); /* 4c5102 */
    if(solid->solid_index>=campaign_movers.count && !rf_geometry_get_face(s->geometry,solid->face_index,&face) && (face.flags&0x800u))
        scene_steam_leak(s,hit->point,r->way,hit->normal); /* 4c507e */
    return 0;
}
/* Before a step: what is stepped, along which way. */
static void scene_round_wall_begin(scene_wall_round *r,int32_t weapon,float *power,const float path[3])
{
    float length=0;uint32_t k;
    memset(r,0,sizeof(*r));r->weapon=weapon;r->power=power;for(k=0;k<3;k++)length+=path[k]*path[k];
    length=sqrtf(length);if(!(length>0) || !isfinite(length))return;
    for(k=0;k<3;k++)r->way[k]=path[k]/length;
    scene_wall_round_now=r;
}
/* After it: 1 when the flight goes on, from the wall and for the range left. */
static uint32_t scene_round_wall_onward(const scene_wall_round *r,float origin[3],float path[3],scene_sniper_penetration *state)
{
    float flown=0,range=0;uint32_t k;
    scene_wall_round_now=NULL;if(!r->onward)return 0;
    for(k=0;k<3;k++){flown+=(r->from[k]-origin[k])*r->way[k];range+=path[k]*path[k];}
    range=sqrtf(range)-flown;if(!(range>.05f))return 0;
    for(k=0;k<3;k++){origin[k]=r->from[k];path[k]=r->next[k]*range;}
    if(state) {
        memcpy(state->start,origin,12);memcpy(state->delta,path,12);memcpy(state->direction,r->next,12);
        state->length=range;state->cursor=0;
    }
    return 1;
}
/* A rail round's step takes everything on its stretch at once; the walls on it
 * are gone through first, and one too thick ends the stretch and the flight. */
static int scene_round_rail_walls(scene_stream *s,int32_t weapon,float *power,const float origin[3],const float path[3],float from,float *to,uint32_t *stopped)
{
    scene_wall_round r;float length=0,start[3],end[3];uint32_t n,k,matched;rf_collision_solid_hit hit;int status=RF_OK;
    *stopped=0;if(weapon<0 || weapon>=64 || !scene_tracer_weapons[weapon].pierces)return RF_OK;
    scene_round_wall_begin(&r,weapon,power,path);scene_wall_round_now=&r;
    for(k=0;k<3;k++)length+=path[k]*path[k];length=sqrtf(length);
    for(n=0;n<16 && from<*to && length>0;n++) {
        for(k=0;k<3;k++){start[k]=origin[k]+path[k]*from;end[k]=origin[k]+path[k]**to;}
        status=rf_geometry_collision_ray(s->collision,&campaign_movers,start,end,0x26,&hit,&matched);if(status || !matched)break;
        (void)scene_round_wall_meet(s,weapon,&hit,0);
        from+=(*to-from)*hit.hit.fraction;
        if(!r.onward){*to=from;*stopped=1;break;}
        for(k=0,start[0]=0;k<3;k++)start[0]+=(r.from[k]-hit.hit.point[k])*r.way[k];
        from+=start[0]/length;
    }
    scene_wall_round_now=NULL;return status;
}
#endif
