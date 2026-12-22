/* ctf06 source148 repeated Driller bites through the shared terrain core.
 * Console run October24: first bite accepted, every overlapping later bite
 * refused (RF_FORMAT, cut2). Bites step along the full host basis (+X).
 * Usage: rf_driller_second_bite_probe [step=0.6] [spin degrees per bite=0] [tunnel],
 * or: console [tunnel]. Tunnel merges every later bite into the first cut. */
#include "rf/geomod_authored_post.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"second bite line%d: %s\n",__LINE__,#x);return 1;}}while(0)
static rf_geomod_template shape;
extern uint32_t geomod_merge_disabled,rf_geomod_merge_stats[4];
int main(int argc,char **argv)
{
    rf_vpp levels={0};rf_level level={0};rf_geometry geometry={0};rf_geomod_authored_post *owner=NULL;
    rf_geomod_authored_post_view a;rf_geomod_terrain *terrain=NULL;rf_collision_face_filter generated={0};
    float first[3]={41.3125f,6.73709393f,-167.045395f};
    float step=argc>1?(float)atof(argv[1]):.6f,turn=argc>2?(float)atof(argv[2]):0;int status,i,accepted=0,merge=argc>3 && !strcmp(argv[3],"tunnel"),fold=argc>3 && !strcmp(argv[3],"fold"),bites=getenv("PROBE_BITES")?atoi(getenv("PROBE_BITES")):merge||fold?25:12;
    geomod_merge_disabled=getenv("PROBE_NOMERGE")?(uint32_t)atoi(getenv("PROBE_NOMERGE")):0;
    CHECK(!rf_vpp_open(&levels,"Installed_Game/levelsm.vpp"));CHECK(!rf_level_open(&level,&levels,"ctf06.rfl"));
    CHECK(!rf_geometry_open(&geometry,&level,8*1024*1024));
    CHECK(!rf_geomod_authored_cavity_open_source(&level,&geometry,148,2*1024*1024,&owner));CHECK(!rf_geomod_authored_post_get(owner,&a));
    CHECK(!rf_geomod_template_load("build/data/driller-double.bin",&shape));generated.face_flags=256;
    {const char *cv=getenv("PROBE_VERTICES"),*cf=getenv("PROBE_FACES"),*cb=getenv("PROBE_BUDGET");
     CHECK(!rf_geomod_terrain_open(&a.source,a.source_filters,&generated,1,cv?(uint32_t)atoi(cv):4096,cf?(uint32_t)atoi(cf):1024,
        cb?(uint32_t)atoi(cb):2*1024*1024,&terrain));}
    printf("SHAPE faces %u radius %g\n",shape.face_count,shape.radius);
    if(argc>1 && !strcmp(argv[1],"bounds")) {
        float lo[3],hi[3];uint32_t v,k;memcpy(lo,a.source.vertices[0].position,12);memcpy(hi,lo,12);
        for(v=0;v<a.source.vertex_count;v++)for(k=0;k<3;k++){float x=a.source.vertices[v].position[k];if(x<lo[k])lo[k]=x;if(x>hi[k])hi[k]=x;}
        printf("SOURCE148 %g %g %g .. %g %g %g\n",lo[0],lo[1],lo[2],hi[0],hi[1],hi[2]);return 0;
    }
    if(argc>1 && !strcmp(argv[1],"console")) {
        /* Exact October24 console inputs (rf_scene_drill_trace): accepted then refused. */
        static const float c1[3]={41.3125f,6.73523426f,-167.045349f},b1[9]={1.90241607e-07f,1.80442985e-05f,-1,-0.00415339973f,0.999992311f,1.80433108e-05f,0.999992311f,0.00415339973f,2.82282059e-07f};
        static const float c2[3]={43.4918404f,6.71386909f,-167.052536f},b2[9]={-0.000541562797f,-0.00166201522f,-0.999998689f,-0.00390340947f,0.999991596f,-0.00165987946f,0.999991179f,0.00390251423f,-0.00054856611f};
        int s1=rf_geomod_terrain_cut_template_scale(terrain,&shape,c1,b1,1,999),s2=argc>2?
            rf_geomod_terrain_merge_template_checked(terrain,&shape,c2,b2,1,999,NULL,0,NULL,NULL):rf_geomod_terrain_cut_template_scale(terrain,&shape,c2,b2,1,999);
        printf("CONSOLE first %d second %d\n",s1,s2);
        rf_geomod_terrain_close(&terrain);rf_geomod_authored_post_close(&owner);rf_geometry_close(&geometry);rf_vpp_close(&levels);return s1||s2;
    }
    for(i=0;i<bites;i++){
        float c[3]={first[0]+step*i,first[1],first[2]},r=turn*i*3.14159265f/180,cs=cosf(r),sn=sinf(r);
        /* Spin about forward (+X): rows are right, up, forward. */
        float basis[9]={0,-sn,-cs,0,cs,-sn,1,0,0};rf_geomod_terrain_view view;
        status=fold?rf_geomod_terrain_cut_template_folding(terrain,&shape,c,basis,1,999,NULL,0,NULL,NULL):
            merge && i?rf_geomod_terrain_merge_template_checked(terrain,&shape,c,basis,1,999,NULL,0,NULL,NULL):
            rf_geomod_terrain_cut_template_scale(terrain,&shape,c,basis,1,999);accepted+=!status;
        CHECK(!rf_geomod_terrain_get(terrain,&view));
        {extern uint32_t rf_geomod_prepare_failure[3];if(status)printf("  FAIL stage %u status %d count %u\n",rf_geomod_prepare_failure[0],(int)rf_geomod_prepare_failure[1],rf_geomod_prepare_failure[2]);}
        printf("BITE %d x=%g status %d faces %u vertices %u resident %u peak %u\n",i+1,c[0],status,view.mesh.face_count,view.mesh.vertex_count,(unsigned)view.resident_bytes,(unsigned)view.peak_bytes);
    }
    {extern uint32_t rf_geomod_fold_stats[4];printf("FOLD folds %u bites %u refused %u\n",rf_geomod_fold_stats[0],rf_geomod_fold_stats[1],rf_geomod_fold_stats[2]);}
    printf("ACCEPTED %d merge %u in %u out %u skipped %u\n",accepted,rf_geomod_merge_stats[0],rf_geomod_merge_stats[1],rf_geomod_merge_stats[2],rf_geomod_merge_stats[3]);
    if(getenv("PROBE_STATS")){rf_geomod_terrain_view v;uint32_t f,cut=0,src=0,small=0,hist[8]={0};double area_cut=0;
        CHECK(!rf_geomod_terrain_get(terrain,&v));
        for(f=0;f<v.mesh.face_count;f++){const rf_geomod_face *q=v.mesh.faces+f;const rf_geomod_vertex *w=v.mesh.vertices+q->first;double ar=0;uint32_t k;
            for(k=1;k+1<q->count;k++){double e1[3],e2[3],x,y,z;int j;for(j=0;j<3;j++){e1[j]=w[k].position[j]-w[0].position[j];e2[j]=w[k+1].position[j]-w[0].position[j];}
                x=e1[1]*e2[2]-e1[2]*e2[1];y=e1[2]*e2[0]-e1[0]*e2[2];z=e1[0]*e2[1]-e1[1]*e2[0];ar+=.5*sqrt(x*x+y*y+z*z);}
            if(q->material==999){cut++;area_cut+=ar;}else src++;if(ar<.01)small++;hist[q->count<7?q->count:7]++;}
        {/* Distinct support planes: lower bound on faces after a perfect coplanar merge. */
         static float pl[16384][4];uint32_t np=0,g;
         for(f=0;f<v.mesh.face_count;f++){const rf_geomod_face *q=v.mesh.faces+f;const rf_geomod_vertex *w=v.mesh.vertices+q->first;double n[3]={0,0,0},len,d;uint32_t k;
            for(k=0;k<q->count;k++){const float *a=w[k].position,*b=w[(k+1)%q->count].position;n[0]+=(a[1]-b[1])*(a[2]+b[2]);n[1]+=(a[2]-b[2])*(a[0]+b[0]);n[2]+=(a[0]-b[0])*(a[1]+b[1]);}
            len=sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);if(len<1e-9)continue;for(k=0;k<3;k++)n[k]/=len;d=-(n[0]*w[0].position[0]+n[1]*w[0].position[1]+n[2]*w[0].position[2]);
            for(g=0;g<np;g++)if(fabs(pl[g][0]-n[0])<1e-3&&fabs(pl[g][1]-n[1])<1e-3&&fabs(pl[g][2]-n[2])<1e-3&&fabs(pl[g][3]-d)<1e-3)break;
            if(g==np&&np<16384){pl[np][0]=(float)n[0];pl[np][1]=(float)n[1];pl[np][2]=(float)n[2];pl[np][3]=(float)d;np++;}}
         printf("PLANES %u\n",np);}
        printf("STATS cut %u src %u tiny(<0.01m2) %u cutarea %.1f nverts3..7+ %u %u %u %u %u\n",cut,src,small,area_cut,hist[3],hist[4],hist[5],hist[6],hist[7]);}
    if(merge || fold) {
        /* Save round trip: the merged tunnel cutter must encode, decode into a
         * fresh source and rebuild the identical wall. */
        rf_geomod_terrain *loaded=NULL;rf_geomod_terrain_view before,after;uint32_t bytes;unsigned char *data;
        CHECK(!rf_geomod_terrain_history_size(terrain,&bytes));data=malloc(bytes);CHECK(data);
        CHECK(!rf_geomod_terrain_history_encode(terrain,data,bytes));
        CHECK(!rf_geomod_terrain_open(&a.source,a.source_filters,&generated,1,4096,1024,2*1024*1024,&loaded));
        CHECK(!rf_geomod_terrain_history_decode(loaded,data,bytes));
        CHECK(!rf_geomod_terrain_get(terrain,&before));CHECK(!rf_geomod_terrain_get(loaded,&after));
        printf("ROUNDTRIP bytes %u cuts %u/%u faces %u/%u vertices %u/%u\n",bytes,before.cuts,after.cuts,
            before.mesh.face_count,after.mesh.face_count,before.mesh.vertex_count,after.mesh.vertex_count);
        CHECK(before.cuts==after.cuts && before.mesh.face_count==after.mesh.face_count && before.mesh.vertex_count==after.mesh.vertex_count);
        CHECK(!memcmp(before.mesh.vertices,after.mesh.vertices,before.mesh.vertex_count*sizeof(*before.mesh.vertices)));
        /* Continuation after a load (scene reseed): the restored last cutter
         * must expose the same star kernel, and further bites merged into it
         * must build the same wall as the uninterrupted tunnel. */
        {rf_geomod_mesh_view m;float k1[3],k2[3];uint32_t s1=0,s2=0;int j;
         CHECK(!rf_geomod_terrain_cutter_get(terrain,before.cuts-1,&m,k1,&s1));
         CHECK(!rf_geomod_terrain_cutter_get(loaded,after.cuts-1,&m,k2,&s2));
         CHECK(s1 && s2 && !memcmp(k1,k2,sizeof(k1)));
         for(j=0;j<4;j++){float c[3]={first[0]+step*(bites+j),first[1],first[2]},basis[9]={0,0,-1,0,1,0,1,0,0};
             int x=rf_geomod_terrain_merge_template_checked(terrain,&shape,c,basis,1,999,NULL,0,NULL,NULL);
             int y=rf_geomod_terrain_merge_template_checked(loaded,&shape,c,basis,1,999,NULL,0,NULL,NULL);
             CHECK(x==y);}
         CHECK(!rf_geomod_terrain_get(terrain,&before));CHECK(!rf_geomod_terrain_get(loaded,&after));
         printf("CONTINUE cuts %u/%u faces %u/%u vertices %u/%u\n",before.cuts,after.cuts,
             before.mesh.face_count,after.mesh.face_count,before.mesh.vertex_count,after.mesh.vertex_count);
         CHECK(before.cuts==after.cuts && before.mesh.vertex_count==after.mesh.vertex_count &&
             !memcmp(before.mesh.vertices,after.mesh.vertices,before.mesh.vertex_count*sizeof(*before.mesh.vertices)));}
        free(data);rf_geomod_terrain_close(&loaded);
    }
    rf_geomod_terrain_close(&terrain);rf_geomod_authored_post_close(&owner);rf_geometry_close(&geometry);rf_vpp_close(&levels);return 0;
}
