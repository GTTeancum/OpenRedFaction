#ifndef RF_SCENE_PIECE_AUDIO_INC
#define RF_SCENE_PIECE_AUDIO_INC
/* Sounds of pieces that hit something. Reconstructed from RF.exe:
 *   467fd3..468063 materials.tbl "#Material Hit Sounds": ten column names, then
 *          ten rows of ten counts.
 *   468310 each pair's samples are "<row>_hit_<column><n>.wav", then the other
 *          way round with n going on, near distance 5n, volume falling by .333.
 *   4680b5..46820f foley.tbl "#Custom Sound Sets": up to four samples for one
 *          material or for "all"; 413660 picks the row, 48a930 the sample.
 * Included after campaign_foley_register, before campaign_audio_open. */
enum {SCENE_PIECE_SETS=32,SCENE_PIECE_HITS=256};
typedef struct scene_piece_sound_set {char name[36];int16_t samples[10][4];uint8_t count[10],all;} scene_piece_sound_set;
static struct {
    int16_t hits[SCENE_PIECE_HITS],first[10][10];uint8_t count[10][10];uint32_t hit_count,set_count;
    scene_piece_sound_set sets[SCENE_PIECE_SETS];
} scene_piece_audio;
uint32_t rf_scene_piece_audio[6]; /* hit samples, sets, plays, silent contacts, errors, missing files */
static const char *const scene_piece_materials[10]={"Default","Rock","Metal","Flesh","Water","Lava","Solid","Sand","Ice","Glass"};
static uint32_t scene_piece_same(const char *a,const char *b)
{
    for(;*a && *b;++a,++b){int x=*a>='A' && *a<='Z'?*a+32:*a,y=*b>='A' && *b<='Z'?*b+32:*b;if(x!=y)return 0;}
    return !*a && !*b;
}
static int32_t scene_piece_material(const char *name) /* 4686c0 */
{int32_t i;for(i=0;i<10;i++)if(scene_piece_same(name,scene_piece_materials[i]))return i;return -1;}
/* One table word: a quoted name (1), a bare word (2), or the end (0). */
static uint32_t scene_piece_word(const char **at,const char *end,char *out,uint32_t capacity)
{
    const char *p=*at;uint32_t n=0,quoted=0;
    for(;;) {
        while(p<end && (unsigned char)*p<=' ')++p;
        if(p+1<end && p[0]=='/' && p[1]=='/'){while(p<end && *p!='\n')++p;continue;}
        break;
    }
    if(p>=end){*at=p;return 0;}
    if(*p=='"'){quoted=1;++p;}
    while(p<end && (quoted?*p!='"' && *p!='\n':(unsigned char)*p>' ' && *p!='"')){if(n+1<capacity)out[n++]=*p;++p;}
    if(quoted && p<end && *p=='"')++p;
    out[n]=0;*at=p;return quoted?1:2;
}
static const char *scene_piece_section(const char *text,uint32_t bytes,const char *heading)
{
    uint32_t n=(uint32_t)strlen(heading),i,k;
    for(i=0;i+n<=bytes;i++){for(k=0;k<n;k++){int a=text[i+k],b=heading[k];if((a>='A' && a<='Z'?a+32:a)!=(b>='A' && b<='Z'?b+32:b))break;}if(k==n)return text+i+n;}
    return NULL;
}
static float scene_piece_number(const char *s)
{
    float value=0,scale=1;int negative=*s=='-';if(*s=='-' || *s=='+')++s;
    while(*s>='0' && *s<='9')value=value*10+(float)(*s++-'0');
    if(*s=='.')for(++s;*s>='0' && *s<='9';++s){scale*=.1f;value+=(float)(*s-'0')*scale;}
    return negative?-value:value;
}
/* Upper bound of extra sample slots: one per ".wav" of the sets and per count. */
static uint32_t scene_piece_audio_slots(void){return SCENE_PIECE_HITS+SCENE_PIECE_SETS*4u;}
static int16_t scene_piece_declare(const char *name,float near_distance,float volume,campaign_foley_registration *seen)
{
    int32_t id;rf_vpp_entry entry;
    if(!campaign_audio_bank.archive || rf_vpp_find(campaign_audio_bank.archive,name,&entry)){++rf_scene_piece_audio[5];return -1;}
    id=campaign_foley_register(seen,name,near_distance,volume,1);return id>=0 && id<=INT16_MAX?(int16_t)id:-1;
}
static void scene_piece_audio_hits(const char *text,uint32_t bytes,campaign_foley_registration *seen)
{
    const char *at=scene_piece_section(text,bytes,"#Material Hit Sounds"),*end=text+bytes;char word[64],name[96];
    int32_t column[10],i,j,row;uint32_t counts[10][10]={{0}},turn,n,serial;float volume;
    if(!at)return;
    for(i=0;i<10;i++){if(!scene_piece_word(&at,end,word,sizeof(word)))return;column[i]=scene_piece_material(word);}
    for(j=0;j<10;j++) {
        if(!scene_piece_word(&at,end,word,sizeof(word)))return;row=scene_piece_material(word);
        for(i=0;i<10;i++){if(!scene_piece_word(&at,end,word,sizeof(word)))return;if(row>=0 && column[i]>=0)counts[row][column[i]]=(uint32_t)scene_piece_number(word);}
    }
    for(i=0;i<10;i++)for(j=i;j<10;j++) {
        scene_piece_audio.first[i][j]=(int16_t)scene_piece_audio.hit_count;serial=1;
        for(turn=0;turn<(i==j?1u:2u);turn++)for(volume=1,n=0;n<(turn?counts[j][i]:counts[i][j]);n++) {
            int16_t id;char digits[12];uint32_t value=serial,k=0,at_name;const char *a=scene_piece_materials[turn?j:i],*b=scene_piece_materials[turn?i:j];
            if(scene_piece_audio.hit_count>=SCENE_PIECE_HITS || n>=16)break;
            for(at_name=0;*a;)name[at_name++]=*a++;
            for(a="_hit_";*a;)name[at_name++]=*a++;
            while(*b)name[at_name++]=*b++;
            do digits[k++]=(char)('0'+value%10);while((value/=10)!=0);
            while(k)name[at_name++]=digits[--k];
            memcpy(name+at_name,".wav",5);id=scene_piece_declare(name,(float)serial*5,volume,seen);
            if(id>=0){scene_piece_audio.hits[scene_piece_audio.hit_count++]=id;++scene_piece_audio.count[i][j];}
            ++serial;volume=1-(float)(serial-1)*.333f;if(volume<=0)volume=.1f;
        }
    }
    rf_scene_piece_audio[0]=scene_piece_audio.hit_count;
}
static void scene_piece_audio_sets(const char *text,uint32_t bytes,campaign_foley_registration *seen)
{
    const char *at=scene_piece_section(text,bytes,"#Custom Sound Sets"),*end=text+bytes;char word[64];scene_piece_sound_set *set=NULL;uint32_t kind;
    if(!at)return;
    while((kind=scene_piece_word(&at,end,word,sizeof(word)))!=0) {
        if(kind!=2)continue;
        if(scene_piece_same(word,"#End"))break;
        if(scene_piece_same(word,"$name:")) {
            set=NULL;if(scene_piece_word(&at,end,word,sizeof(word))!=1 || scene_piece_audio.set_count>=SCENE_PIECE_SETS)continue;
            set=scene_piece_audio.sets+scene_piece_audio.set_count++;memset(set,0,sizeof(*set));
            memcpy(set->name,word,strlen(word)<sizeof(set->name)?strlen(word)+1:sizeof(set->name));set->name[sizeof(set->name)-1]=0;
        } else if(set && scene_piece_same(word,"+sound:")) {
            int32_t row;uint32_t n,k,all;char count[16],near_word[16],volume[16];int16_t id;
            if(!scene_piece_word(&at,end,word,sizeof(word)))break;
            all=scene_piece_same(word,"all");row=all?0:scene_piece_material(word);
            if(!scene_piece_word(&at,end,count,sizeof(count)))break;n=(uint32_t)scene_piece_number(count);
            if(all)set->all=1;
            if(row>=0)set->count[row]=0;
            for(k=0;k<n && k<16;k++) {
                if(!scene_piece_word(&at,end,word,sizeof(word)))return;
                if(!word[0]){continue;} /* 434620: no file, no numbers */
                if(!scene_piece_word(&at,end,near_word,sizeof(near_word)) || !scene_piece_word(&at,end,volume,sizeof(volume)))return;
                if(row<0 || set->count[row]>=4)continue;
                id=scene_piece_declare(word,scene_piece_number(near_word),scene_piece_number(volume),seen);
                if(id>=0)set->samples[row][set->count[row]++]=id;
            }
        }
    }
    rf_scene_piece_audio[1]=scene_piece_audio.set_count;
}
/* After the foley groups are registered. Files that are not there are left out. */
static void scene_piece_audio_open(rf_vpp *tables,const char *foley,uint32_t foley_bytes)
{
    rf_vpp_entry entry;char *text;campaign_foley_registration seen={0};
    memset(&scene_piece_audio,0,sizeof(scene_piece_audio));memset(rf_scene_piece_audio,0,sizeof(rf_scene_piece_audio));
    if(!rf_vpp_find(tables,"materials.tbl",&entry) && entry.size && entry.size<=65536 && (text=malloc(entry.size))!=NULL) {
        if(!rf_vpp_read(tables,&entry,0,text,entry.size))scene_piece_audio_hits(text,entry.size,&seen);
        free(text);
    }
    scene_piece_audio_sets(foley,foley_bytes,&seen);
}
static int32_t scene_piece_set_find(const char *name) /* 4689a0 */
{uint32_t i;for(i=0;name && name[0] && i<scene_piece_audio.set_count;i++)if(scene_piece_same(name,scene_piece_audio.sets[i].name))return (int32_t)i;return -1;}
#endif
