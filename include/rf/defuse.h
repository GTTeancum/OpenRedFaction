#ifndef RF_DEFUSE_H
#define RF_DEFUSE_H
#include <stdint.h>
/* The final bomb's panel (43b220 opens it, 43b800 runs and draws it). Four
 * symbols open the door, seven more disarm the bomb. The first code is never
 * shown: a wrong symbol starts the row again and only right ones light up. */
enum {RF_DEFUSE_UP,RF_DEFUSE_RIGHT,RF_DEFUSE_LEFT,RF_DEFUSE_DOWN,RF_DEFUSE_NONE};
enum { /* what this step did; the caller owns sounds and outcomes */
    RF_DEFUSE_EVENT_RIGHT=1,        /* sounds.tbl row 52 */
    RF_DEFUSE_EVENT_WRONG=2,        /* row 53 */
    RF_DEFUSE_EVENT_DOOR=4,         /* rows 56 and 54 */
    RF_DEFUSE_EVENT_SOLVED=8,       /* row 57, and the hum stops */
    RF_DEFUSE_EVENT_EXPIRED=16,     /* the hum stops */
    RF_DEFUSE_EVENT_KILL=32,        /* 4a4dd0 at full white */
    RF_DEFUSE_EVENT_FADED=64,       /* 434190(2): back to the game */
    RF_DEFUSE_EVENT_CUE=128         /* three warnings, shifted left by their index */
};
#define RF_DEFUSE_SYMBOLS 11u
#define RF_DEFUSE_CUES 3u
typedef struct rf_defuse_state {
    float seconds,door,white;
    uint32_t inner,progress,door_moving,solved,expired,whited,cued;
    uint8_t solution[RF_DEFUSE_SYMBOLS]; /* four, then seven */
} rf_defuse_state;
/* Difficulty 0..3; seed is the original's srand value. */
void rf_defuse_open(rf_defuse_state *state,uint32_t difficulty,uint32_t seed);
/* pressed is a new press this frame or RF_DEFUSE_NONE. Returns the events. */
uint32_t rf_defuse_step(rf_defuse_state *state,uint32_t pressed,float seconds);
enum { /* pictures, in the original's names */
    RF_DEFUSE_BACKGROUND,RF_DEFUSE_RED_GLOW,RF_DEFUSE_GREEN_GLOW,RF_DEFUSE_DOOR,RF_DEFUSE_DIGIT,
    RF_DEFUSE_COLON=RF_DEFUSE_DIGIT+10,RF_DEFUSE_PERIOD,RF_DEFUSE_DULL,RF_DEFUSE_BRIGHT=RF_DEFUSE_DULL+4,
    RF_DEFUSE_BUTTON=RF_DEFUSE_BRIGHT+4,RF_DEFUSE_PICTURES=RF_DEFUSE_BUTTON+4
};
extern const char *const rf_defuse_picture_names[RF_DEFUSE_PICTURES];
typedef struct rf_defuse_item {uint32_t picture;int32_t x,y,width,height,source_width,source_height;} rf_defuse_item;
#define RF_DEFUSE_ITEMS 32u
#define RF_DEFUSE_DOOR_CLIP 316 /* the door slides behind this line */
/* 640x480 placement of everything on the panel, back to front. held is the
 * direction button that is down. sizes are the pictures' own dimensions. */
uint32_t rf_defuse_compose(const rf_defuse_state *state,uint32_t held,
    const uint32_t sizes[RF_DEFUSE_PICTURES][2],rf_defuse_item items[RF_DEFUSE_ITEMS]);
#endif
