/* Radio messages: their table, clicks, voice delay and box (scene_persona_box.inc). */
/* rf_hud_assets is private to hud_assets.c: a stand-in for what the box asks of it. */
#define rf_hud_assets_glyph test_glyph
#define rf_hud_assets_text_width test_text_width
#define rf_hud_assets_font_height test_font_height
#define rf_hud_assets_position test_position
#define rf_hud_assets_color test_color
#include "../src/diagnostic/scene.c"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"persona line %d: %s\n",__LINE__,#x);return 1;}}while(0)
static uint32_t rects,glyphs,portraits;static float lowest;
static int sink(void *context,const rf_particle_draw_vertex *v,uint32_t count,const rf_image *image,uint32_t mode)
{
    (void)context;(void)mode;if(count!=4)return RF_RANGE;
    if(!image)++rects;else if(image==&scene_persona.pictures[1].image)++portraits;else ++glyphs;
    if(v[2].screen[1]>lowest)lowest=v[2].screen[1];
    return RF_OK;
}
struct rf_hud_assets {int unused;};
static unsigned char pixel[4];static const rf_image letter={1,1,pixel,4};
int rf_hud_assets_glyph(const rf_hud_assets *a,uint32_t font,uint32_t code,rf_hud_glyph *out)
{(void)a;(void)font;(void)code;memset(out,0,sizeof(*out));out->advance=8;out->sprite.image=&letter;out->sprite.width=8;out->sprite.height=12;return RF_OK;}
int rf_hud_assets_text_width(const rf_hud_assets *a,uint32_t font,const char *text,uint32_t *out){(void)a;(void)font;*out=8*(uint32_t)strlen(text);return RF_OK;}
uint32_t rf_hud_assets_font_height(const rf_hud_assets *a,uint32_t font){(void)a;(void)font;return 12;}
int rf_hud_assets_position(const rf_hud_assets *a,uint32_t row,int32_t xy[2]){(void)a;xy[0]=row==33?250:0;xy[1]=row==30?10:row==36?100:0;return RF_OK;}
uint32_t rf_hud_assets_color(const rf_hud_assets *a,uint32_t index){(void)a;(void)index;return 0xff808080u;}
int main(void)
{
    static const char table[]="#Personas\n$Name: \"Eos\"\n$Image: \"eos.tga\"\n$Name: \"Hendrix\"\n$Display Name: \"Mr. Hendrix\"\n$Image: \"hendrix.tga\"\n#End\n";
    static rf_level_event e;static rf_level_message m;static rf_hud_assets a;static unsigned char portrait[16];uint32_t i;
    CHECK(!rf_hud_personas_read(table,sizeof(table)-1,scene_persona.rows,SCENE_PERSONAS,&scene_persona.count) && scene_persona.count==2);
    CHECK(!strcmp(scene_persona.rows[1].name,"Hendrix") && !strcmp(scene_persona.rows[1].display,"Mr. Hendrix") && !strcmp(scene_persona.rows[1].image,"hendrix.tga") && !scene_persona.rows[0].display[0]);
    CHECK(!rf_hud_personas_read(table,sizeof(table)-1,scene_persona.rows,1,&i) && i==1);
    scene_persona.pictures[1].image.rgba=portrait;scene_persona.pictures[1].image.width=scene_persona.pictures[1].image.height=2;scene_persona.pictures[1].width=scene_persona.pictures[1].height=2;
    scene_persona.samples[0]=scene_persona.samples[1]=-1;rf_tick_frames=1;
    for(i=0;i<60;i++)strcat(m.text,"radio ");
    /* Not a radio, no speaker, a speaker the table lacks: plain text as before. */
    e.uid=9;e.values[0]=1;CHECK(!scene_persona_start(&e,&m,1000));
    e.flags[0]=1;e.values[0]=-1;CHECK(!scene_persona_start(&e,&m,1000));e.values[0]=2;CHECK(!scene_persona_start(&e,&m,1000));
    CHECK(!scene_persona_draw(&a,sink,NULL,0) && !rects);
    e.values[0]=1;CHECK(scene_persona_start(&e,&m,1000) && scene_persona.index==1 && scene_persona.uid==9);
    CHECK(!scene_persona_draw(&a,sink,NULL,0) && rects==6 && portraits==1 && lowest==114+2); /* the lower edge */
    CHECK(glyphs==11+8*29); /* the name, and no more than eight lines of 250 */
    rects=0;lowest=0;CHECK(!scene_persona_draw(&a,sink,NULL,1) && lowest==216);
    /* No voice: the clicks still come, and the box goes after six seconds and .75 more. */
    scene_persona_tick(1349);CHECK(scene_persona.voice_due>=0);scene_persona_tick(1351);CHECK(scene_persona.voice_due<0 && scene_persona.close_due>=0);
    scene_persona_tick(1500);CHECK(scene_persona.close_due<0 && scene_persona.target==1);scene_persona_tick(6990);CHECK(scene_persona.target==1);
    scene_persona_tick(7001);CHECK(scene_persona.target==0 && scene_persona.index==1);
    for(i=0;scene_persona.index>=0 && i<1000;i++)CHECK(!scene_persona_draw(&a,sink,NULL,0));
    CHECK(i>=44 && i<=47 && scene_persona.uid==9);
    scene_persona_stop();CHECK(scene_persona.uid==UINT32_MAX);
    puts("SCENE_PERSONA PASS");return 0;
}
