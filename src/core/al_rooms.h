/* Room reverb table of the walk demo, GENERATED into al_rooms_data.c by tools/game_rooms.py from the room bake (tools/rooms_bake.py).
 * Index = the level's room index (src/demo/walk/level_data.c, the mailbox room field). Same 44-step program as the Knock (al_dsp_data.h al_mpro).
 * cls: delay class (0 small, 1 medium, 2 large); rooms of one class share the MADRS, so a move between them is a COEF morph, no ring clear.
 * Cost (sh-elf-size): SH-4 RAM 1.6 KB const (1,604 B: rooms 10 x 122 B = 1,220 B + azimuth table 384 B), AICA RAM 0 (the Knock's ring), DSP steps 0 new. */
#ifndef AL_ROOMS_H
#define AL_ROOMS_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>
#include "al_dsp_data.h"

#define AL_ROOMS 10u

typedef struct {
    uint8_t has;                         /* 0 = no preset baked: keep the current reverb */
    uint8_t cls;
    uint8_t send;                        /* reverb feed IMXL step */
    uint16_t rt_ms;                      /* design RT, for the screen and notes */
    uint16_t coef[AL_DSP_STEPS];
    uint16_t madrs[AL_DSP_MADRS];
} al_room_t;

extern const al_room_t al_rooms[AL_ROOMS];

/* Azimuth table (same file, same tool): entry i = -180 + i x 5.625 degrees, 0 = ahead, + = right. The Knock's mapping (tools/knockgen.py place): front 60 degrees direct pan,
 * beyond that the direct level falls and the rest goes to the Ls / Rs / Cs bus of the sign-only encoder. fdl / fdp = direct values with the encoder or the DSP off. 384 B const. */
#define AL_PAN_N 64u
typedef struct { uint8_t disdl, dipan, rbus, rim, fdl, fdp; } al_pan_t;
extern const al_pan_t al_pan[AL_PAN_N];

/* Ambient bed per room (same file, same tool, tools/game_rooms.py BED): which bed (src/core/al_bed.h), its TL and cutoff; the other beds are silent. 40 B const. */
typedef struct { uint8_t bed, tl; uint16_t flv; } al_bed_room_t;
extern const al_bed_room_t al_bed_rooms[AL_ROOMS];

/* ------------------------------------------------------------------------------------------------
 * Outdoor beds (same file, same tool, tools/game_rooms.py OUTDOOR): sounds of the open-top room.
 * Each source has an inside bed (centre, enveloping) and an outside bed (one voice on the same
 * clip, panned to the opening the listener hears it through). al_out_edge holds, per lv_edge,
 * the shortest path from that opening's centre to the outdoor room through other openings.
 * ---------------------------------------------------------------------------------------------- */
#define AL_OUT_SRC   2u
#define AL_OUT_FLV_N 5u
#define AL_OUT_NONE  0xFFu

typedef struct {
    uint8_t in_bed;                      /* bed played inside the outdoor room */
    uint8_t out_bed;                     /* bed played through the openings */
    uint8_t tl;                          /* TL inside, and at the opening */
} al_out_src_t;

typedef struct {
    float path_m;                        /* opening centre to the outdoor room, metres */
    uint8_t hops;                        /* openings passed after this one */
    uint8_t reach;                       /* 0 = no path to the outdoor room */
} al_out_edge_t;

extern const int al_out_room;                       /* outdoor room index, -1 = none */
extern const al_out_src_t al_out_src[AL_OUT_SRC];
extern const int al_out_edge_count;                 /* = lv_edge_count of its level */
extern const al_out_edge_t al_out_edge[];
extern const uint16_t al_out_flv[AL_OUT_FLV_N];     /* outside cutoff by doublings of distance */

/* al_pan index of a sound at plan offset (dx, dy) metres from a listener facing yaw (radians):
 * 0 ahead, + right, AL_PAN_N entries over a full turn. Within 0.3 m in plan: straight ahead. */
static inline unsigned al_pan_index(float dx, float dy, float yaw) {
    shz_sincos_t sc = shz_sincosf(yaw);
    float lat = shz_vec2_dot(shz_vec2_init(dx, dy), shz_vec2_init(sc.cos, sc.sin));
    float fr = shz_vec2_dot(shz_vec2_init(-dx, dy), shz_vec2_init(sc.sin, sc.cos));

    if (shz_vec2_magnitude_sqr(shz_vec2_init(lat, fr)) <= 0.09f) {
        return AL_PAN_N / 2u;
    }
    float az = shz_atan2f(lat, fr);
    return (unsigned)(int)((az + SHZ_F_PI) * ((float)AL_PAN_N / (2.0f * SHZ_F_PI)) + 0.5f)
           & (AL_PAN_N - 1u);
}

#endif
