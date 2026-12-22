#ifndef RF_SCENE_DRILLER_EXCAVATION_INC
#define RF_SCENE_DRILLER_EXCAVATION_INC
/* Include after authored edit and debris/detached helpers. Borrow the supplied
 * actual single/double drill shape only during the synchronous transaction;
 * stream's ordinary explosion shape is restored on every return path.
 * No random rocket basis/radius substitution. Existing transaction publishes
 * replacement collision, cut rendering, atlas bindings and detached ownership.
 * First-pass policy: debris preparation follows commit, so rejected drilling
 * cannot relaunch old debris; its surface probes see the newly cut world. */
/* Refused drill cuts: count,status,frame,centerXYZ,scale,limit count. */
uint32_t rf_scene_drill_reject[8];
/* Replay inputs: last accepted then last refused cut, each requested center3,
 * aligned center3, basis9, shape (1 double); 16 words each. */
uint32_t rf_scene_drill_trace[32];
/* Accepted drill bites: new cutter, tunnel extension, live tunnel source mask. */
uint32_t rf_scene_drill_tunnel[4];
/* Last refused drill contact: frame,centerXYZ,contact room,terrain room,refusal
 * (1 not authored/room, 2 radius, 3 hardness region, 4 repeat spot, 5 outside
 * every editable source, 6 cutter refused, 7 previous bite still publishing), hardness. */
uint32_t rf_scene_drill_refusal[8];
#define DRILL_REFUSED(reason) (rf_scene_drill_refusal[6]=(reason),RF_NOT_FOUND)
/* Accepted-bite timing (ms, paced profile clock only), one entry per frame the
 * last bite used: carve, surface, relight+commit, debris; [4] unused; [5] its
 * largest single-frame part; [6] the largest such part seen; [7] bites timed. */
uint32_t rf_scene_drill_times[8];
static uint32_t scene_drill_clock(void){return profile_active && profile_clock?profile_clock():0;}
/* Staged bites: deferred, dropped (publication refused), completed, flushed
 * early (another edit or a load needed the terrain first). */
uint32_t rf_scene_drill_deferred[4];
extern uint32_t rf_scene_drill_state[10];
/* A bite is carved in the frame it lands, then published over the next three
 * frames so no single frame carries the whole cost:
 *   frame+1  surface/collision bank staged (active bank still drawn and used)
 *   frame+2  relit, published, core committed, tunnel/history bookkeeping
 *   frame+3  debris and detached-piece wake-up
 * Until frame+2 the world keeps the previous shape for one or two frames.
 * Any new terrain transaction or checkpoint load completes a held bite first
 * (scene_terrain_edit_flush_hook); scene close discards it. Further Driller
 * contacts are refused while one is in flight (bites are seconds apart). */
typedef struct scene_bite_pending {
    uint32_t stage,frame,merged,before,prior[4],start,times[4];scene_stream *s;
    rf_weapon_flight_contact contact;float adjusted[3],basis[9],radius,kernels_before[4][3];
    rf_geomod_shallow_history record;uint16_t packed[3];
    rf_geomod_terrain_view view;rf_preview_surface_lightmap *bindings;
    rf_geomod_terrain *saved_terrain;uint32_t saved_serial,faces_before,ahead_before;float nose[3];
} scene_bite_pending;
static scene_bite_pending scene_bite;
/* Does a bite actually open the wall? One row per bite (ring of 8, newest at
 * index count%8): bite frame, published faces before and after, clear
 * distance ahead of the Driller nose before the carve and after publication
 * (cm, along the bite direction, 0xffffffff = nothing within 30 m) and the
 * bite centre (float bits). [64] counts rows written. */
uint32_t rf_scene_drill_punch[65];
static uint32_t scene_drill_clear_ahead(scene_stream *s,const float origin[3],const float forward[3])
{
    rf_geometry_world_hit hit;uint32_t matched=0,k;float delta[3];
    if(!s || !s->collision)return UINT32_MAX-1;
    for(k=0;k<3;k++)delta[k]=forward[k]*30.f;
    if(rf_geometry_collision_world_ray(s->collision,0x460,origin,delta,1,&hit,&matched))return UINT32_MAX-1;
    return matched?(uint32_t)(hit.hit.fraction*3000.f+.5f):UINT32_MAX;
}
static uint32_t scene_drill_faces(const scene_stream *s)
{return s && s->terrain_publication?rf_scene_terrain_publication[0]:0;}
static uint32_t scene_drill_tunnel_kernels(const scene_stream *s,float kernels[4][3]);
static void scene_bite_swap(scene_bite_pending *b,int in)
{
    scene_stream *s=b->s;scene_terrain_edit_deferred *d=&scene_terrain_edit_deferral;
    if(in){b->saved_terrain=s->terrain;b->saved_serial=s->terrain_publication_serial;s->terrain=d->candidate;s->terrain_publication_serial=d->next;}
    else{s->terrain=b->saved_terrain;s->terrain_publication_serial=b->saved_serial;}
}
static void scene_bite_commit(scene_bite_pending *b)
{
    scene_stream *s=b->s;float kernels_after[4][3];uint32_t after,i;
    /* The tunnel continues on every source whose last cutter this bite made. */
    after=scene_drill_tunnel_kernels(s,kernels_after);s->drill_tunnel_mask=0;
    for(i=0;i<4;i++)if(((after>>i)&1u) && (!((b->before>>i)&1u) || memcmp(kernels_after[i],b->kernels_before[i],sizeof(kernels_after[i])))) {
        memcpy(s->drill_tunnel_kernel[i],kernels_after[i],sizeof(kernels_after[i]));s->drill_tunnel_mask|=1u<<i;
    }
    memcpy(s->drill_tunnel_center,b->adjusted,12);memcpy(s->drill_tunnel_forward,b->basis+6,12);
    s->drill_tunnel_serial=s->terrain_publication_serial;++rf_scene_drill_tunnel[b->merged?1:0];rf_scene_drill_tunnel[2]=s->drill_tunnel_mask;
    if(s->terrain_history_count<128) {
        s->terrain_history[s->terrain_history_count]=b->record;
        memcpy(s->terrain_requested[s->terrain_history_count],b->packed,sizeof(b->packed));s->terrain_history_count++;
    }
}
static int scene_bite_debris(scene_bite_pending *b)
{
    scene_stream *s=b->s;uint32_t woken=0;
    int status=scene_debris_prepare(s,&b->contact,b->radius);
    if(!status)status=scene_debris_spawn(s);
    if(!status)status=scene_debris_postedit(s,b->adjusted,b->radius,b->frame);
    if(!status)status=scene_detached_sources_notify(s,b->prior,b->adjusted,b->radius,&woken);
    return status;
}
static void scene_bite_times(scene_bite_pending *b)
{
    uint32_t i,worst=0;
    for(i=0;i<4;i++){rf_scene_drill_times[i]=b->times[i];if(b->times[i]>worst)worst=b->times[i];}
    rf_scene_drill_times[5]=worst;
    if(b->start){if(worst>rf_scene_drill_times[6])rf_scene_drill_times[6]=worst;++rf_scene_drill_times[7];}
}
static void scene_bite_drop(scene_bite_pending *b)
{++rf_scene_drill_deferred[1];b->stage=0;}
/* Advance a staged bite one step (all: run every remaining step now). */
static void scene_bite_step(scene_stream *s,uint32_t all)
{
    scene_bite_pending *b=&scene_bite;scene_terrain_edit_deferred *d=&scene_terrain_edit_deferral;
    uint32_t t;int status;
    if(!b->stage || b->s!=s)return;
    if(b->stage==1) {
        t=scene_drill_clock();
        if(!d->active){scene_bite_drop(b);return;}
        scene_bite_swap(b,1);status=scene_terrain_authored_bind_begin(s,&b->view,&b->bindings);scene_bite_swap(b,0);
        b->times[1]=scene_drill_clock()-t;
        if(status){scene_terrain_edit_deferred_finish(status);scene_bite_drop(b);return;}
        b->stage=2;if(!all)return;
    }
    if(b->stage==2) {
        t=scene_drill_clock();
        scene_bite_swap(b,1);status=scene_terrain_authored_bind_end(s,&b->view,b->bindings);scene_bite_swap(b,0);
        scene_terrain_edit_deferred_finish(status);
        if(status){scene_bite_drop(b);return;}
        scene_authored_source_cut_report(s);scene_bite_commit(b);
        {uint32_t *row=rf_scene_drill_punch+(rf_scene_drill_punch[64]%8)*8;
         row[2]=scene_drill_faces(s);row[4]=scene_drill_clear_ahead(s,b->nose,b->basis+6);
         memcpy(row+5,b->adjusted,12); /* bite centre */
         ++rf_scene_drill_punch[64];
         printf("DRILL_PUNCH frame%u faces %u->%u ahead_cm %u->%u\n",row[0],row[1],row[2],row[3],row[4]);}
        b->times[2]=scene_drill_clock()-t;
        b->stage=3;if(!all)return;
    }
    if(b->stage==3) {
        t=scene_drill_clock();status=scene_bite_debris(b);b->times[3]=scene_drill_clock()-t;
        rf_scene_drill_state[6]=(uint32_t)status;scene_bite_times(b);++rf_scene_drill_deferred[2];b->stage=0;
    }
}
static void scene_bite_flush(void)
{if(scene_bite.stage){++rf_scene_drill_deferred[3];scene_bite_step(scene_bite.s,1);}}
/* Scene close: drop a held bite without publishing it. */
static void scene_bite_discard(scene_stream *s)
{
    if(scene_bite.s==s && scene_bite.stage) {
        if(scene_bite.stage==2)scene_terrain_publication_abort(s);
        scene_terrain_edit_deferred_finish(RF_RANGE);
    }
    if(scene_bite.s==s)memset(&scene_bite,0,sizeof(scene_bite));
}
static int scene_driller_excavation_overlap(const scene_stream *s,const rf_geomod_template *shape,
    const float center[3],const float basis[9],float scale,const rf_geomod_shallow_limit *limits,uint32_t limit_count)
{
    float minimum[3],maximum[3];uint32_t i,j,k,n;int status;
    if(!s || !s->terrain_authored || s->terrain_source_count>4 || (s->terrain_source_count && !s->terrain_sources))return RF_RANGE;
    status=rf_geomod_template_bounds(shape,center,basis,scale,limits,limit_count,minimum,maximum);if(status)return status;
    n=s->terrain_source_count?s->terrain_source_count:1;
    for(i=0;i<n;i++) {
        const scene_terrain_authored_assets *a=s->terrain_source_count?s->terrain_sources[i].authored:s->terrain_authored;
        float lo[3],hi[3];
        if(!a || !a->source.vertices || !a->source.vertex_count)return RF_FORMAT;
        memcpy(lo,a->source.vertices[0].position,12);memcpy(hi,lo,12);
        for(j=0;j<a->source.vertex_count;j++)for(k=0;k<3;k++) {
            float value=a->source.vertices[j].position[k];if(!isfinite(value))return RF_FORMAT;
            if(value<lo[k])lo[k]=value;
            if(value>hi[k])hi[k]=value;
        }
        for(k=0;k<3;k++)if(maximum[k]<=lo[k] || minimum[k]>=hi[k])break;
        if(k==3)return RF_OK;
        /* A tunnel continues past the original air brush: a bite touching
         * this source's live tunnel cutter extends that same edit. */
        if((s->drill_tunnel_mask>>i)&1u) {
            const rf_geomod_terrain *core=!s->terrain_source_count || s->terrain_sources[i].authored==s->terrain_authored?
                s->terrain:s->terrain_sources[i].terrain;
            rf_geomod_terrain_view view;rf_geomod_mesh_view cut;float kernel[3];uint32_t star;
            if(core && !rf_geomod_terrain_get(core,&view) && view.cuts &&
               !rf_geomod_terrain_cutter_get(core,view.cuts-1,&cut,kernel,&star) && star &&
               !memcmp(kernel,s->drill_tunnel_kernel[i],sizeof(kernel)) && cut.vertex_count) {
                memcpy(lo,cut.vertices[0].position,12);memcpy(hi,lo,12);
                for(j=0;j<cut.vertex_count;j++)for(k=0;k<3;k++) {
                    float value=cut.vertices[j].position[k];
                    if(value<lo[k])lo[k]=value;
                    if(value>hi[k])hi[k]=value;
                }
                for(k=0;k<3;k++)if(maximum[k]<=lo[k] || minimum[k]>=hi[k])break;
                if(k==3)return RF_OK;
            }
        }
    }
    return DRILL_REFUSED(5); /* Not in an admitted editable source: never report a cut. */
}
/* Last star cutter kernel of each live source (bit set when present). */
static uint32_t scene_drill_tunnel_kernels(const scene_stream *s,float kernels[4][3])
{
    uint32_t i,n=s->terrain_source_count?s->terrain_source_count:1,mask=0,star;
    for(i=0;i<n && i<4;i++) {
        /* The active source's collection alias is synced lazily; s->terrain is live. */
        const rf_geomod_terrain *core=!s->terrain_source_count || s->terrain_sources[i].authored==s->terrain_authored?
            s->terrain:s->terrain_sources[i].terrain;
        rf_geomod_terrain_view view;rf_geomod_mesh_view mesh;
        if(!core || rf_geomod_terrain_get(core,&view) || !view.cuts)continue;
        if(!rf_geomod_terrain_cutter_get(core,view.cuts-1,&mesh,kernels[i],&star) && star)mask|=1u<<i;
    }
    return mask;
}
static int scene_driller_excavate(scene_stream *s,uint32_t frame,rf_geomod_template *shape,
    const rf_weapon_flight_contact *contact,const float center[3],const float basis[9],float requested_radius,uint32_t flags,uint32_t *accepted,int *postwork_status)
{
    rf_geomod_region_result region;rf_geomod_shallow_limit limits[2];
    rf_geomod_template *saved;
    uint32_t count=0,prior[4],serial,i,k,before,merged,tunnel_continues=0;uint16_t packed[3];
    float adjusted[3],radius,requested_scale,kernels_before[4][3];int status;
    if(!accepted || !postwork_status)return RF_RANGE;
    *accepted=0;*postwork_status=RF_OK;
    if(!s || !shape || !contact || !center || !basis)return RF_RANGE;
    scene_terrain_edit_flush_hook=scene_bite_flush;
    if(scene_bite.stage)return DRILL_REFUSED(7); /* Previous bite still publishing. */
    rf_scene_drill_refusal[0]=frame;memcpy(rf_scene_drill_refusal+1,center,12);
    rf_scene_drill_refusal[4]=contact->room;rf_scene_drill_refusal[5]=s->terrain_collision.room;rf_scene_drill_refusal[7]=0;
    if(!s->terrain || !s->terrain_authored || !s->terrain_template)return DRILL_REFUSED(1);
    if(contact->object!=UINT32_MAX || contact->room!=s->terrain_collision.room)return DRILL_REFUSED(1);
    if(!s->materials || s->terrain_material>=s->materials->count || !s->terrain_texture_width || !s->terrain_texture_height)return RF_FORMAT;
    if(!isfinite(requested_radius) || !isfinite(shape->radius) || shape->radius<=0)return RF_FORMAT;
    if(requested_radius<1)return DRILL_REFUSED(2);
    /* Original467020: flag8 bypasses template-radius normalization AND
     * restores scale1 after region admission. Drill flags0x3e use full host
     * basis(flag4); the requested10/20 radius is admission metadata only. */
    requested_scale=(flags&8)?1.f:requested_radius/shape->radius;
    status=rf_geomod_regions_prepare(s->terrain_regions,s->terrain_region_count,s->terrain_default_hardness,center,requested_scale,&region);if(status)return status;
    rf_scene_drill_refusal[7]=region.hardness.allowed|(region.hardness.flags<<8);
    if(!region.hardness.allowed || region.hardness.flags)return DRILL_REFUSED(3);
    if(flags&8)region.hardness.scale=1;
    status=rf_geomod_shallow_align(center,shape->radius,region.limits,region.limit_count,s->terrain_history,s->terrain_history_count,adjusted);if(status)return status;
    status=rf_geomod_shallow_normalize(region.limits,region.limit_count,limits,&count);if(status)return status;
    status=scene_driller_excavation_overlap(s,shape,adjusted,basis,region.hardness.scale,limits,count);if(status)return status;
    for(i=0;i<s->terrain_history_count;i++) {
        float decoded[3];double distance=0;
        status=rf_geomod_position_decode(s->terrain_history_minimum,s->terrain_history_maximum,s->terrain_requested[i],decoded);if(status)return status;
        for(k=0;k<3;k++){double d=(double)decoded[k]-center[k];distance+=d*d;}
        if(distance<=(double)(.2f*.2f))return DRILL_REFUSED(4);
    }
    if(s->terrain_history_count>=128)return RF_RANGE;
    status=rf_geomod_position_encode(s->terrain_history_minimum,s->terrain_history_maximum,center,packed);if(status)return status;
    radius=region.hardness.scale*shape->radius;if(!isfinite(radius) || radius<=0)return RF_FORMAT;
    status=scene_detached_sources_counts(s,prior);if(status)return status;
    serial=s->terrain_publication_serial;saved=s->terrain_template;s->terrain_template=shape;
    /* After a load the tunnel state is not saved: adopt the restored last
     * cutters and last recorded bite as the tunnel, then apply the same
     * distance/heading test below. */
    if(s->drill_tunnel_reseed){
        s->drill_tunnel_reseed=0;
        if(s->terrain_history_count){
            s->drill_tunnel_mask=scene_drill_tunnel_kernels(s,s->drill_tunnel_kernel);
            memcpy(s->drill_tunnel_center,s->terrain_history[s->terrain_history_count-1].center,12);
            memcpy(s->drill_tunnel_forward,basis+6,12);s->drill_tunnel_serial=serial;
        }
    }
    /* Every Driller bite is its own drill-bit cut (folding policy, see
     * rf_geomod_terrain_cut_template_folding). The old merge-into-one-blob
     * tunnel is retired; the tunnel bookkeeping above only feeds reports.
     * A bite near the previous one along the same heading is still counted
     * as a tunnel continuation for those reports. */
    {double distance=0,heading=0;
     for(k=0;k<3;k++){double d=(double)adjusted[k]-s->drill_tunnel_center[k];distance+=d*d;heading+=(double)basis[6+k]*s->drill_tunnel_forward[k];}
     tunnel_continues=s->drill_tunnel_mask && s->drill_tunnel_serial==serial &&
        distance<(double)(1.5f*radius)*(1.5f*radius) && heading>.8;
     s->terrain_merge_request=1;}
    before=scene_drill_tunnel_kernels(s,kernels_before);
    uint32_t clock_start=scene_drill_clock();
    /* Single-source rooms publish the bite over the next frames (see
     * scene_bite_step); a multi-source room still publishes it now. */
    /* Punch-through probe: start 1.5 m back from the contact along the bite. */
    float nose[3];uint32_t ahead0,faces0=scene_drill_faces(s);
    for(k=0;k<3;k++)nose[k]=center[k]-basis[6+k]*1.5f;
    ahead0=scene_drill_clear_ahead(s,nose,basis+6);
    scene_terrain_edit_defer_request=s->terrain_source_count<=1;
    status=scene_terrain_authored_template_edit(s,adjusted,basis,region.hardness.scale,limits,count);
    scene_terrain_edit_defer_request=0;
    merged=tunnel_continues;s->terrain_merge_request=0;
    s->terrain_template=saved; /* Restore before any error/cosmetic work. */
    {uint32_t *row=rf_scene_drill_trace+(status && status!=SCENE_TERRAIN_EDIT_DEFERRED?16:0);
     memcpy(row,center,12);memcpy(row+3,adjusted,12);memcpy(row+6,basis,36);row[15]=shape->face_count;}
    if(status==RF_FORMAT || status==RF_RANGE) {
        /* The transaction discards its candidate on rejection, so a cutter
         * the terrain cannot take is a refused drill contact, not a fatal. */
        ++rf_scene_drill_reject[0];rf_scene_drill_reject[1]=(uint32_t)status;rf_scene_drill_reject[2]=frame;
        memcpy(rf_scene_drill_reject+3,adjusted,12);memcpy(rf_scene_drill_reject+6,&region.hardness.scale,4);
        rf_scene_drill_reject[7]=count;return DRILL_REFUSED(6);
    }
    if(status && status!=SCENE_TERRAIN_EDIT_DEFERRED)return status;
    {
        scene_bite_pending *b=&scene_bite;
        memset(b,0,sizeof(*b));b->s=s;b->frame=frame;b->contact=*contact;b->merged=merged;b->before=before;
        memcpy(b->kernels_before,kernels_before,sizeof(kernels_before));memcpy(b->prior,prior,sizeof(prior));
        memcpy(b->adjusted,adjusted,12);memcpy(b->basis,basis,36);b->radius=radius;memcpy(b->packed,packed,sizeof(packed));
        memcpy(b->record.center,adjusted,12);b->record.scale=region.hardness.scale;
        for(i=0;i<region.limit_count;i++)for(k=0;k<3;k++)b->record.vectors[i][k]=region.limits[i].normal[k]*region.limits[i].depth;
        memcpy(b->nose,nose,12);b->faces_before=faces0;b->ahead_before=ahead0;
        b->start=clock_start;b->times[0]=scene_drill_clock()-clock_start;
        {uint32_t *row=rf_scene_drill_punch+(rf_scene_drill_punch[64]%8)*8;
         memset(row,0,32);row[0]=frame;row[1]=b->faces_before;row[3]=b->ahead_before;}
        *accepted=1; /* The bite is carved; publication follows. */
        if(status==SCENE_TERRAIN_EDIT_DEFERRED){b->stage=1;++rf_scene_drill_deferred[0];return RF_OK;}
        if(s->terrain_publication_serial==serial)return RF_FORMAT;
        b->stage=3;scene_bite_commit(b);
        *postwork_status=scene_bite_debris(b);b->times[3]=scene_drill_clock()-clock_start-b->times[0];scene_bite_times(b);b->stage=0;
    }
    return RF_OK; /* Never relabel a committed cut as failed. */
}
#endif
