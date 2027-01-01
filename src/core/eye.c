#include "rf/eye.h"
#include "rf/finite.h"
#include "rf/timer.h"
#include "rf/movement.h"
#include <math.h>
#include <string.h>
static int crouched(int32_t state) { return state >= 8 && state <= 10; }
static float spawn_atan(float y,float x)
{
    long double angle;
    if(x==0)return y==0?0:y>0?1.5707963705062866211f:-1.5707963705062866211f;
#if defined(__i386__) && !defined(_MSC_VER)
    __asm__ volatile("flds %1; fdivs %2; fld1; fpatan; fstpt %0"
        :"=m"(angle):"m"(y),"m"(x):"st","st(1)");
#else
    angle=atanl((long double)y/x);
#endif
    if(x<0)angle+=(long double)3.1415927410125732422f;
    return (float)angle;
}
static long double spawn_trig(float angle,int cosine)
{
#if defined(__i386__) && !defined(_MSC_VER)
    long double value;
    if(cosine) __asm__ volatile("flds %1; fcos; fstpt %0":"=m"(value):"m"(angle):"st");
    else __asm__ volatile("flds %1; fsin; fstpt %0":"=m"(value):"m"(angle):"st");
    return value;
#else
    return cosine?cosl(angle):sinl(angle);
#endif
}
int rf_look_spawn_angles(const float orientation[9],const float physics_orientation[9],
    const uint32_t rotation[3],rf_spawn_look_angles *result)
{
    rf_spawn_look_angles value={{0},{0}};float angles[3],c,denominator,a,b;long double s;
    unsigned i;
#if defined(__i386__) && !defined(_MSC_VER)
    unsigned short saved,control;
#endif
    if(!orientation || !physics_orientation || !rotation || !result)return RF_RANGE;
    for(i=0;i<9;++i)if(!isfinite(orientation[i]) || !isfinite(physics_orientation[i]))return RF_FORMAT;
#if defined(__i386__) && !defined(_MSC_VER)
    __asm__ volatile("fnstcw %0":"=m"(saved));control=(unsigned short)((saved&~0x0f00u)|0x0300u);
    __asm__ volatile("fldcw %0"::"m"(control));
#endif
    angles[1]=spawn_atan(orientation[6],orientation[8]);
    s=spawn_trig(angles[1],0);c=(float)spawn_trig(angles[1],1);
    denominator=(float)(fabsl(s)>fabsf(c)?s*orientation[6]:(long double)c*orientation[8]);
    angles[0]=spawn_atan(-orientation[7],denominator);
    a=denominator?orientation[1]/denominator:0;
    b=denominator?orientation[4]/denominator:0;
    angles[2]=spawn_atan(a,b);
    value.body[1]=angles[1];
    for(i=0;i<3;++i)if(rotation[i]==1)value.eye[i]=(float)(
        ((long double)physics_orientation[i*3+2]*angles[2]+
         (long double)physics_orientation[i*3+1]*angles[1])+
         (long double)physics_orientation[i*3]*angles[0]);
#if defined(__i386__) && !defined(_MSC_VER)
    __asm__ volatile("fldcw %0"::"m"(saved));
#endif
    for(i=0;i<3;++i)if(!isfinite(value.body[i]) || !isfinite(value.eye[i]))return RF_RANGE;
    *result=value;return RF_OK;
}
static void transform(const float offset[3], const float matrix[3][3], float out[3])
{
    unsigned i;
    /* Original x87 order is z product + y product + x product, rounded on store. */
    for (i = 0; i < 3; ++i) out[i] = (float)(((double)offset[2]*matrix[2][i] +
        (double)offset[1]*matrix[1][i]) + (double)offset[0]*matrix[0][i]);
}
int rf_eye_position(const rf_eye_input *in, float result[3])
{
    float offset[3], standing[3], crouching[3], t;
    unsigned i, j;
    int current;
    if (!in || !result) return RF_RANGE;
    for (i = 0; i < 3; ++i) {
        if (!rf_finite_float(in->position[i]) || !rf_finite_float(in->standing_offset[i]) || !rf_finite_float(in->crouching_offset[i])) return RF_FORMAT;
        for (j = 0; j < 3; ++j) if (!rf_finite_float(in->orientation[i][j])) return RF_FORMAT;
    }
    if (!rf_finite_float(in->transition_duration) || !rf_finite_float(in->transition_elapsed)) return RF_FORMAT;
    if (in->eye_tag == -1 || (in->flags & 0x20)) { memcpy(result, in->position, 12); return RF_OK; }
    if (in->flags & 0x40) return RF_NOT_FOUND;
    current = crouched(in->current_state);
    if (in->transition_duration <= 0 || current == crouched(in->previous_state)) {
        transform(current ? in->crouching_offset : in->standing_offset, in->orientation, offset);
    } else {
        t = in->transition_elapsed / in->transition_duration;
        if (current) t = 1.0f-t;
        transform(in->standing_offset, in->orientation, standing);
        transform(in->crouching_offset, in->orientation, crouching);
        for (i = 0; i < 3; ++i) {
            float a = standing[i]*(1.0f-t), b = crouching[i]*t;
            offset[i] = a+b;
        }
    }
    for (i = 0; i < 3; ++i) { offset[i] += in->position[i]; if (!isfinite(offset[i])) return RF_RANGE; }
    memcpy(result, offset, sizeof(offset));
    return RF_OK;
}

int rf_first_person_pose_copy(const float eye[3],const float body_orientation[3][3],
    const float eye_orientation[3][3],rf_first_person_pose *result)
{
    rf_first_person_pose value;uint32_t i,j;
    if(!eye || !body_orientation || !eye_orientation || !result)return RF_RANGE;
    for(i=0;i<3;++i) {
        if(!rf_finite_float(eye[i]))return RF_FORMAT;
        for(j=0;j<3;++j)if(!rf_finite_float(body_orientation[i][j]) || !rf_finite_float(eye_orientation[i][j]))return RF_FORMAT;
    }
    memcpy(value.position,eye,12);memcpy(value.body_orientation,body_orientation,36);
    memcpy(value.eye_orientation,eye_orientation,36);*result=value;return RF_OK;
}

int rf_camera_effect_start(rf_camera_effect_state *state,float strength,float duration,int32_t now_ms)
{
    rf_camera_effect_state value;double milliseconds;int status;
    if(!state || !isfinite(strength) || !isfinite(duration))return RF_RANGE;
    milliseconds=(double)duration*1000.0;
    if(milliseconds < -RF_TIMER_PERIOD || milliseconds > RF_TIMER_PERIOD)return RF_RANGE;
    value.strength=strength;value.duration=duration;
    status=rf_timer_set(&value.deadline,now_ms,(int32_t)milliseconds);if(status)return status;
    *state=value;return RF_OK;
}
int rf_camera_effect_reset(rf_camera_effect_state *state,int32_t now_ms)
{
    rf_camera_effect_state value={0};int status;
    if(!state)return RF_RANGE;
    status=rf_timer_set(&value.deadline,now_ms,0);if(status)return status;
    *state=value;return RF_OK;
}
int rf_camera_effect_step(rf_camera_effect_state *state,int32_t now_ms,float *cosine,uint32_t *active)
{
    rf_camera_effect_state value;float cone;int expired,status;int32_t remaining;
    if(!state || !cosine || !active)return RF_RANGE;
    if(!isfinite(state->strength) || !isfinite(state->duration))return RF_FORMAT;
    status=rf_timer_expired(state->deadline,now_ms,&expired);if(status)return status;
    if(expired){*active=0;return RF_OK;}
    value=*state;cone=1.0f-value.strength;
    status=rf_timer_remaining(value.deadline,now_ms,&remaining);if(status)return status;
    if(remaining<1000)value.strength=(float)((double)value.strength*0.6002401113510132f);
    if(cone < -1)cone=-1;if(cone > 1)cone=1;
    *state=value;*cosine=cone;*active=1;return RF_OK;
}

static void camera_normalize(float normal[3])
{
#if (defined(_MSC_VER) && defined(_M_IX86)) || defined(__i386__)
    unsigned short saved,control;
#if defined(_MSC_VER)
    __asm { fnstcw saved }
    control=(unsigned short)((saved&~0x0f00u)|0x0300u);
    __asm {
        fldcw control
        mov ecx,normal
        fld dword ptr [ecx]
        fmul dword ptr [ecx]
        fld dword ptr [ecx+4]
        fmul dword ptr [ecx+4]
        faddp st(1),st(0)
        fld dword ptr [ecx+8]
        fmul dword ptr [ecx+8]
        faddp st(1),st(0)
        fsqrt
        fld1
        fdivrp st(1),st(0)
        fld st(0)
        fmul dword ptr [ecx]
        fstp dword ptr [ecx]
        fld st(0)
        fmul dword ptr [ecx+4]
        fstp dword ptr [ecx+4]
        fmul dword ptr [ecx+8]
        fstp dword ptr [ecx+8]
        fldcw saved
    }
#else
    __asm__ volatile("fnstcw %0":"=m"(saved));control=(unsigned short)((saved&~0x0f00u)|0x0300u);
    __asm__ volatile("fldcw %0"::"m"(control));
    __asm__ volatile(".intel_syntax noprefix\n\t"
        "fld dword ptr [ecx]\n\t"
        "fmul dword ptr [ecx]\n\t"
        "fld dword ptr [ecx+4]\n\t"
        "fmul dword ptr [ecx+4]\n\t"
        "faddp st(1),st(0)\n\t"
        "fld dword ptr [ecx+8]\n\t"
        "fmul dword ptr [ecx+8]\n\t"
        "faddp st(1),st(0)\n\t"
        "fsqrt\n\t"
        "fld1\n\t"
        "fdivrp st(1),st(0)\n\t"
        "fld st(0)\n\t"
        "fmul dword ptr [ecx]\n\t"
        "fstp dword ptr [ecx]\n\t"
        "fld st(0)\n\t"
        "fmul dword ptr [ecx+4]\n\t"
        "fstp dword ptr [ecx+4]\n\t"
        "fmul dword ptr [ecx+8]\n\t"
        "fstp dword ptr [ecx+8]\n\t"
        ".att_syntax prefix"::"c"(normal):"memory","st","st(1)");
    __asm__ volatile("fldcw %0"::"m"(saved));
#endif
#else
    long double r=1/sqrtl((long double)normal[0]*normal[0]+(long double)normal[1]*normal[1]+(long double)normal[2]*normal[2]);
    unsigned i;for(i=0;i<3;++i)normal[i]=(float)(normal[i]*r);
#endif
}

typedef struct camera_cone_terms {int32_t first,second;float minimum,scale,one,tau,radius;} camera_cone_terms;

static void camera_cone(camera_cone_terms *terms,float output[3])
{
#if (defined(_MSC_VER) && defined(_M_IX86)) || defined(__i386__)
    unsigned short saved,control;
#if defined(_MSC_VER)
    __asm { fnstcw saved }
    control=(unsigned short)((saved&~0x0f00u)|0x0300u);
    __asm {
        fldcw control
        mov ecx,terms
        mov edx,output
        fild dword ptr [ecx]
        fmul dword ptr [ecx+12]
        fld dword ptr [ecx+16]
        fsub dword ptr [ecx+8]
        fmulp st(1),st(0)
        fadd dword ptr [ecx+8]
        fstp dword ptr [edx+8]
        fild dword ptr [ecx+4]
        fmul dword ptr [ecx+12]
        fmul dword ptr [ecx+20]
        fld dword ptr [edx+8]
        fmul dword ptr [edx+8]
        fsubr dword ptr [ecx+16]
        fsqrt
        fstp dword ptr [ecx+24]
        fld st(0)
        fcos
        fmul dword ptr [ecx+24]
        fstp dword ptr [edx]
        fsin
        fmul dword ptr [ecx+24]
        fstp dword ptr [edx+4]
        fldcw saved
    }
#else
    __asm__ volatile("fnstcw %0":"=m"(saved));control=(unsigned short)((saved&~0x0f00u)|0x0300u);
    __asm__ volatile("fldcw %0"::"m"(control));
    __asm__ volatile(".intel_syntax noprefix\n\t"
        "fild dword ptr [ecx]\n\t"
        "fmul dword ptr [ecx+12]\n\t"
        "fld dword ptr [ecx+16]\n\t"
        "fsub dword ptr [ecx+8]\n\t"
        "fmulp st(1),st(0)\n\t"
        "fadd dword ptr [ecx+8]\n\t"
        "fstp dword ptr [edx+8]\n\t"
        "fild dword ptr [ecx+4]\n\t"
        "fmul dword ptr [ecx+12]\n\t"
        "fmul dword ptr [ecx+20]\n\t"
        "fld dword ptr [edx+8]\n\t"
        "fmul dword ptr [edx+8]\n\t"
        "fsubr dword ptr [ecx+16]\n\t"
        "fsqrt\n\t"
        "fstp dword ptr [ecx+24]\n\t"
        "fld st(0)\n\t"
        "fcos\n\t"
        "fmul dword ptr [ecx+24]\n\t"
        "fstp dword ptr [edx]\n\t"
        "fsin\n\t"
        "fmul dword ptr [ecx+24]\n\t"
        "fstp dword ptr [edx+4]\n\t"
        ".att_syntax prefix"::"c"(terms),"d"(output):"memory","st","st(1)");
    __asm__ volatile("fldcw %0"::"m"(saved));
#endif
#else
    long double a=(long double)terms->second*terms->scale*terms->tau;
    output[2]=(float)((long double)terms->first*terms->scale*(1-(long double)terms->minimum)+terms->minimum);
    terms->radius=(float)sqrtl(1-(long double)output[2]*output[2]);output[0]=(float)(cosl(a)*terms->radius);output[1]=(float)(sinl(a)*terms->radius);
#endif
}

static void camera_cross(const float a[3],const float b[3],float out[3])
{
    uint32_t i;for(i=0;i<3;++i)out[i]=(float)((double)a[(i+1)%3]*b[(i+2)%3]-(double)a[(i+2)%3]*b[(i+1)%3]);
}
static int camera_nonzero(const float v[3]) {return v[0]!=0 || v[1]!=0 || v[2]!=0;}
int rf_camera_effect_apply(rf_camera_effect_state *state,int32_t now_ms,
    uint32_t draw0,uint32_t draw1,float orientation[9],uint32_t *active)
{
    rf_camera_effect_state next;float cosine=0,basis[3][3]={{0}},local[3],changed[3],rebuilt[3][3]={{0}};
    camera_cone_terms terms;uint32_t enabled,i;int status;
    if(!state || !orientation || !active)return RF_RANGE;
    next=*state;status=rf_camera_effect_step(&next,now_ms,&cosine,&enabled);if(status)return status;
    if(!enabled){*active=0;return RF_OK;}
    if(draw0>32767 || draw1>32767)return RF_RANGE;
    for(i=0;i<9;++i)if(!isfinite(orientation[i]))return RF_FORMAT;
    memcpy(basis[2],orientation+6,12);
    if(basis[2][0]<.0001f && basis[2][0]>-.0001f && basis[2][2]<.0001f && basis[2][2]>-.0001f) {
        basis[0][0]=1;basis[2][0]=basis[2][2]=0;basis[2][1]=orientation[7]<0?-1.0f:1.0f;basis[1][2]=-basis[2][1];
    } else {
        basis[0][0]=basis[2][2];basis[0][2]=-basis[2][0];camera_normalize(basis[0]);camera_cross(basis[2],basis[0],basis[1]);
    }
    terms.first=(int32_t)draw0;terms.second=(int32_t)draw1;terms.minimum=cosine;
    terms.scale=1.0f/32768.0f;terms.one=1;terms.tau=6.2831854820251465f;terms.radius=0;
    camera_cone(&terms,local);transform(local,basis,changed);
    if(!camera_nonzero(changed))return RF_FORMAT;
    memcpy(rebuilt[2],changed,12);camera_normalize(rebuilt[2]);
    if(camera_nonzero(orientation+3)) {memcpy(rebuilt[1],orientation+3,12);camera_normalize(rebuilt[1]);}
    else if(camera_nonzero(orientation))camera_cross(rebuilt[2],orientation,rebuilt[1]);
    else if(rebuilt[2][0]==0 && rebuilt[2][2]==0 && rebuilt[2][1]!=0)rebuilt[1][2]=1;
    else rebuilt[1][1]=1;
    camera_cross(rebuilt[1],rebuilt[2],rebuilt[0]);camera_cross(rebuilt[2],rebuilt[0],rebuilt[1]);
    for(i=0;i<9;++i)if(!isfinite(((float*)rebuilt)[i]))return RF_FORMAT;
    memcpy(orientation,rebuilt,36);*state=next;*active=1;return RF_OK;
}

int rf_camera_effect_apply_random(rf_camera_effect_state *state,int32_t now_ms,
    rf_random_state *random,float orientation[9],uint32_t *active)
{
    rf_random_state next;uint32_t first=0,second=0;int expired,status;
    if(!state || !random || !orientation || !active)return RF_RANGE;
    status=rf_timer_expired(state->deadline,now_ms,&expired);if(status)return status;
    next=*random;
    if(!expired) {
        status=rf_random_next(&next,&first);if(status)return status;
        status=rf_random_next(&next,&second);if(status)return status;
    }
    status=rf_camera_effect_apply(state,now_ms,first,second,orientation,active);if(status)return status;
    *random=next;return RF_OK;
}

int rf_eye_angles_step(rf_eye_angle_state *state,uint32_t class_flags,float dt)
{
    rf_eye_angle_state v;uint32_t i;const float turn=6.2831854820251465f;
    if(!state)return RF_RANGE;v=*state;
    if(class_flags&0x401200u){
        float decay;if(!isfinite(dt) || dt<0)return RF_RANGE;
        decay=(float)exp(-3.0*(double)dt);
        for(i=0;i<3;++i){
            if(!isfinite(v.offset_894[i]) || !isfinite(v.vector_870[i]))return RF_RANGE;
            v.offset_894[i]=(float)((double)v.offset_894[i]*decay);
            v.offset_894[i]=(float)((double)v.offset_894[i]+v.vector_870[i]);
            if(!isfinite(v.offset_894[i]))return RF_RANGE;
        }
        v.offset_894[1]=0;
    }
    for(i=0;i<3;++i){
        float a;
        if(!isfinite(v.angles_87c[i]) || !isfinite(v.delta_888[i]) ||
           !isfinite(v.minimum_1434[i]) || !isfinite(v.maximum_1440[i]))return RF_RANGE;
        a=(float)((double)v.angles_87c[i]+v.delta_888[i]);if(!isfinite(a))return RF_RANGE;
        if(a<v.minimum_1434[i])a=v.minimum_1434[i];else if(a>v.maximum_1440[i])a=v.maximum_1440[i];
        if(a>turn)a=(float)((double)a-turn);else if(a<-turn)a=(float)((double)a+turn);
        v.angles_87c[i]=a;
    }
    *state=v;return RF_OK;
}
int rf_look_update(rf_look_state *state,float angular_speed,float dt)
{
    rf_look_state v;float pitch_delta,yaw_delta;double yaw,pitch;unsigned i;
    const float tau=6.2831854820251465f,limit=6283.185546875f,half_pi=1.5707963705062866f;
    if(!state)return RF_RANGE;
    if(!isfinite(angular_speed) || !isfinite(dt) || dt<=0)return RF_FORMAT;
    for(i=0;i<3;++i)if(!isfinite(state->command[i]) ||
        !isfinite(state->body_angles[i]) || !isfinite(state->eye_angles[i]))return RF_FORMAT;
    if(!isfinite(state->pending_pitch) || !isfinite(state->pending_yaw))return RF_FORMAT;
    v=*state;
    pitch_delta=(float)((double)angular_speed*dt*v.command[0]+v.pending_pitch);
    yaw_delta=(float)((double)v.command[1]*angular_speed*dt+v.pending_yaw);
    v.angular_velocity[0]=pitch_delta/dt;v.angular_velocity[1]=yaw_delta/dt;v.angular_velocity[2]=0;
    if(!isfinite(pitch_delta) || !isfinite(yaw_delta) ||
       !isfinite(v.angular_velocity[0]) || !isfinite(v.angular_velocity[1]))return RF_RANGE;
    yaw=(double)yaw_delta+v.body_angles[1];pitch=(double)pitch_delta+v.eye_angles[0];
    v.body_angles[0]=v.body_angles[2]=0;v.eye_angles[1]=v.eye_angles[2]=0;
    v.eye_angles[0]=(float)pitch;
    if(pitch>half_pi)v.eye_angles[0]=half_pi;
    if(v.eye_angles[0]<-half_pi)v.eye_angles[0]=-half_pi;
    v.body_angles[1]=(yaw>limit || yaw<-limit)?0:(float)yaw;
    while(v.body_angles[1]>tau)v.body_angles[1]=(float)((double)v.body_angles[1]-tau);
    while(v.body_angles[1]<-tau)v.body_angles[1]=(float)((double)v.body_angles[1]+tau);
    memset(v.command,0,sizeof(v.command));v.pending_pitch=v.pending_yaw=0;
    *state=v;return RF_OK;
}

/* 4a0d70 keeps sin(pitch) extended while deriving horizontal weight. */
static void look_basis_seed(const float angles[3],float basis[9])
{
#if (defined(_MSC_VER) && defined(_M_IX86)) || defined(__i386__)
    unsigned short saved,control;
#if defined(_MSC_VER)
    __asm { fnstcw saved }
    control=(unsigned short)((saved&~0x0f00u)|0x0300u);
    __asm {
        fldcw control
        mov ecx,angles
        mov edx,basis
        fld dword ptr [ecx+4]
        fcos
        fstp dword ptr [edx]
        fld dword ptr [ecx+4]
        fsin
        fchs
        fstp dword ptr [edx+8]
        fld dword ptr [ecx]
        fsin
        fst dword ptr [edx+28]
        fabs
        fld1
        fsubrp st(1),st(0)
        fld st(0)
        fmul dword ptr [edx+8]
        fchs
        fstp dword ptr [edx+24]
        fmul dword ptr [edx]
        fstp dword ptr [edx+32]
        fldcw saved
    }
#else
    __asm__ volatile("fnstcw %0":"=m"(saved));control=(unsigned short)((saved&~0x0f00u)|0x0300u);
    __asm__ volatile("fldcw %0"::"m"(control));
    __asm__ volatile(".intel_syntax noprefix\n\t"
        "fld dword ptr [ecx+4]\n\t"
        "fcos\n\t"
        "fstp dword ptr [edx]\n\t"
        "fld dword ptr [ecx+4]\n\t"
        "fsin\n\t"
        "fchs\n\t"
        "fstp dword ptr [edx+8]\n\t"
        "fld dword ptr [ecx]\n\t"
        "fsin\n\t"
        "fst dword ptr [edx+28]\n\t"
        "fabs\n\t"
        "fld1\n\t"
        "fsubrp st(1),st(0)\n\t"
        "fld st(0)\n\t"
        "fmul dword ptr [edx+8]\n\t"
        "fchs\n\t"
        "fstp dword ptr [edx+24]\n\t"
        "fmul dword ptr [edx]\n\t"
        "fstp dword ptr [edx+32]\n\t"
        ".att_syntax prefix"::"c"(angles),"d"(basis):"memory","st","st(1)");
    __asm__ volatile("fldcw %0"::"m"(saved));
#endif
#else
    long double sine=sinl(angles[0]),h=1-fabsl(sine);
    basis[0]=(float)cosl(angles[1]);basis[2]=(float)-sinl(angles[1]);
    basis[7]=(float)sine;basis[6]=(float)(-h*basis[2]);basis[8]=(float)(h*basis[0]);
#endif
}
static void look_cross(const float *a,const float *b,float *result)
{
#if defined(_MSC_VER) && defined(_M_IX86)
    unsigned short saved,control;
    __asm { fnstcw saved }
    control=(unsigned short)((saved&~0x0f00u)|0x0300u);
    __asm {
        fldcw control
        mov ecx,a
        mov edx,b
        mov eax,result
        fld dword ptr [ecx+4]
        fmul dword ptr [edx+8]
        fld dword ptr [ecx+8]
        fmul dword ptr [edx+4]
        fsubp st(1),st(0)
        fstp dword ptr [eax+0]
        fld dword ptr [ecx+8]
        fmul dword ptr [edx+0]
        fld dword ptr [ecx+0]
        fmul dword ptr [edx+8]
        fsubp st(1),st(0)
        fstp dword ptr [eax+4]
        fld dword ptr [ecx+0]
        fmul dword ptr [edx+4]
        fld dword ptr [ecx+4]
        fmul dword ptr [edx+0]
        fsubp st(1),st(0)
        fstp dword ptr [eax+8]
        fldcw saved
    }
#elif defined(__i386__)
    unsigned short saved,control;
    __asm__ volatile("fnstcw %0":"=m"(saved));control=(unsigned short)((saved&~0x0f00u)|0x0300u);
    __asm__ volatile("fldcw %0"::"m"(control));
    __asm__ volatile(".intel_syntax noprefix\n\t"
        "fld dword ptr [ecx+4]\n\t"
        "fmul dword ptr [edx+8]\n\t"
        "fld dword ptr [ecx+8]\n\t"
        "fmul dword ptr [edx+4]\n\t"
        "fsubp st(1),st(0)\n\t"
        "fstp dword ptr [eax+0]\n\t"
        "fld dword ptr [ecx+8]\n\t"
        "fmul dword ptr [edx+0]\n\t"
        "fld dword ptr [ecx+0]\n\t"
        "fmul dword ptr [edx+8]\n\t"
        "fsubp st(1),st(0)\n\t"
        "fstp dword ptr [eax+4]\n\t"
        "fld dword ptr [ecx+0]\n\t"
        "fmul dword ptr [edx+4]\n\t"
        "fld dword ptr [ecx+4]\n\t"
        "fmul dword ptr [edx+0]\n\t"
        "fsubp st(1),st(0)\n\t"
        "fstp dword ptr [eax+8]\n\t"
        ".att_syntax prefix"::"c"(a),"d"(b),"a"(result):"memory","st","st(1)");
    __asm__ volatile("fldcw %0"::"m"(saved));
#else
    camera_cross(a,b,result);
#endif
}
static int look_orientation_calculate(const float angles[3],float orientation[9])
{
    float basis[9]={0},out[9]={0};unsigned i;
    if(!angles || !orientation)return RF_RANGE;
    for(i=0;i<3;++i)if(!isfinite(angles[i]))return RF_FORMAT;
    if(fabsf(angles[0])>=9223372036854775808.0f || fabsf(angles[1])>=9223372036854775808.0f)return RF_RANGE;
    look_basis_seed(angles,basis);
    look_cross(basis+6,basis,basis+3);
    memcpy(out+6,basis+6,12);camera_normalize(out+6);
    memcpy(out+3,basis+3,12);camera_normalize(out+3);
    look_cross(out+3,out+6,out);look_cross(out+6,out,out+3);
    for(i=0;i<9;++i)if(!isfinite(out[i]))return RF_RANGE;
    memcpy(orientation,out,sizeof(out));return RF_OK;
}
int rf_look_orientation(const float angles[3],float orientation[9])
{
    if(!angles || !orientation)return RF_RANGE;
    if(!isfinite(angles[0]) || !isfinite(angles[1]) || !isfinite(angles[2]))return RF_FORMAT;
    if(fabsf(angles[0])>1.5707963705062866f || fabsf(angles[1])>6.2831854820251465f)return RF_RANGE;
    return look_orientation_calculate(angles,orientation);
}
int rf_ordinary_eye_orientation(const float body_angles[3],const float eye_angles[3],float output[9])
{
    float combined[3];uint32_t i;
    if(!body_angles || !eye_angles || !output)return RF_RANGE;
    for(i=0;i<3;++i){
        if(!isfinite(body_angles[i]) || !isfinite(eye_angles[i]))return RF_FORMAT;
        combined[i]=(float)((double)body_angles[i]+eye_angles[i]);
    }
    return look_orientation_calculate(combined,output);
}
int rf_ordinary_motion_commit(rf_ordinary_motion_state *state,uint32_t class_flags,float dt)
{
    rf_ordinary_motion_state v;float combined[3];uint32_t i;int status;
    const float half_pi=1.5707963705062866f,turn=6.2831854820251465f;
    if(!state || (state->body.flags&0x4000u))return RF_RANGE;v=*state;
    if(!isfinite(v.body.bounds.radius) || v.body.bounds.radius<0)return RF_RANGE;
    memcpy(v.body.position,v.body.next_position,12);
    status=rf_eye_angles_step(&v.eye,class_flags,dt);if(status)return status;
    for(i=0;i<3;++i){
        float a=(float)((double)v.body_angles[i]+v.eye.vector_870[i]);if(!isfinite(a))return RF_RANGE;
        if(!i){if(a>half_pi)a=half_pi;else if(a<-half_pi)a=-half_pi;}
        else {if(a>turn)a=(float)((double)a-turn);else if(a<-turn)a=(float)((double)a+turn);}
        v.body_angles[i]=a;combined[i]=(float)((double)a+v.eye.angles_87c[i]);
    }
    status=look_orientation_calculate(v.body_angles,v.body.orientation);if(status)return status;
    status=look_orientation_calculate(combined,v.eye_orientation);if(status)return status;
    memcpy(v.published_orientation,v.body.orientation,36);memcpy(v.body.next_orientation,v.body.orientation,36);
    status=rf_physics_tensor_world(v.body.local_tensor,v.body.orientation,v.body.world_tensor);if(status)return status;
    v.body.scalar_144=1;
    for(i=0;i<3;++i){
        v.body.bounds.minimum[i]=(float)((double)v.body.position[i]-v.body.bounds.radius);
        v.body.bounds.maximum[i]=(float)((double)v.body.position[i]+v.body.bounds.radius);
        if(!isfinite(v.body.bounds.minimum[i]) || !isfinite(v.body.bounds.maximum[i]))return RF_RANGE;
    }
    *state=v;return RF_OK;
}
int rf_ordinary_motion_partial(rf_ordinary_motion_state *state,float time,
    const uint32_t rotation[3],float *remaining)
{
    rf_ordinary_motion_state v;float delta[3],angle_delta[3],filtered[3],left,step;long double length,fraction;
    const float half_pi=1.5707963705062866f,turn=6.2831854820251465f;uint32_t i;int status;
    if(!state || !rotation || !remaining || !isfinite(time) || time<0 || (state->body.flags&0x4000u))return RF_RANGE;
    v=*state;fraction=v.body.scalar_144;
    if(!isfinite(fraction) || fraction<0 || fraction>=1)return RF_RANGE;
    left=(float)((long double)time-(long double)time*fraction);
    for(i=0;i<3;++i){
        if(!isfinite(v.body.position[i]) || !isfinite(v.body.next_position[i]))return RF_RANGE;
        delta[i]=(float)((long double)v.body.next_position[i]-v.body.position[i]);
        if(!isfinite(delta[i]))return RF_RANGE;
    }
    length=sqrtl(((long double)delta[0]*delta[0]+(long double)delta[1]*delta[1])+(long double)delta[2]*delta[2]);
    if(!(v.body.flags&0x400000u)){
        /* Zero distance produces an unordered or negative quotient; original clamps to zero. */
        fraction=length==0?0:(length*fraction-.05000000074505806f)/length;
        v.body.scalar_144=fraction<0?0:(float)fraction;
    }
    step=(float)((long double)v.body.scalar_144*time);
    for(i=0;i<3;++i){
        delta[i]=(float)((long double)delta[i]*v.body.scalar_144);
        v.body.position[i]=(float)((long double)v.body.position[i]+delta[i]);
        angle_delta[i]=(float)((long double)v.body.vector_c8[i]*step);
        if(!isfinite(v.body.position[i]) || !isfinite(angle_delta[i]))return RF_RANGE;
    }
    status=rf_movement_body_rotation(rotation,angle_delta,filtered);if(status)return status;
    for(i=0;i<3;++i){
        float a=(float)((double)v.body_angles[i]+filtered[i]);if(!isfinite(a))return RF_RANGE;
        if(!i){if(a>half_pi)a=half_pi;else if(a<-half_pi)a=-half_pi;}
        else{if(a>turn)a=(float)((double)a-turn);else if(a<-turn)a=(float)((double)a+turn);}
        v.body_angles[i]=a;
    }
    status=look_orientation_calculate(v.body_angles,v.body.orientation);if(status)return status;
    status=rf_physics_tensor_world(v.body.local_tensor,v.body.orientation,v.body.world_tensor);if(status)return status;
    *state=v;*remaining=left;return RF_OK;
}
int rf_ordinary_motion_resolve(rf_ordinary_motion_state *state,float *time,
    uint32_t class_flags,float dt,const uint32_t rotation[3],const rf_ordinary_motion_services *services)
{
    float remaining;uint32_t decision;int status;
    if(!state || !time || !isfinite(*time) || *time<0 || (state->body.flags&0x4000u) ||
        !isfinite(state->body.scalar_144) || state->body.scalar_144<0)return RF_RANGE;
    if(state->body.scalar_144>=1){
        remaining=(float)((long double)*time-(long double)*time*state->body.scalar_144);
        if(!isfinite(remaining))return RF_RANGE;
        status=rf_ordinary_motion_commit(state,class_flags,dt);if(status)return status;
        *time=remaining;return RF_OK;
    }
    status=rf_ordinary_motion_partial(state,*time,rotation,&remaining);if(status)return status;
    if(state->body.flags&0x20000000u){state->body.flags&=~0x20000000u;*time=remaining;return RF_OK;}
    if(!services || !services->contact)return RF_RANGE;
    status=services->contact(services->context,state,time,&decision);if(status)return status;
    if(decision==0)remaining=0;
    else if(decision==2){
        if(!services->response)return RF_RANGE;
        status=services->response(services->context,state,time);if(status)return status;
    }
    state->body.flags|=0x10000000u;*time=remaining;return RF_OK;
}
int rf_angular_predict(const float angles[3],const float velocity[3],float dt,
    const uint32_t rotation[3],rf_angular_prediction *result)
{
    rf_angular_prediction v;float delta[3];uint32_t i;int status;
    const float half_pi=1.5707963705062866f,turn=6.2831854820251465f;
    if(!angles || !velocity || !rotation || !result || !isfinite(dt) || dt<0)return RF_RANGE;
    for(i=0;i<3;++i){
        if(!isfinite(angles[i]) || !isfinite(velocity[i]))return RF_RANGE;
        delta[i]=(float)((double)velocity[i]*dt);if(!isfinite(delta[i]))return RF_RANGE;
        v.eye_delta[i]=rotation[i]==1?delta[i]:0;
    }
    status=rf_movement_body_rotation(rotation,delta,v.body_delta);if(status)return status;
    for(i=0;i<3;++i){
        float a=(float)((double)angles[i]+v.body_delta[i]);if(!isfinite(a))return RF_RANGE;
        if(!i){if(a>half_pi)a=half_pi;else if(a<-half_pi)a=-half_pi;}
        else{if(a>turn)a=(float)((double)a-turn);else if(a<-turn)a=(float)((double)a+turn);}
        v.next_angles[i]=a;
    }
    status=rf_look_orientation(angles,v.orientation);if(status)return status;
    status=rf_look_orientation(v.next_angles,v.next_orientation);if(status)return status;
    *result=v;return RF_OK;
}
int rf_angular_velocity_step(rf_angular_velocity_state *state,const float command[3],
    float rate,float acceleration,float mass,float dt,uint32_t flags,uint32_t driven)
{
    rf_angular_velocity_state v;float factor;uint32_t i;
    if(!state)return RF_RANGE;if(flags&0x1000000u)return RF_OK;
    if(!isfinite(mass) || mass<=0 || !isfinite(dt) || dt<0)return RF_RANGE;
    v=*state;
    if(driven&255u){
        if(!command || !isfinite(rate) || rate<=0 || !isfinite(acceleration) || acceleration<=0)return RF_RANGE;
        factor=(float)(1.0-exp((double)dt/(((double)rate/acceleration)/log(0.05))));
    }else factor=(float)(1.0-(double)dt*0.8999999761581421f);
    for(i=0;i<3;++i){
        if(!isfinite(v.velocity[i]) || !isfinite(v.force[i]))return RF_RANGE;
        if(driven&255u){
            float target,delta;if(!isfinite(command[i]))return RF_RANGE;
            target=(float)((double)command[i]*rate);delta=(float)((double)target-v.velocity[i]);
            delta=(float)((double)delta*factor);v.velocity[i]=(float)((double)v.velocity[i]+delta);
        }else v.velocity[i]=(float)((double)v.velocity[i]*factor);
        v.force[i]=(float)((double)v.force[i]/mass);
        v.velocity[i]=(float)((double)v.velocity[i]+v.force[i]);
        if(!isfinite(v.force[i]) || !isfinite(v.velocity[i]))return RF_RANGE;
    }
    *state=v;return RF_OK;
}

static int eye_rotate_axis(const float input[3],const float axis[3],float angle,float output[3])
{
    float basis[9]={0},rotation[9]={0},local[3],rotated[3],seed[9]={0},angles[3]={0,angle,0};
    float s,c;uint32_t i;
    if(!camera_nonzero(axis) || !isfinite(angle))return RF_RANGE;
    memcpy(basis+6,axis,12);camera_normalize(basis+6);
    if(basis[6]<.0001f && basis[6]>-.0001f && basis[8]<.0001f && basis[8]>-.0001f){
        basis[0]=1;basis[6]=basis[8]=0;basis[7]=basis[7]<0?-1.0f:1.0f;basis[5]=-basis[7];
    }else{basis[0]=basis[8];basis[2]=-basis[6];camera_normalize(basis);look_cross(basis+6,basis,basis+3);}
    /*4fbdd0(0,angle,0): rotation about the aligned Z axis. */
    look_basis_seed(angles,seed);s=-seed[2];c=seed[0];
    rotation[0]=c;rotation[1]=s;rotation[3]=-s;rotation[4]=c;rotation[7]=-0.0f;rotation[8]=1;
    for(i=0;i<3;++i)local[i]=(float)(((double)input[2]*basis[i*3+2]+(double)input[1]*basis[i*3+1])+(double)input[0]*basis[i*3]);
    for(i=0;i<3;++i)rotated[i]=(float)(((double)local[2]*rotation[i*3+2]+(double)local[1]*rotation[i*3+1])+(double)local[0]*rotation[i*3]);
    for(i=0;i<3;++i)output[i]=(float)(((double)rotated[2]*basis[6+i]+(double)rotated[1]*basis[3+i])+(double)rotated[0]*basis[i]);
    return RF_OK;
}
int rf_eye_physics_orientation(const float body[9],const rf_eye_angle_state *state,float output[9])
{
    float v[9],up[3],pitch,roll;uint32_t i;int status;
    if(!body || !state || !output)return RF_RANGE;
    for(i=0;i<9;++i)if(!isfinite(body[i]))return RF_RANGE;
    pitch=(float)((double)state->offset_894[0]+state->angles_87c[0]);
    roll=(float)((double)state->offset_894[2]+state->angles_87c[2]);
    memcpy(v,body,sizeof(v));status=eye_rotate_axis(v+3,v,pitch,up);if(status)return status;
    memcpy(v+3,up,12);look_cross(v,v+3,v+6);
    status=eye_rotate_axis(v+3,v+6,roll,up);if(status)return status;
    memcpy(v+3,up,12);look_cross(v+3,v+6,v);
    for(i=0;i<9;++i)if(!isfinite(v[i]))return RF_RANGE;
    memcpy(output,v,sizeof(v));return RF_OK;
}

int rf_screen_flash_reset(rf_screen_flash *state)
{
    if(!state)return RF_RANGE;
    memset(state,0,sizeof(*state));state->rgba[3]=255;return RF_OK;
}

int rf_screen_flash_step(rf_screen_flash *state,float frame_seconds,uint32_t freeze,
    rf_screen_flash *draw,uint32_t *active)
{
    double amount;uint32_t decrement;
    if(!state || !draw || !active || state==draw)return RF_RANGE;
    if(!isfinite(frame_seconds) || frame_seconds<0)return RF_RANGE;
    amount=(double)frame_seconds*170.0;
    if(amount>2147483647.0)return RF_RANGE;
    if(!state->alpha || state->alpha>=0x80000000u){*active=0;return RF_OK;}
    *draw=*state;draw->rgba[3]=(uint8_t)state->alpha;*active=1;
    if(!(freeze&255u)) {
        decrement=(uint32_t)amount;
        state->alpha=decrement<state->alpha?state->alpha-decrement:0;
    }
    return RF_OK;
}

void rf_damage_direction_step(float level[4],uint32_t *flags,float frame_seconds)
{
    uint32_t i;
    for(i=0;i<4;i++) {
        if(*flags>>(13+i)&1u){level[i]=1;continue;}
        level[i]-=frame_seconds;if(level[i]<0)level[i]=0;
    }
    *flags&=0xfffe1fffu;
}
void rf_damage_direction_corner(const float centre[2],float width,float height,float radians,
    uint32_t corner,float screen[2])
{
    float s=sinf(radians),c=cosf(radians);
    float x=(corner==1 || corner==2?.5f:-.5f)*width,y=(corner>=2?.5f:-.5f)*height;
    screen[0]=centre[0]+x*c-y*s;screen[1]=centre[1]+x*s+y*c;
}

int rf_screen_flash_set(rf_screen_flash *state,uint32_t red,uint32_t green,uint32_t blue,uint32_t alpha)
{
    if(!state)return RF_RANGE;
    state->rgba[0]=(uint8_t)red;state->rgba[1]=(uint8_t)green;
    state->rgba[2]=(uint8_t)blue;state->rgba[3]=(uint8_t)alpha;
    state->alpha=alpha;return RF_OK;
}

int rf_look_update_pose(const rf_look_state *state,float angular_speed,float dt,rf_look_pose *result)
{
    rf_look_pose value;float seed[9]={0},angles[3],s,c,z;unsigned i;int status;
    if(!state || !result)return RF_RANGE;
    value.state=*state;status=rf_look_update(&value.state,angular_speed,dt);if(status)return status;
    /* 4fbee0/4fbe40 with the body's zero pitch and roll after 49de50.
     * Keep the zero products to retain the original signed-zero results. */
    look_basis_seed(value.state.body_angles,seed);s=-seed[2];c=seed[0];z=value.state.body_angles[0];
    value.body_orientation[0]=(float)((double)z*s*z+c);
    value.body_orientation[5]=(float)((double)c*z+(double)z*s);
    value.body_orientation[3]=(float)((double)s*z-(double)z*c);
    value.body_orientation[2]=(float)((double)z*c*z-s);
    value.body_orientation[6]=s;value.body_orientation[1]=z;value.body_orientation[4]=1;
    value.body_orientation[8]=c;value.body_orientation[7]=-z;
    for(i=0;i<3;++i)angles[i]=value.state.body_angles[i]+value.state.eye_angles[i];
    status=rf_look_orientation(angles,value.eye_orientation);if(status)return status;
    *result=value;return RF_OK;
}
void rf_switch_brackets(const float center[2],const float edge[2],uint32_t mirrored,float seconds,float lines[8][4])
{
    float swell=(float)(sin((double)seconds*7.0f)*3.0f),right=edge[0],top=edge[1],left,bottom,w,h;
    if(mirrored){right=(float)(((double)center[0]-right)*2+right);top=(float)(((double)center[1]-top)*2+top);}
    right=(float)((double)right+swell);top=(float)((double)top-swell);
    left=(float)(right-((double)right-center[0])*2);bottom=(float)(top-((double)top-center[1])*2);
    w=(float)(((double)right-left)*.2f);h=(float)(((double)bottom-top)*.2f);
    {const float all[8][4]={{left,top,left+w,top},{right,top,right-w,top},{right,top,right,top+h},{right,bottom,right,bottom-h},
        {right,bottom,right-w,bottom},{left,bottom,left+w,bottom},{left,top,left,top+h},{left,bottom,left,bottom-h}};
     memcpy(lines,all,sizeof(all));}
}
float rf_persona_fade(float fade,float target,float seconds)
{
    if(fade>target){fade=(float)((double)fade-(double)seconds*1.33333337f);return fade<target?target:fade;}
    return target;
}
static uint32_t persona_color(uint32_t color,float fade){return (color&0xffffffu)|((uint32_t)((double)(color>>24)*fade)&255u)<<24;}
void rf_persona_box_layout(float fade,int32_t top,int32_t lowered,int32_t screen_width,
    uint32_t background,uint32_t message,uint32_t plain,rf_persona_box *out)
{
    int32_t y=top+lowered,wide=screen_width-317;uint32_t i,edge=((uint32_t)((double)fade*77.f)&255u)<<24|0xffffffu,black=((uint32_t)((double)fade*128.f)&255u)<<24;
    const int32_t at[6][4]={{158,lowered+11,70,(int32_t)((double)fade*85.f)},{157,y,2,106},{screen_width-158,y,2,106},{159,y,wide,2},{159,lowered+114,wide,2},{159,y+2,wide,102}};
    for(i=0;i<6;i++){out->rects[i].x=at[i][0];out->rects[i].y=at[i][1];out->rects[i].width=at[i][2];out->rects[i].height=at[i][3];
        out->rects[i].color=!i?persona_color(background,fade):i<5?edge:black;}
    out->name_center[0]=193;out->name_center[1]=lowered+82;out->text[0]=235;out->text[1]=y+6;out->image[0]=161;out->image[1]=y+4;
    out->name_color=persona_color(message,fade);out->text_color=persona_color(plain,fade);
}
