#include "rf/visibility.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <float.h>
/*40ea80 ordered row-matrix product, same term order as physics tensor products. */
static int visibility_view_product(const float left[9],const float right[9],float result[9])
{
    static const unsigned char order[9][3]={{0,2,1},{2,1,0},{1,0,2},{2,1,0},{2,1,0},{0,1,2},{2,1,0},{2,0,1},{1,0,2}};
    uint32_t row,col,i;
    for(row=0;row<3;row++)for(col=0;col<3;col++) {
        const unsigned char *k=order[row*3+col];double value=(double)right[row*3+k[0]]*left[k[0]*3+col];
        for(i=1;i<3;i++)value+=(double)right[row*3+k[i]]*left[k[i]*3+col];
        if(!isfinite(value) || fabs(value)>FLT_MAX)return RF_RANGE;result[row*3+col]=(float)value;
    }
    return RF_OK;
}
int rf_visibility_view_push(rf_visibility_view_stack *stack,const float position[3],const float basis[9])
{
    rf_visibility_view_state value;float delta[3],transpose[9];uint32_t i,j;int status;
    if(!stack || !position || !basis || !stack->saved || stack->depth>=stack->capacity)return RF_RANGE;
    for(i=0;i<9;i++)if(!isfinite(basis[i]) || !isfinite(stack->current.render_basis[i]) || !isfinite(stack->current.light_basis[i]))return RF_RANGE;
    for(i=0;i<3;i++) {
        if(!isfinite(position[i]) || !isfinite(stack->current.render_origin[i]) || !isfinite(stack->current.light_origin[i]))return RF_RANGE;
        delta[i]=stack->current.render_origin[i]-position[i];if(!isfinite(delta[i]))return RF_RANGE;
        for(j=0;j<3;j++)transpose[i*3+j]=basis[j*3+i];
    }
    for(i=0;i<3;i++) {
        float offset=(float)(((double)position[2]*stack->current.light_basis[6+i]+(double)position[1]*stack->current.light_basis[3+i])+(double)position[0]*stack->current.light_basis[i]);
        value.light_origin[i]=offset+stack->current.light_origin[i];
        value.render_origin[i]=(float)(((double)delta[2]*basis[i*3+2]+(double)delta[1]*basis[i*3+1])+(double)delta[0]*basis[i*3]);
        if(!isfinite(value.light_origin[i]) || !isfinite(value.render_origin[i]))return RF_RANGE;
    }
    status=visibility_view_product(transpose,stack->current.render_basis,value.render_basis);if(status)return status;
    status=visibility_view_product(stack->current.light_basis,basis,value.light_basis);if(status)return status;
    stack->saved[stack->depth++]=stack->current;stack->current=value;stack->color_marker=255;return RF_OK;
}
int rf_visibility_view_pop(rf_visibility_view_stack *stack)
{
    if(!stack || !stack->saved || !stack->depth || stack->depth>stack->capacity)return RF_RANGE;
    stack->current=stack->saved[--stack->depth];return RF_OK;
}
static int visibility_light_face_bind(const rf_geometry *geometry,uint32_t index,const rf_collision_face *source,uint32_t dirty_count,rf_light_dirty_face *face)
{
        rf_geometry_face authored;uint32_t mapping,j;int status;
        status=rf_geometry_get_face(geometry,index,&authored);if(status)return status;
        mapping=authored.lightmap_mapping&65535u;face->lighting_index=mapping>=32768?(int32_t)mapping-65536:(int32_t)mapping;
        if(face->lighting_index>=0 && (uint32_t)face->lighting_index>=dirty_count){status=RF_RANGE;return status;}
        if(source->filter.property_34 < -32768 || source->filter.property_34>32767){status=RF_RANGE;return status;}
        for(j=0;j<3;j++) {
            if(!isfinite(source->minimum[j]) || !isfinite(source->maximum[j]) || source->minimum[j]>source->maximum[j]){status=RF_RANGE;return status;}
            face->minimum[j]=source->minimum[j];face->maximum[j]=source->maximum[j];
        }
        face->flags=source->filter.face_flags;face->property_34=source->filter.property_34;
    return RF_OK;
}
int rf_visibility_light_storage_open(const rf_geometry *geometry,const rf_collision_face *faces,const uint32_t *source_indices,
    uint32_t count,uint32_t budget,rf_light_dirty_storage **out)
{
    rf_light_dirty_storage *value;uint64_t bytes;uint32_t i;int status;
    if(!geometry || !geometry->data || !out || *out || (count && !faces))return RF_RANGE;
    bytes=sizeof(*value)+(uint64_t)count*sizeof(*value->faces)+geometry->mappings;
    if(bytes>budget || bytes>SIZE_MAX || bytes>UINT32_MAX)return RF_RANGE;
    value=malloc((size_t)bytes);if(!value)return RF_IO;
    value->faces=(rf_light_dirty_face *)(value+1);value->dirty=(unsigned char *)(value->faces+count);
    value->face_count=count;value->dirty_count=geometry->mappings;value->allocated_bytes=(uint32_t)bytes;
    memset(value->dirty,1,value->dirty_count);
    for(i=0;i<count;i++) {
        status=visibility_light_face_bind(geometry,source_indices?source_indices[i]:i,faces+i,value->dirty_count,value->faces+i);if(status)goto failed;
    }
    *out=value;return RF_OK;
failed:
    free(value);return status;
}
int rf_visibility_light_world_storage_open(const rf_geometry *geometry,const rf_geometry_collision_world *world,
    uint32_t budget,rf_light_dirty_storage **out)
{
    rf_light_dirty_storage *value;uint64_t count=0,bytes;uint32_t room,i,at=0;int status;
    if(!geometry || !geometry->data || !world || !out || *out || (world->room_count && !world->rooms))return RF_RANGE;
    for(room=0;room<world->room_count;room++)count+=world->rooms[room].tree.face_count;
    bytes=sizeof(*value)+count*sizeof(*value->faces)+geometry->mappings;
    if(count>UINT32_MAX || bytes>budget || bytes>SIZE_MAX || bytes>UINT32_MAX)return RF_RANGE;
    value=malloc((size_t)bytes);if(!value)return RF_IO;
    value->faces=(rf_light_dirty_face *)(value+1);value->dirty=(unsigned char *)(value->faces+count);
    value->face_count=(uint32_t)count;value->dirty_count=geometry->mappings;value->allocated_bytes=(uint32_t)bytes;memset(value->dirty,1,value->dirty_count);
    for(room=0;room<world->room_count;room++) {
        const rf_collision_tree *tree=&world->rooms[room].tree;
        if(tree->face_count && (!tree->faces || !tree->source_indices)){status=RF_RANGE;goto failed;}
        for(i=0;i<tree->face_count;i++) {
            status=visibility_light_face_bind(geometry,tree->source_indices[i],tree->faces+i,value->dirty_count,value->faces+at++);if(status)goto failed;
        }
    }
    *out=value;return RF_OK;
failed:
    free(value);return status;
}
void rf_visibility_light_storage_close(rf_light_dirty_storage **owner)
{if(owner && *owner){free(*owner);*owner=NULL;}}
int rf_visibility_light_dispatch(uint32_t mode,uint32_t source,uint32_t main_solid,uint32_t update,
    rf_light_update_view **views,uint32_t capacity,const rf_light_update_backend *backend)
{
    rf_light_update_view *view;uint32_t visited=0;int status,cleanup;
    if(!(mode&255u) || !main_solid)return RF_OK;
    if(!backend || !backend->dirty)return RF_RANGE;
    status=backend->dirty(backend->context,source,main_solid,update);if(status)return status;
    if(!views)return RF_OK;view=*views;
    while(view) {
        if(++visited>capacity || !backend->enter || !backend->transform || !backend->leave)return RF_RANGE;
        status=backend->enter(backend->context,view->position,view->matrix);if(status)return status;
        status=backend->transform(backend->context,source);
        if(!status)status=backend->dirty(backend->context,source,view->solid,update);
        cleanup=backend->leave(backend->context);if(status)return status;if(cleanup)return cleanup;
        view=view->next;if(view==*views)break;
    }
    return RF_OK;
}
int rf_visibility_light_faces(rf_light_dirty_face *faces,uint32_t count,
    unsigned char *dirty,uint32_t dirty_count,uint32_t mode,uint32_t update,
    rf_light_bounds_test test,void *context)
{
    uint32_t i,hit;int status;unsigned char mask=(update&255u)?2:1;
    if((count && !faces) || (dirty_count && !dirty))return RF_RANGE;
    for(i=0;i<count;i++) {
        rf_light_dirty_face *face=faces+i;
        if(face->property_34 < -32768 || face->property_34>32767 || face->lighting_index < -32768 || face->lighting_index>32767)return RF_RANGE;
        if(face->property_34>0)continue;
        if(!(mode&255u)){face->flags|=0x40000u;continue;}
        if(face->lighting_index<0)continue;
        if((uint32_t)face->lighting_index>=dirty_count)return RF_RANGE;
        if(dirty[face->lighting_index]&mask)continue;
        if(!test)return RF_RANGE;
        status=test(context,face->minimum,face->maximum,&hit);if(status)return status;
        if(hit)dirty[face->lighting_index]=(update&255u)?3:1;
    }
    return RF_OK;
}
int rf_visibility_light_tree(const rf_collision_node *nodes,uint32_t node_count,
    const uint32_t *roots,uint32_t root_count,rf_light_dirty_face *faces,uint32_t face_count,
    unsigned char *dirty,uint32_t dirty_count,uint32_t mode,uint32_t update,
    uint32_t *stack,uint32_t capacity,rf_light_bounds_test test,void *context)
{
    uint32_t count=0,i,hit;uint64_t visited=0;int status;
    if((node_count && !nodes) || (root_count && (!roots || !stack || !test)) ||
        (face_count && !faces) || (dirty_count && !dirty) || root_count>capacity)return RF_RANGE;
    for(i=0;i<root_count;i++){if(roots[i]>=node_count)return RF_RANGE;stack[count++]=roots[i];}
    while(count) {
        const rf_collision_node *node;uint32_t index=stack[--count];
        if(index>=node_count || ++visited>(uint64_t)node_count*root_count)return RF_RANGE;node=nodes+index;
        status=test(context,node->minimum,node->maximum,&hit);if(status)return status;if(!hit)continue;
        if(node->first_face>face_count || node->face_count>face_count-node->first_face)return RF_RANGE;
        if(node->left!=UINT32_MAX){if(count>=capacity || node->left>=node_count)return RF_RANGE;stack[count++]=node->left;}
        if(node->right!=UINT32_MAX){if(count>=capacity || node->right>=node_count)return RF_RANGE;stack[count++]=node->right;}
        status=rf_visibility_light_faces(node->face_count?faces+node->first_face:NULL,node->face_count,
            dirty,dirty_count,mode,update,test,context);if(status)return status;
    }
    return RF_OK;
}
int rf_visibility_light_roots(const rf_light_dirty_room *rooms,uint32_t room_count,
    const uint32_t *primary,uint32_t primary_count,const uint32_t *children,uint32_t child_count,
    uint32_t *roots,uint32_t capacity,uint32_t *selected,rf_light_bounds_test test,void *context)
{
    uint32_t i,j,count=0,hit,index;int status;
    if(!selected || (room_count && !rooms) || (primary_count && (!primary || !test)) ||
        (child_count && !children) || (capacity && !roots))return RF_RANGE;
    for(i=0;i<primary_count;i++) {
        const rf_light_dirty_room *room;
        index=primary[i];if(index>=room_count)return RF_RANGE;room=rooms+index;
        status=test(context,room->minimum,room->maximum,&hit);if(status)return status;if(!hit)continue;
        if(count>=capacity)return RF_RANGE;roots[count++]=room->root;
        if(room->first_child>child_count || room->child_count>child_count-room->first_child)return RF_RANGE;
        for(j=0;j<room->child_count;j++) {
            const rf_light_dirty_room *child;
            index=children[room->first_child+j];if(index>=room_count)return RF_RANGE;child=rooms+index;
            status=test(context,child->minimum,child->maximum,&hit);if(status)return status;if(!hit)continue;
            if(count>=capacity)return RF_RANGE;roots[count++]=child->root;
        }
    }
    *selected=count;return RF_OK;
}
int rf_visibility_light_solid(const rf_light_visibility_volume *volume,rf_light_dirty_solid *solid,uint32_t mode,uint32_t update)
{
    uint32_t count,hit;int status;
    if(!volume || !solid)return RF_RANGE;
    if(volume->type==1)return RF_OK;
    if(volume->type<2 || volume->type>4)return RF_RANGE;
    if(!solid->primary_count) {
        status=rf_visibility_light_bounds((void *)volume,solid->minimum,solid->maximum,&hit);if(status || !hit)return status;
        return rf_visibility_light_faces(solid->faces,solid->face_count,solid->dirty,solid->dirty_count,
            mode,update,rf_visibility_light_bounds,(void *)volume);
    }
    status=rf_visibility_light_roots(solid->rooms,solid->room_count,solid->primary,solid->primary_count,
        solid->children,solid->child_count,solid->roots,solid->root_capacity,&count,rf_visibility_light_bounds,(void *)volume);
    if(status)return status;
    return rf_visibility_light_tree(solid->nodes,solid->node_count,solid->roots,count,solid->faces,solid->face_count,
        solid->dirty,solid->dirty_count,mode,update,solid->stack,solid->stack_capacity,rf_visibility_light_bounds,(void *)volume);
}
int rf_visibility_light_world(const rf_light_visibility_volume *volume,const rf_geometry_collision_world *world,
    rf_light_dirty_storage *storage,uint32_t mode,uint32_t update,rf_light_world_scratch *scratch)
{
    uint32_t i,count,hit;uint64_t at=0;int status;
    if(!volume || !world || !storage || !scratch)return RF_RANGE;
    if(volume->type==1)return RF_OK;
    if(volume->type<2 || volume->type>4 || (storage->face_count && !storage->faces) ||
        (storage->dirty_count && !storage->dirty) || world->room_count>scratch->room_capacity ||
        (world->room_count && (!world->rooms || !world->views || !scratch->rooms || !scratch->face_offsets)))return RF_RANGE;
    for(i=0;i<world->room_count;i++) {
        const rf_geometry_collision_room *room=world->rooms+i;
        rf_light_dirty_room *target=scratch->rooms+i;
        if(at>storage->face_count || room->tree.face_count>storage->face_count-at)return RF_RANGE;
        scratch->face_offsets[i]=(uint32_t)at;at+=room->tree.face_count;
        memcpy(target->minimum,room->minimum,24);target->root=i;
        target->first_child=world->views[i].first_child;target->child_count=world->views[i].child_count;
    }
    if(at!=storage->face_count)return RF_RANGE;
    if(!world->primary_count) {
        status=rf_visibility_light_bounds((void *)volume,world->minimum,world->maximum,&hit);if(status || !hit)return status;
        return rf_visibility_light_faces(storage->faces,storage->face_count,storage->dirty,storage->dirty_count,
            mode,update,rf_visibility_light_bounds,(void *)volume);
    }
    status=rf_visibility_light_roots(scratch->rooms,world->room_count,world->primary,world->primary_count,
        world->children,world->child_count,scratch->roots,scratch->root_capacity,&count,rf_visibility_light_bounds,(void *)volume);
    if(status)return status;
    while(count) {
        uint32_t room=scratch->roots[--count],root=0;const rf_collision_tree *tree=&world->rooms[room].tree;
        /* Empty retained trees have no faces or children to visit. */
        if(!tree->node_count){if(tree->face_count)return RF_RANGE;continue;}
        status=rf_visibility_light_tree(tree->nodes,tree->node_count,&root,1,
            tree->face_count?storage->faces+scratch->face_offsets[room]:NULL,tree->face_count,
            storage->dirty,storage->dirty_count,mode,update,tree->stack,tree->node_capacity,
            rf_visibility_light_bounds,(void *)volume);
        if(status)return status;
    }
    return RF_OK;
}
int rf_visibility_light_source_volume(const rf_vfx_light_source *source,float outer_angle,rf_light_visibility_volume *out)
{
    rf_light_visibility_volume value;uint32_t i;int status;
    if(!source || !out || source->type<2 || source->type>4 || !isfinite(source->radius) || source->radius<0)return RF_RANGE;
    for(i=0;i<3;i++)if(!isfinite(source->position[i]) || (source->type==4 && !isfinite(source->end[i])))return RF_RANGE;
    memset(&value,0,sizeof(value));value.type=source->type;value.radius=source->radius;
    memcpy(value.position,source->position,12);if(value.type==4)memcpy(value.end,source->end,12);
    if(value.type==3) {
        status=rf_visibility_light_cone_prepare(value.position,source->axis,value.radius,outer_angle,value.planes);
        if(status)return status;
    }
    *out=value;return RF_OK;
}
static int visibility_light_volume_space(const rf_vfx_light_definition *definition,const float *origin,const float *basis,rf_light_visibility_volume *out)
{
    rf_vfx_light_candidate source;int status;
    if(!out)return RF_RANGE;status=rf_vfx_light_create(definition,&source);if(status)return status;
    if(origin){status=rf_vfx_light_transform(&source.source,origin,basis,&source.source);if(status)return status;}
    return rf_visibility_light_source_volume(&source.source,definition->outer_angle,out);
}
int rf_visibility_light_volume(const rf_vfx_light_definition *definition,rf_light_visibility_volume *out)
{return visibility_light_volume_space(definition,NULL,NULL,out);}
int rf_visibility_light_volume_view(const rf_vfx_light_definition *definition,const float origin[3],
    const float basis[9],rf_light_visibility_volume *out)
{
    if(!origin || !basis)return RF_RANGE;
    return visibility_light_volume_space(definition,origin,basis,out);
}
int rf_visibility_light_bounds(void *context,const float minimum[3],const float maximum[3],uint32_t *hit)
{
    const rf_light_visibility_volume *volume=context;float lo[3],hi[3],scratch[3];uint32_t i,value=1;
    if(!volume || !minimum || !maximum || !hit || volume->type<2 || volume->type>4)return RF_RANGE;
    if(volume->type==3)return rf_visibility_light_cone_box(volume->planes,minimum,maximum,hit);
    if(!isfinite(volume->radius) || volume->radius<0)return RF_RANGE;
    for(i=0;i<3;i++) {
        if(!isfinite(minimum[i]) || !isfinite(maximum[i]) || minimum[i]>maximum[i] || !isfinite(volume->position[i]))return RF_RANGE;
        lo[i]=minimum[i]-volume->radius;hi[i]=maximum[i]+volume->radius;
        if(!isfinite(lo[i]) || !isfinite(hi[i]))return RF_RANGE;
    }
    if(volume->type==4)return rf_collision_segment_box(lo,hi,volume->position,volume->end,scratch,hit);
    for(i=0;i<3;i++)if(volume->position[i]<lo[i] || volume->position[i]>hi[i])value=0;
    *hit=value;return RF_OK;
}
int rf_visibility_light_cone_planes(const float position[3],const float axis[3],
    float radius,float half_width,rf_visibility_plane planes[6])
{
    rf_visibility_plane value[6];float basis[9]={0},center[3],up[3],right[3],corners[4][3],negative[3];
    double inverse;uint32_t i;int status;
    if(!position || !axis || !planes || !isfinite(radius) || radius<=0 || !isfinite(half_width) || half_width==0)return RF_RANGE;
    for(i=0;i<3;i++)if(!isfinite(position[i]) || !isfinite(axis[i]))return RF_RANGE;
    memcpy(basis+6,axis,12);
    if(axis[0]<.0001f && axis[0]>-.0001f && axis[2]<.0001f && axis[2]>-.0001f) {
        basis[0]=1;basis[6]=basis[8]=0;basis[7]=axis[1]<0?-1.0f:1.0f;basis[5]=-basis[7];
    } else {
        basis[0]=axis[2];basis[2]=-axis[0];
        inverse=1.0/sqrt(((double)basis[0]*basis[0]+(double)basis[1]*basis[1])+(double)basis[2]*basis[2]);
        for(i=0;i<3;i++)basis[i]=(float)((double)basis[i]*inverse);
        for(i=0;i<3;i++)basis[3+i]=(float)((double)axis[(i+1)%3]*basis[(i+2)%3]-(double)axis[(i+2)%3]*basis[(i+1)%3]);
    }
    for(i=0;i<3;i++) {
        float offset=(float)((double)axis[i]*radius);center[i]=position[i]+offset;
        up[i]=(float)((double)basis[3+i]*half_width);right[i]=(float)((double)basis[i]*half_width);
        corners[0][i]=(center[i]+up[i])+right[i];corners[1][i]=(center[i]+up[i])-right[i];
        corners[2][i]=(center[i]-up[i])-right[i];corners[3][i]=(center[i]-up[i])+right[i];negative[i]=-axis[i];
    }
    status=rf_visibility_plane_normal(negative,position,value);if(status)return status;
    status=rf_visibility_plane_normal(axis,center,value+1);if(status)return status;
    status=rf_visibility_plane_points(corners[1],corners[0],position,value+2);if(status)return status;
    status=rf_visibility_plane_points(corners[2],corners[1],position,value+3);if(status)return status;
    status=rf_visibility_plane_points(position,corners[3],corners[2],value+4);if(status)return status;
    status=rf_visibility_plane_points(corners[0],corners[3],position,value+5);if(status)return status;
    memcpy(planes,value,sizeof(value));return RF_OK;
}
int rf_visibility_light_cone_prepare(const float position[3],const float axis[3],
    float radius,float outer_angle,rf_visibility_plane planes[6])
{
    float width;
    if(!isfinite(outer_angle) || outer_angle<=0 || outer_angle>6.283185307179586 || !isfinite(radius) || radius<=0)return RF_RANGE;
    width=(float)(tan((double)outer_angle*0.5)*(double)radius);
    return rf_visibility_light_cone_planes(position,axis,radius,width,planes);
}
int rf_visibility_light_cone_box(const rf_visibility_plane planes[6],
    const float minimum[3],const float maximum[3],uint32_t *visible)
{
    static const unsigned char high[8][3]={{1,1,0},{1,0,0},{0,0,0},{0,1,0},{1,1,1},{1,0,1},{0,0,1},{0,1,1}};
    uint32_t i,j,value=1;
    if(!planes || !minimum || !maximum || !visible)return RF_RANGE;
    for(j=0;j<3;j++)if(!isfinite(minimum[j]) || !isfinite(maximum[j]) || minimum[j]>maximum[j])return RF_RANGE;
    for(i=0;i<6;i++) {
        float point[3];double distance;
        if(planes[i].corner>=8 || !isfinite(planes[i].distance))return RF_RANGE;
        for(j=0;j<3;j++) {
            if(!isfinite(planes[i].normal[j]))return RF_RANGE;
            point[j]=high[planes[i].corner][j]?maximum[j]:minimum[j];
        }
        distance=((double)point[2]*planes[i].normal[2]+(double)point[1]*planes[i].normal[1])+
            (double)point[0]*planes[i].normal[0]+planes[i].distance;
        if(distance> -0.001)value=0;
    }
    *visible=value;return RF_OK;
}
int rf_object_render_dispatch(uint32_t *flags,uint32_t kind,uint32_t model,
    const rf_object_render_backend *backend)
{
    uint32_t value;int status;
    if(!flags || !backend || !backend->white || !backend->model_kind ||
        !backend->prepare || !backend->render)return RF_RANGE;
    if(*flags&2)return RF_OK;
    status=backend->white(backend->context);if(status)return status;
    if(model) {
        if(*flags&0x4000)return RF_OK;
        status=backend->model_kind(backend->context,model,&value);if(status)return status;
        if(value==3){status=backend->prepare(backend->context,model);if(status)return status;}
    }
    if(kind>10)return RF_RANGE;
    status=backend->render(backend->context,kind);if(status)return status;
    *flags|=0x10;return RF_OK;
}

int rf_visibility_sphere_reject(const rf_visibility_frustum *frustum,const float position[3],
    float radius,uint32_t *rejected)
{
    uint32_t i,j;
    if(!frustum || !position || !rejected || frustum->count>6 || !isfinite(radius))return RF_RANGE;
    for(j=0;j<3;j++)if(!isfinite(position[j]))return RF_RANGE;
    for(i=0;i<frustum->count;i++) {
        if(!isfinite(frustum->planes[i].distance))return RF_RANGE;
        for(j=0;j<3;j++)if(!isfinite(frustum->planes[i].normal[j]))return RF_RANGE;
    }
    for(i=0;i<frustum->count;i++) {
        const rf_visibility_plane *p=frustum->planes+i;
        double d=(((double)p->normal[2]*position[2]+(double)p->normal[1]*position[1])+
            (double)p->normal[0]*position[0])+(double)p->distance;
        if(d>radius){*rejected=1;return RF_OK;}
    }
    *rejected=0;return RF_OK;
}
int rf_render_queue_append(const rf_visibility_frustum *frustum,const float cull_position[3],
    const rf_render_queue_record *entry,rf_render_queue_record *records,uint32_t capacity,
    uint32_t *count,uint32_t *accepted)
{
    uint32_t rejected,j;rf_render_queue_record *out;int status;
    if(!entry || !count || !accepted || capacity>2048 || *count>capacity || (capacity && !records))return RF_RANGE;
    for(j=0;j<3;j++)if(!isfinite(entry->position[j]))return RF_RANGE;
    status=rf_visibility_sphere_reject(frustum,cull_position,entry->radius,&rejected);if(status)return status;
    if(rejected || (entry->callback && *count==capacity)){*accepted=0;return RF_OK;}
    if(!entry->callback){*accepted=1;return RF_OK;}
    out=records+*count;
    out->object=entry->object;memcpy(out->position,entry->position,sizeof(out->position));out->radius=entry->radius;
    out->sorted=entry->sorted;out->drawn=0;out->grouped=0;out->lighting=entry->lighting;out->lighting_flag=entry->lighting_flag;
    out->plane=entry->plane;out->minimum=entry->minimum;out->maximum=entry->maximum;out->callback=entry->callback;
    ++*count;*accepted=1;return RF_OK;
}
static double render_plane_distance(const float plane[4],const float point[3])
{
    return (((double)plane[2]*point[2]+(double)plane[1]*point[1])+
        (double)plane[0]*point[0])+(double)plane[3];
}
static void render_sort(uint32_t *order,uint32_t count,const float *distances)
{
    uint32_t gap,i,j;
    for(gap=count/2;gap;gap/=2)for(i=gap;i<count;i++) {
        j=i;
        while(j>=gap && distances[order[j-gap]]<distances[order[j]]) {
            uint32_t swap=order[j-gap];order[j-gap]=order[j];order[j]=swap;j-=gap;
        }
    }
}
static int render_before(const rf_render_room_entry *entry,const float camera[3],const rf_render_room_split *split)
{
    double threshold;float edge;
    if(!split || !(split->enabled&255u))return 1;
    threshold=(double)split->base_y+split->height;
    if(threshold>=camera[1]) {
        edge=(entry->bounds&2u)?entry->maximum_y:entry->group.sphere.position[1]+entry->group.sphere.radius;
        return threshold<edge;
    }
    edge=(entry->bounds&1u)?entry->minimum_y:entry->group.sphere.position[1]-entry->group.sphere.radius;
    return threshold>=edge;
}
int rf_render_room_order(const rf_render_room_entry *entries,uint32_t count,const float camera[3],
    const rf_render_room_split *split,uint32_t *order,float *distances,uint32_t *scratch,uint32_t *before)
{
    uint32_t i,j,groups=0,ordinary=0,written=0,pass,*plain,*flags;int status;
    if(!camera || !before || count>2048 || (count && (!entries || !order || !distances || !scratch)))return RF_RANGE;
    for(j=0;j<3;j++)if(!isfinite(camera[j]))return RF_RANGE;
    if(split && (!isfinite(split->base_y) || !isfinite(split->height)))return RF_RANGE;
    for(i=0;i<count;i++) {
        uint32_t index;float distance;
        const rf_render_group_entry *entry=&entries[i].group;
        status=rf_render_sphere_order(&entry->sphere,1,camera,&index,&distance);if(status)return status;
        if(entry->has_plane)for(j=0;j<4;j++)if(!isfinite(entry->plane[j]))return RF_RANGE;
        if(entries[i].bounds&~3u)return RF_RANGE;
        if((entries[i].bounds&1u) && !isfinite(entries[i].minimum_y))return RF_RANGE;
        if((entries[i].bounds&2u) && !isfinite(entries[i].maximum_y))return RF_RANGE;
        if(split && (split->enabled&255u) &&
           ((! (entries[i].bounds&1u) && !isfinite(entry->sphere.position[1]-entry->sphere.radius)) ||
            (! (entries[i].bounds&2u) && !isfinite(entry->sphere.position[1]+entry->sphere.radius))))return RF_RANGE;
    }
    if(!count){*before=0;return RF_OK;}
    plain=scratch+count;flags=plain+count;memset(flags,0,count*sizeof(*flags));
    for(i=0;i<count;i++) {
        uint32_t index;const rf_render_group_entry *entry=&entries[i].group;
        rf_render_sphere_order(&entry->sphere,1,camera,&index,distances+i);
        if(!(entry->sphere.sorted&255u)){order[written++]=i;flags[i]=1;}
        else if(entry->has_plane)scratch[groups++]=i;
    }
    render_sort(scratch,groups,distances);
    /* Membership must be known before either partition dispatches. A child
     * of an after-surface group must not enter the before-surface plain list. */
    for(i=0;i<groups;i++) {
        const rf_render_group_entry *group=&entries[scratch[i]].group;
        float side=(float)render_plane_distance(group->plane,camera);
        for(j=0;j<count;j++)if(!(flags[j]&1u) && !entries[j].group.has_plane &&
            ((side<0)!=(render_plane_distance(group->plane,entries[j].group.sphere.position)<0)))flags[j]|=2u;
    }
    for(i=0;i<count;i++)if(!flags[i] && !entries[i].group.has_plane)plain[ordinary++]=i;
    render_sort(plain,ordinary,distances);
    for(pass=0;pass<2;pass++) {
        for(i=0;i<groups;i++) {
            uint32_t group=scratch[i];float side;
            if(render_before(entries+group,camera,split)!=(pass==0))continue;
            side=(float)render_plane_distance(entries[group].group.plane,camera);
            for(j=0;j<count;j++)if(!(flags[j]&1u) && !entries[j].group.has_plane &&
                ((side<0)!=(render_plane_distance(entries[group].group.plane,entries[j].group.sphere.position)<0))) {
                order[written++]=j;flags[j]|=1u;
            }
            order[written++]=group;flags[group]|=1u;
        }
        for(i=0;i<ordinary;i++)if(render_before(entries+plain[i],camera,split)==(pass==0))order[written++]=plain[i];
        if(!pass)*before=written;
    }
    return RF_OK;
}
int rf_render_group_order(const rf_render_group_entry *entries,uint32_t count,const float camera[3],
    uint32_t *order,float *distances,uint32_t *scratch)
{
    uint32_t i,j,groups=0,written=0,ordinary,*drawn;int status;
    if(!camera || count>2048 || (count && (!entries || !order || !distances || !scratch)))return RF_RANGE;
    for(j=0;j<3;j++)if(!isfinite(camera[j]))return RF_RANGE;
    /* Validate before writing caller storage, using the ordinary key contract. */
    for(i=0;i<count;i++) {
        uint32_t index;float distance;
        status=rf_render_sphere_order(&entries[i].sphere,1,camera,&index,&distance);if(status)return status;
        if(entries[i].has_plane)for(j=0;j<4;j++)if(!isfinite(entries[i].plane[j]))return RF_RANGE;
    }
    if(!count)return RF_OK;
    drawn=scratch+count;memset(drawn,0,count*sizeof(*drawn));
    for(i=0;i<count;i++) {
        uint32_t index;
        rf_render_sphere_order(&entries[i].sphere,1,camera,&index,distances+i);
        if(!(entries[i].sphere.sorted&255u)){order[written++]=i;drawn[i]=1;}
        else if(entries[i].has_plane)scratch[groups++]=i;
    }
    render_sort(scratch,groups,distances);
    for(i=0;i<groups;i++) {
        uint32_t group=scratch[i];float side=(float)render_plane_distance(entries[group].plane,camera);
        for(j=0;j<count;j++)if(!drawn[j] && !entries[j].has_plane &&
            ((side<0)!=(render_plane_distance(entries[group].plane,entries[j].sphere.position)<0))) {
            order[written++]=j;drawn[j]=1;
        }
        order[written++]=group;drawn[group]=1;
    }
    ordinary=written;
    for(i=0;i<count;i++)if(!drawn[i])order[written++]=i;
    render_sort(order+ordinary,written-ordinary,distances);
    return RF_OK;
}
int rf_render_sphere_order(const rf_render_sphere *entries,uint32_t count,const float camera[3],
    uint32_t *order,float *distances)
{
    uint32_t i,j,first=0,n=0;
    if(!camera || count>2048 || (count && (!entries || !order || !distances)))return RF_RANGE;
    for(j=0;j<3;j++)if(!isfinite(camera[j]))return RF_RANGE;
    for(i=0;i<count;i++) {
        double length=0;
        if(!isfinite(entries[i].radius))return RF_RANGE;
        for(j=0;j<3;j++) {
            float delta=entries[i].position[j]-camera[j];
            if(!isfinite(entries[i].position[j]) || !isfinite(delta))return RF_RANGE;
            length+=(double)delta*delta;
        }
        if(length>(double)FLT_MAX*FLT_MAX)return RF_RANGE;
    }
    for(i=0;i<count;i++) {
        distances[i]=0;
        if(!(entries[i].sorted&255u))order[first++]=i;
    }
    for(i=0;i<count;i++)if(entries[i].sorted&255u) {
        float delta[3];
        for(j=0;j<3;j++)delta[j]=entries[i].position[j]-camera[j];
        distances[i]=entries[i].radius<0?-FLT_MAX:(float)sqrt(((double)delta[0]*delta[0]+
            (double)delta[1]*delta[1])+(double)delta[2]*delta[2]);
        order[first+n++]=i;
    }
    if(n)render_sort(order+first,n,distances);
    return RF_OK;
}
static int valid(const rf_visibility *s)
{
    return s && (!s->count || (s->rooms && s->order)) && s->visible_count<=s->count;
}
int rf_particle_world_billboard(const rf_visibility_camera *camera,const float position[3],
    float angle,float radius,uint32_t width,uint32_t height,rf_particle_screen_polygon *out)
{
    rf_particle_projected_point center={0};rf_particle_billboard_packet packet;
    const rf_visibility_projection *view;float delta[3];uint32_t i,j;int status;
    if(!camera || !position || !out || !isfinite(angle) || !isfinite(radius) || radius<0 || !width || !height)return RF_RANGE;
    view=&camera->projection;
    for(i=0;i<3;i++) {
        if(!isfinite(position[i]) || !isfinite(view->origin[i]) || !isfinite(camera->view.scale[i]))return RF_RANGE;
        delta[i]=position[i]-view->origin[i];
        for(j=0;j<3;j++)if(!isfinite(view->matrix[i*3+j]))return RF_RANGE;
    }
    for(i=0;i<3;i++)center.camera[i]=(float)(((double)view->matrix[i*3]*delta[0]+
        (double)view->matrix[i*3+1]*delta[1])+(double)view->matrix[i*3+2]*delta[2]);
    if(!(view->perspective&255u))center.camera[2]=view->flat_depth;
    status=rf_particle_project(&view->projection,&center);if(status)return status;
    if(!(center.flags&1u)){*out=(rf_particle_screen_polygon){0};return RF_OK;}
    status=rf_particle_billboard_prepare(center.camera,angle,radius,width,height,camera->view.scale,&view->clip,&packet);
    if(status)return status;
    return rf_particle_billboard_project(&view->projection,&view->clip,&packet,out);
}
int rf_particle_laser(const rf_visibility_camera *camera,const float head[3],float head_width,
    const float tail[3],float tail_width,rf_particle_screen_polygon *out)
{
    const rf_visibility_projection *view;rf_particle_projected_point end[2]={{{0}}};const float *at[2]={head,tail};float width[2]={head_width,tail_width};
    float across,down,length,widest,angle=0,turn[2],middle[2];uint32_t i,j,k;int status;
    static const uint8_t corner[4][2]={{0,1},{1,1},{1,0},{0,0}}; /* the tail's end, the far side */
    if(!camera || !head || !tail || !out || !isfinite(head_width) || !isfinite(tail_width))return RF_RANGE;
    view=&camera->projection;
    for(i=0;i<2;i++) {
        float delta[3];
        for(k=0;k<3;k++){if(!isfinite(at[i][k]))return RF_RANGE;delta[k]=at[i][k]-view->origin[k];}
        for(j=0;j<3;j++)end[i].camera[j]=(float)(((double)view->matrix[j*3]*delta[0]+(double)view->matrix[j*3+1]*delta[1])+(double)view->matrix[j*3+2]*delta[2]);
        if(!(view->perspective&255u))end[i].camera[2]=view->flat_depth;
        status=rf_particle_project(&view->projection,end+i);if(status)return status;
        if(end[i].flags&2u){*out=(rf_particle_screen_polygon){0};return RF_OK;}
        width[i]=(float)((double)view->projection.half_width*width[i]*camera->view.scale[0]/end[i].camera[2]);
    }
    if(rf_particle_clip_code(&view->clip,end[0].camera)&rf_particle_clip_code(&view->clip,end[1].camera)){*out=(rf_particle_screen_polygon){0};return RF_OK;}
    down=(float)((double)end[1].screen[1]-end[0].screen[1]);across=(float)((double)end[1].screen[0]-end[0].screen[0]);
    length=(float)sqrt((double)down*down+(double)across*across);
    widest=width[1]>width[0]?width[1]:width[0];if(widest<1)widest=1;
    if(length<widest) {
        float more=(float)((double)widest-length);
        for(i=0;i<2;i++){width[i]=(float)((double)more+width[i]);if(width[i]>widest)width[i]=widest;}
        if(fabsf(across)>.01f)angle=(float)atan2(down,across);
        length=widest;
    } else if(across!=0 || down!=0)angle=(float)atan2(down,across);
    for(k=0;k<2;k++){middle[k]=(float)(((double)end[0].screen[k]+end[1].screen[k])*.5);if(width[k]<1)width[k]=1;}
    turn[0]=(float)cos(angle);turn[1]=(float)sin(angle);
    *out=(rf_particle_screen_polygon){0};out->count=4;
    for(i=0;i<4;i++) {
        uint32_t side=corner[i][0];float along=length*(side?.5f:-.5f),off=width[side]*(corner[i][1]?.5f:-.5f);rf_particle_screen_vertex *v=out->vertices+i;
        memcpy(v->camera,end[side].camera,12);v->reciprocal_z=end[side].reciprocal_z;
        v->screen[0]=(float)((double)along*turn[0]+(double)off*turn[1]+middle[0]);v->screen[1]=(float)((double)along*turn[1]-(double)off*turn[0]+middle[1]);
        v->uv[0]=(float)side;v->uv[1]=(float)corner[i][1];
    }
    return RF_OK;
}
int rf_visibility_camera_setup(const rf_visibility_camera_parameters *p,rf_visibility_camera *out)
{
    rf_visibility_camera value;rf_visibility_view_scale scales;uint32_t i,j;int status;
    if(!p || !out || !isfinite(p->depth_offset))return RF_RANGE;
    status=rf_visibility_view_scale_build(&p->viewport,&scales);if(status)return status;
    value=*out;
    memcpy(value.view.origin,p->origin,sizeof(p->origin));memcpy(value.view.basis,p->basis,sizeof(p->basis));
    memcpy(value.view.scale,scales.scale,sizeof(scales.scale));
    value.view.near_distance=p->near_distance;value.view.far_distance=p->viewport.far_distance;
    value.view.perspective=p->viewport.perspective;value.view.far_enabled=p->far_enabled;
    status=rf_visibility_frustum_build(&value.view,&value.frustum);if(status)return status;
    memcpy(value.projection.origin,p->origin,sizeof(p->origin));
    for(i=0;i<3;i++)for(j=0;j<3;j++) {
        value.projection.matrix[i*3+j]=p->basis[i*3+j]*scales.scale[i];
        if(!isfinite(value.projection.matrix[i*3+j]))return RF_RANGE;
    }
    value.projection.flat_depth=scales.flat_depth;value.projection.perspective=p->viewport.perspective;
    value.projection.clip.enabled=p->clip_enabled;value.projection.clip.depth_enabled=p->viewport.perspective;
    value.projection.clip.far_enabled=p->far_enabled;value.projection.clip.far_distance=value.frustum.scaled_far;
    value.projection.projection.clamp=p->projection_clamp;value.projection.projection.depth_offset=p->depth_offset;
    value.projection.projection.half_width=scales.half[0];value.projection.projection.half_height=scales.half[1];
    value.projection.projection.origin_x=p->viewport.x;value.projection.projection.origin_y=p->viewport.y;
    *out=value;return RF_OK;
}
int rf_visibility_view_scale_build(const rf_visibility_viewport *v,rf_visibility_view_scale *out)
{
    rf_visibility_view_scale value;float aspect,factor,far;double depth;uint32_t i;
    if(!v || !out || v->width<=0 || v->height<=0 || !isfinite(v->pixel_aspect) || v->pixel_aspect<=0 ||
       !isfinite(v->fov) || v->fov<=0 || !isfinite(v->far_distance) || ((v->perspective&255u) && v->fov>=180))return RF_RANGE;
    aspect=(float)(((double)v->height*v->pixel_aspect)/v->width);
    value.half[0]=(float)((double)v->width*0.5);value.half[1]=(float)((double)v->height*0.5);
    value.center[0]=(float)((double)v->x+value.half[0]);value.center[1]=(float)((double)v->y+value.half[1]);
    if(!(v->perspective&255u))factor=(float)((double)v->fov*0.5);
    else factor=v->fov<2?v->fov:(float)tan((double)v->fov*0.01745329238474369049*0.5);
    far=v->far_distance<31.25f?31.25f:v->far_distance>=1000.0f?1000.0f:v->far_distance;
    value.flat_depth=0.9800000190734863f;
    depth=(v->perspective&255u)?(double)value.flat_depth/far:value.flat_depth;
    value.scale[2]=(float)depth;value.scale[0]=(float)(depth/factor);
    value.scale[1]=(float)(depth/((double)factor*aspect));
    value.inverse_depth_scale=(float)(1.0/depth);
    for(i=0;i<3;i++)if(!isfinite(value.scale[i]) || value.scale[i]<=0)return RF_RANGE;
    if(!isfinite(value.inverse_depth_scale))return RF_RANGE;
    *out=value;return RF_OK;
}
int rf_visibility_plane_normal(const float normal[3],const float point[3],rf_visibility_plane *plane)
{
    static const uint32_t corners[8]={4,0,5,1,7,3,6,2};
    rf_visibility_plane value;uint32_t i,bits=0;
    if(!normal || !point || !plane)return RF_RANGE;
    for(i=0;i<3;i++) {
        if(!isfinite(normal[i]) || !isfinite(point[i]))return RF_RANGE;
        value.normal[i]=normal[i];bits=(bits<<1)|(normal[i]>0);
    }
    value.distance=(float)(-(((double)normal[2]*point[2]+(double)normal[1]*point[1])+(double)normal[0]*point[0]));
    if(!isfinite(value.distance))return RF_RANGE;
    value.corner=corners[bits];*plane=value;return RF_OK;
}
int rf_visibility_plane_points(const float a[3],const float b[3],const float c[3],rf_visibility_plane *plane)
{
    float first[3],second[3],normal[3];double inverse;uint32_t i;
    if(!a || !b || !c || !plane)return RF_RANGE;
    for(i=0;i<3;i++) {
        if(!isfinite(a[i]) || !isfinite(b[i]) || !isfinite(c[i]))return RF_RANGE;
        first[i]=b[i]-a[i];second[i]=c[i]-b[i];
    }
    for(i=0;i<3;i++) {
        uint32_t j=(i+1)%3,k=(i+2)%3;
        normal[i]=(float)((double)first[j]*second[k]-(double)first[k]*second[j]);
    }
    inverse=1.0/sqrt(((double)normal[0]*normal[0]+(double)normal[1]*normal[1])+(double)normal[2]*normal[2]);
    if(!isfinite(inverse))return RF_RANGE;
    for(i=0;i<3;i++)normal[i]=(float)(normal[i]*inverse);
    return rf_visibility_plane_normal(normal,a,plane);
}
int rf_visibility_frustum_build(const rf_visibility_view *v,rf_visibility_frustum *out)
{
    rf_visibility_frustum value;float corners[4][3],normal[3],point[3],sx,sy;
    static const int signs[4][2]={{1,1},{-1,1},{-1,-1},{1,-1}};
    static const unsigned char edge[4][2]={{2,1},{0,3},{3,2},{1,0}};
    uint32_t i,j;int status;
    if(!v || !out || !isfinite(v->far_distance) || !isfinite(v->near_distance))return RF_RANGE;
    for(i=0;i<3;i++)if(!isfinite(v->origin[i]) || !isfinite(v->scale[i]) || v->scale[i]<=0)return RF_RANGE;
    for(i=0;i<9;i++)if(!isfinite(v->basis[i]))return RF_RANGE;
    value=*out;value.scaled_far=v->far_distance*v->scale[2];value.scaled_near=v->near_distance*v->scale[2];
    sx=v->scale[2]/v->scale[0];sy=v->scale[2]/v->scale[1];
    if(!isfinite(sx) || !isfinite(sy) || !isfinite(value.scaled_far) || !isfinite(value.scaled_near))return RF_RANGE;
    for(i=0;i<4;i++)for(j=0;j<3;j++) {
        float y=v->basis[3+j]*(signs[i][1]>0?sy:-sy),x=v->basis[j]*(signs[i][0]>0?sx:-sx);
        corners[i][j]=((v->origin[j]+v->basis[6+j])+y)+x;
    }
    for(i=0;i<4;i++) {
        if(v->perspective&255u)status=rf_visibility_plane_points(v->origin,corners[edge[i][0]],corners[edge[i][1]],value.planes+i);
        else {
            uint32_t axis=i/2,corner=i==0||i==3?1:i==1?0:2;
            for(j=0;j<3;j++)normal[j]=(i&1u)?v->basis[axis*3+j]:-v->basis[axis*3+j];
            status=rf_visibility_plane_normal(normal,corners[corner],value.planes+i);
        }
        if(status)return status;value.masks[i]=4u<<i;
    }
    value.count=4;
    if(v->perspective&255u) {
        for(j=0;j<3;j++)normal[j]=-v->basis[6+j];
        status=rf_visibility_plane_normal(normal,v->origin,value.planes+4);if(status)return status;
        value.masks[4]=128;value.count=5;
        if(v->far_enabled&255u) {
            for(j=0;j<3;j++)point[j]=v->origin[j]+(float)(v->basis[6+j]*v->far_distance);
            status=rf_visibility_plane_normal(v->basis+6,point,value.planes+5);if(status)return status;
            value.masks[5]=2;value.count=6;
        }
    }
    *out=value;return RF_OK;
}
int rf_visibility_portal_classify(const float camera[3],const float minimum[3],const float maximum[3],
    const rf_visibility_plane *planes,uint32_t count,uint32_t *action)
{
    static const unsigned char high[8][3]={{1,1,0},{1,0,0},{0,0,0},{0,1,0},{1,1,1},{1,0,1},{0,0,1},{0,1,1}};
    uint32_t i,j;int inside=1;
    if(!camera || !minimum || !maximum || !action || (count && !planes))return RF_RANGE;
    for(i=0;i<3;i++) {
        float low,upper;
        if(!isfinite(camera[i]) || !isfinite(minimum[i]) || !isfinite(maximum[i]) || minimum[i]>maximum[i])return RF_RANGE;
        low=minimum[i]-1.0f;upper=maximum[i]+1.0f;
        if(camera[i]<low || camera[i]>upper)inside=0;
    }
    if(inside){*action=RF_PORTAL_FULL_VIEW;return RF_OK;}
    for(i=0;i<count;i++) {
        float point[3];double distance;
        if(planes[i].corner>=8 || !isfinite(planes[i].distance))return RF_RANGE;
        for(j=0;j<3;j++) {
            if(!isfinite(planes[i].normal[j]))return RF_RANGE;
            point[j]=high[planes[i].corner][j]?maximum[j]:minimum[j];
        }
        distance=((double)point[2]*planes[i].normal[2]+(double)point[1]*planes[i].normal[1])+
            (double)point[0]*planes[i].normal[0]+planes[i].distance;
        if(distance>0){*action=RF_PORTAL_REJECT;return RF_OK;}
    }
    *action=RF_PORTAL_PROJECT;return RF_OK;
}
int rf_visibility_begin_render(rf_visibility *s)
{
    uint32_t i;if(!valid(s))return RF_RANGE;
    for(i=0;i<s->count;i++)s->rooms[i].visible=0;
    return RF_OK;
}
int rf_visibility_begin_view(rf_visibility *s)
{
    uint32_t i;if(!valid(s))return RF_RANGE;
    for(i=0;i<s->count;i++){s->rooms[i].visited=0;s->rooms[i].depth=255;}
    s->visible_count=0;return RF_OK;
}
int rf_visibility_visit(rf_visibility *s,uint32_t index,const float rectangle[4],uint32_t depth)
{
    rf_room_visibility value;uint32_t i,position;
    if(!valid(s) || index>=s->count || !rectangle)return RF_RANGE;
    for(i=0;i<4;i++)if(!isfinite(rectangle[i]))return RF_RANGE;
    value=s->rooms[index];position=s->visible_count;
    if(value.visited) {
        for(position=0;position<s->visible_count;position++)if(s->order[position]==index)break;
        if(position==s->visible_count)return RF_RANGE;
        for(i=0;i<4;i++)value.rectangle[i]=i<2?
            (rectangle[i]<value.rectangle[i]?rectangle[i]:value.rectangle[i]):
            (rectangle[i]>value.rectangle[i]?rectangle[i]:value.rectangle[i]);
    } else {
        if(s->visible_count==s->count)return RF_RANGE;
        memcpy(value.rectangle,rectangle,sizeof(value.rectangle));s->visible_count++;
    }
    for(i=position;i+1<s->visible_count;i++)s->order[i]=s->order[i+1];
    s->order[s->visible_count-1]=index;
    value.visible=1;value.visited=1;value.depth=depth;s->rooms[index]=value;
    return RF_OK;
}

int rf_visibility_portals_begin_view(rf_visibility_portal_cache *cache,uint32_t count)
{
    uint32_t i;if(count && !cache)return RF_RANGE;
    for(i=0;i<count;i++)cache[i].valid=0;
    return RF_OK;
}
static int portal_resolve(rf_visibility_portal_view *view,uint32_t index)
{
    rf_visibility_portal_cache *cache=view->cache+index;
    rf_visibility_portal value=view->portals[index];uint32_t action;int status;
    if(cache->valid)return RF_OK;
    status=rf_visibility_portal_classify(view->camera->view.origin,cache->minimum,cache->maximum,
        view->camera->frustum.planes,view->camera->frustum.count,&action);
    if(status)return status;
    if(action==RF_PORTAL_FULL_VIEW) {
        value.rejected=0;value.rectangle[0]=0;value.rectangle[1]=0;
        value.rectangle[2]=(float)view->width;value.rectangle[3]=(float)view->height;
    } else if(action==RF_PORTAL_REJECT)value.rejected=1;
    else {
        rf_visibility_screen_bounds result;
        result.visible=0;memcpy(result.rectangle,value.rectangle,sizeof(result.rectangle));
        status=rf_visibility_box_project(&view->camera->projection,cache->minimum,cache->maximum,&result);
        if(status)return status;
        value.rejected=!result.visible;memcpy(value.rectangle,result.rectangle,sizeof(value.rectangle));
    }
    view->portals[index]=value;cache->valid=1;return RF_OK;
}
static int traverse(rf_visibility *s,const rf_visibility_room_links *rooms,
    const uint32_t *links,uint32_t link_count,const rf_visibility_portal *portals,
    uint32_t portal_count,uint32_t start,uint32_t special,uint32_t flags,
    const float rectangle[4],rf_visibility_frame scratch[257],rf_visibility_portal_view *view)
{
    uint32_t i,j,top=0;
    if(!valid(s) || !rooms || !scratch || !rectangle || start>=s->count ||
       (link_count && !links) || (portal_count && !portals))return RF_RANGE;
    for(i=0;i<4;i++)if(!isfinite(rectangle[i]))return RF_RANGE;
    for(i=0;i<s->count;i++) {
        if(rooms[i].first>link_count || rooms[i].count>link_count-rooms[i].first)return RF_RANGE;
        for(j=0;j<rooms[i].count;j++) {
            uint32_t p=links[rooms[i].first+j];
            if(p>=portal_count || (portals[p].rooms[0]!=i && portals[p].rooms[1]!=i))return RF_RANGE;
        }
    }
    for(i=0;i<portal_count;i++) {
        if(portals[i].rooms[0]>=s->count || portals[i].rooms[1]>=s->count)return RF_RANGE;
        for(j=0;j<4;j++)if(!isfinite(portals[i].rectangle[j]))return RF_RANGE;
    }
    scratch[0].room=start;scratch[0].depth=0;scratch[0].cursor=UINT32_MAX;
    memcpy(scratch[0].rectangle,rectangle,16);
    for(;;) {
        rf_visibility_frame *f=scratch+top;const rf_visibility_room_links *r=rooms+f->room;
        if(f->cursor==UINT32_MAX) {
            int status;
            f->cursor=0;
            if(r->blocked)f->cursor=r->count;
            else {
                status=rf_visibility_visit(s,f->room,f->rectangle,f->depth);if(status)return status;
                if((flags&1u) || (r->detail && f->room!=special))f->cursor=r->count;
            }
        }
        if(f->cursor==r->count) {
            if(!top)return RF_OK;
            s->rooms[f->room].depth=255;--top;continue;
        }
        {
            uint32_t index=links[r->first+f->cursor++];
            const rf_visibility_portal *p=portals+index;
            uint32_t next=p->rooms[p->rooms[0]==f->room?1:0];float clip[4];
            if((int32_t)s->rooms[f->room].depth>(int32_t)s->rooms[next].depth)continue;
            if(view){int status=portal_resolve(view,index);if(status)return status;}
            if(p->rejected)continue;
            for(i=0;i<4;i++)clip[i]=i<2?
                (f->rectangle[i]>p->rectangle[i]?f->rectangle[i]:p->rectangle[i]):
                (f->rectangle[i]<p->rectangle[i]?f->rectangle[i]:p->rectangle[i]);
            if(!(clip[0]<clip[2] && clip[1]<clip[3]))continue;
            if(top==256)return RF_RANGE;
            scratch[top+1].room=next;scratch[top+1].depth=f->depth+1;scratch[top+1].cursor=UINT32_MAX;
            memcpy(scratch[++top].rectangle,clip,16);
        }
    }
}
int rf_visibility_traverse(rf_visibility *s,const rf_visibility_room_links *rooms,
    const uint32_t *links,uint32_t link_count,const rf_visibility_portal *portals,
    uint32_t portal_count,uint32_t start,uint32_t special,uint32_t flags,
    const float rectangle[4],rf_visibility_frame scratch[257])
{
    return traverse(s,rooms,links,link_count,portals,portal_count,start,special,flags,rectangle,scratch,NULL);
}
int rf_visibility_traverse_projected(rf_visibility *s,const rf_visibility_room_links *rooms,
    const uint32_t *links,uint32_t link_count,rf_visibility_portal_view *view,
    uint32_t start,uint32_t special,uint32_t flags,const float rectangle[4],rf_visibility_frame scratch[257])
{
    if(!view || !view->camera || (view->count && (!view->cache || !view->portals)) ||
       view->width<=0 || view->height<=0 || view->camera->frustum.count>6)return RF_RANGE;
    return traverse(s,rooms,links,link_count,view->portals,view->count,start,special,flags,rectangle,scratch,view);
}
void rf_level_visibility_close(rf_level_visibility *state)
{
    if(!state)return;
    rf_geometry_portal_graph_close(&state->graph);free(state->storage);memset(state,0,sizeof(*state));
}
int rf_level_visibility_open(const rf_geometry *g,uint32_t budget,rf_level_visibility *out)
{
    rf_level_visibility value={0};uint64_t bytes,total;uint32_t i;int status;
    if(!g || !g->data || !out || budget<sizeof(value))return RF_RANGE;
    status=rf_geometry_portal_graph_open(g,budget-(uint32_t)sizeof(value)+(uint32_t)sizeof(value.graph),&value.graph);
    if(status)return status;
    bytes=(uint64_t)g->rooms*(sizeof(rf_room_visibility)+sizeof(rf_visibility_room_links)+8)+
        (uint64_t)value.graph.count*(sizeof(rf_visibility_portal_cache)+sizeof(rf_visibility_portal))+257*sizeof(rf_visibility_frame);
    total=sizeof(value)+value.graph.resident_bytes-sizeof(value.graph)+bytes;
    if(total>budget){status=RF_RANGE;goto fail;}
    value.storage=calloc(1,(size_t)bytes);if(!value.storage){status=RF_RANGE;goto fail;}
    value.state.rooms=(rf_room_visibility*)value.storage;value.state.count=g->rooms;
    value.state.order=(uint32_t*)(value.state.rooms+g->rooms);
    value.rooms=(rf_visibility_room_links*)(value.state.order+g->rooms);
    value.primary=(uint32_t*)(value.rooms+g->rooms);
    value.cache=(rf_visibility_portal_cache*)(value.primary+g->rooms);
    value.portals=(rf_visibility_portal*)(value.cache+value.graph.count);
    value.scratch=(rf_visibility_frame*)(value.portals+value.graph.count);
    status=rf_geometry_primary_rooms(g,value.primary,g->rooms,&value.primary_count);if(status)goto fail;
    for(i=0;i<g->rooms;i++) {
        const unsigned char *room=g->data+g->room_offsets[i];
        value.rooms[i].first=value.graph.offsets[i];value.rooms[i].count=value.graph.offsets[i+1]-value.graph.offsets[i];
        /* Loader: file +28 -> room +1 (4f0300); +34 -> room +0 (4ce110).
         * Constructor leaves the separate recursion stop at +40 zero. */
        value.rooms[i].blocked=room[28]!=0 || room[34]!=0;value.rooms[i].detail=0;
    }
    for(i=0;i<value.graph.count;i++) {
        memcpy(value.portals[i].rooms,value.graph.portals[i].rooms,8);
        memcpy(value.cache[i].minimum,value.graph.portals[i].minimum,24);
    }
    value.resident_bytes=(uint32_t)total;*out=value;return RF_OK;
fail:
    rf_level_visibility_close(&value);return status;
}
int rf_level_visibility_begin_render(rf_level_visibility *state)
{
    if(!state || !state->storage)return RF_RANGE;
    return rf_visibility_begin_render(&state->state);
}
int rf_level_visibility_view(rf_level_visibility *state,const rf_visibility_camera *camera,
    int32_t width,int32_t height,uint32_t start,uint32_t special,uint32_t flags,uint32_t enabled)
{
    rf_visibility_portal_view view;float rect[4];uint32_t i;int status;
    if(!state || !state->storage || !camera || width<=0 || height<=0 ||
       (start!=UINT32_MAX && start>=state->state.count) ||
       (special!=UINT32_MAX && special>=state->state.count))return RF_RANGE;
    for(i=0;i<state->primary_count;i++) {
        rf_room_visibility *room=state->state.rooms+state->primary[i];room->visited=0;room->depth=255;
    }
    state->state.visible_count=0;rf_visibility_portals_begin_view(state->cache,state->graph.count);
    view.camera=camera;view.cache=state->cache;view.portals=state->portals;view.count=state->graph.count;view.width=width;view.height=height;
    rect[0]=0;rect[1]=0;rect[2]=(float)width;rect[3]=(float)height;
    if(!enabled || state->primary_count<=1 || start==UINT32_MAX) {
        for(i=0;i<state->primary_count;i++) {
            uint32_t room=state->primary[i];
            if(state->rooms[room].blocked)continue;
            status=rf_visibility_visit(&state->state,room,rect,0);
            if(status)return status;
        }
        return RF_OK;
    }
    return rf_visibility_traverse_projected(&state->state,state->rooms,state->graph.links,state->graph.count*2,
        &view,start,special,flags,rect,state->scratch);
}
