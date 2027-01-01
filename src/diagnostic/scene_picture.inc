/* One interface picture with the size its file has. Console textures need power
 * of two sides, so the picture sits in the corner of a larger one and its last
 * row and column are repeated once for filtering. */
typedef struct scene_picture {rf_image image;uint32_t width,height;} scene_picture;
static void scene_picture_close(scene_picture *p){rf_image_close(&p->image);memset(p,0,sizeof(*p));}
static int scene_picture_open(scene_picture *p,rf_vpp *ui,rf_vpp *maps,uint32_t map_count,const char *name,uint32_t budget)
{
    rf_vpp_entry entry;rf_vpp *archive=ui;unsigned char header[18];uint32_t i,side[2],k;int status;
    scene_picture_close(p);status=rf_vpp_find(ui,name,&entry);
    for(i=0;status==RF_NOT_FOUND && i<map_count;i++){archive=maps+i;status=rf_vpp_find(archive,name,&entry);}
    if(!status)status=rf_vpp_read(archive,&entry,0,header,sizeof(header));
    if(status)return status;
    p->width=header[12]|(uint32_t)header[13]<<8;p->height=header[14]|(uint32_t)header[15]<<8;
    if(!p->width || !p->height || p->width>1024 || p->height>1024){memset(p,0,sizeof(*p));return RF_FORMAT;}
    side[0]=p->width;side[1]=p->height;
    for(k=0;k<2;k++){uint32_t want=side[k];side[k]=1;while(side[k]<want)side[k]*=2;}
    p->image.width=side[0];p->image.height=side[1];p->image.bytes=side[0]*side[1]*4;p->image.source_format=7;
    status=p->image.bytes>budget?RF_RANGE:rf_image_allocate_pixels(&p->image);
    if(!status) {
        memset(p->image.rgba,0,p->image.bytes);
        status=rf_image_tga_into(&p->image,0,0,p->width,p->height,archive,&entry);
    }
    if(status){p->image.rgba?scene_picture_close(p):(void)memset(p,0,sizeof(*p));return status;}
    if(p->width<side[0])for(i=0;i<p->height;i++)memcpy(rf_image_pixel(&p->image,p->width,i),rf_image_pixel(&p->image,p->width-1,i),4);
    if(p->height<side[1])for(i=0;i<p->width+(p->width<side[0]);i++)
        memcpy(rf_image_pixel(&p->image,i,p->height),rf_image_pixel(&p->image,i,p->height-1),4);
    return RF_OK;
}
/* 50d2a0: the whole picture at its own size. */
static int scene_picture_draw(rf_scene_particle_sink sink,void *context,const scene_picture *p,float x,float y,uint32_t color)
{
    rf_particle_draw_vertex v[4]={{0}};uint32_t k;
    if(!p->image.rgba)return RF_OK;
    for(k=0;k<4;k++) {
        uint32_t right=k==1 || k==2,bottom=k>=2;
        v[k].screen[0]=x+(right?(float)p->width:0);v[k].screen[1]=y+(bottom?(float)p->height:0);
        v[k].uv[0]=right?(float)p->width/(float)p->image.width:0;v[k].uv[1]=bottom?(float)p->height/(float)p->image.height:0;
        v[k].reciprocal_w=1;v[k].argb=color;
    }
    return sink(context,v,4,&p->image,RF_PARTICLE_NORMAL_MODE);
}
