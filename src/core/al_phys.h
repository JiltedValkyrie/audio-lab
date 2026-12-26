/* al_phys.h: Audio Lab physics sound events, from a physics library's impacts, blasts and rolls.
 *
 * Turns an impact, a blast or a roll, given in the physics frame (metres, +y up), into an
 * al_event_t in the mailbox frame (x, z, y: +z up) and posts it. Strength travels as one log byte
 * (0.5 to 1000 N.s); contact impacts are limited per body; one body's roll at a time, updates
 * throttled. Producer thread only; the caller owns the al_phys_t. Frames, byte formula, limits,
 * material map and cost: wiki/modules/al-phys.md; the physics library's own impact gate
 * (KAT4_IMPACT_MIN, KAT4_BOUNCE_MIN, KAT4_IMPACT_GAP in KATAM4RI kat4_world.h): the same page.
 *
 * Use: al_phys_init(&p, tag_of_material) once; then from the physics events al_phys_impact,
 * al_phys_blast and al_phys_roll with the producer's ms clock. A consumer reads the strength byte
 * as the impact id >> 8 or the blast's arg and adds al_phys_trim(byte, ref) to its TL.
 */
#ifndef AL_PHYS_H
#define AL_PHYS_H

#include <stdint.h>

#define AL_PHYS_BODIES      64u          /* body slots with a per-body impact limit */
#define AL_PHYS_HIT_MIN_NS  1.0f         /* contact impacts under this are not posted, N.s */
#define AL_PHYS_HIT_GAP_MS  100u         /* least time between one body's contact impacts */
#define AL_PHYS_ROLL_GAP_MS 66u          /* least time between roll updates */
#define AL_PHYS_BLAST_SND   0u           /* AL_EV_ONESHOT id of the blast */
#define AL_PHYS_ID_CONTACT  0u           /* impact id low byte: a body hit */
#define AL_PHYS_ID_SHOT     1u           /* impact id low byte: a shot */

enum {
    AL_PHYS_MAT_METAL = 0,
    AL_PHYS_MAT_WOOD,
    AL_PHYS_MAT_STONE,
    AL_PHYS_MAT_DIRT,
    AL_PHYS_MAT_FLESH,
    AL_PHYS_MAT_GLASS,
    AL_PHYS_MAT_RUBBER,
    AL_PHYS_MAT_N
};

/* The producer's state for one physics world. */
typedef struct {
    const uint8_t *tag;                  /* surface tag per AL_PHYS_MAT_*, AL_PHYS_MAT_N entries */
    uint64_t hit_seen;                   /* bit per body slot: hit_ms holds a time */
    uint32_t hit_ms[AL_PHYS_BODIES];     /* last posted impact per body slot, producer ms */
    int32_t roll_body;                   /* body that holds the roll, -1: none */
    uint32_t roll_ms;                    /* last roll post, producer ms */
} al_phys_t;

/* Clears p and keeps tag (AL_PHYS_MAT_N surface tags, the caller's, must outlive p) as the
 * material map. No other side effect. */
void al_phys_init(al_phys_t *p, const uint8_t *tag);

/* kosmos:node
   id: al.phys.strength_byte
   title: Phys strength byte
   call: al_phys_strength_byte
   stage: pure
   arg: strength_ns float "Impulse" min=0 max=1000 default=10
   out: return int "Strength byte"
*/
/* Strength byte of strength_ns (N.s): 0 under 0.5 N.s, else
 * round(255 x log2(strength_ns / 0.5) / log2(2000)) held to 1..255. Pure. */
uint8_t al_phys_strength_byte(float strength_ns);

/* kosmos:node
   id: al.phys.trim
   title: Phys TL trim
   call: al_phys_trim
   stage: pure
   arg: byte int "Strength byte" min=0 max=255 default=128
   arg: ref int "Ref byte" min=0 max=255 default=128
   out: return int "TL trim"
*/
/* TL units to add to a sound's level for strength byte byte against the reference byte ref (the
 * strength the sound's own level stands for): (ref - byte) x 45 / 128, negative = louder; 0 when
 * byte is 0 (not given). Pure. */
int al_phys_trim(uint8_t byte, uint8_t ref);

/* Posts body's impact at x, y, z (physics frame, m) of strength_ns (N.s) on material
 * (AL_PHYS_MAT_*); contact 1 = a body hit, 0 = a shot; now_ms: producer ms. A body hit under
 * AL_PHYS_HIT_MIN_NS or within AL_PHYS_HIT_GAP_MS of the body's last post is not posted. Returns 1
 * posted, 0 not posted or the ring full. */
int al_phys_impact(al_phys_t *p, int body, float x, float y, float z, float strength_ns,
                   int material, int contact, uint32_t now_ms);

/* kosmos:node
   id: al.phys.blast
   title: Phys blast event
   call: al_phys_blast
   stage: step
   arg: x float "X" default=0
   arg: y float "Y" default=0
   arg: z float "Z" default=0
   arg: strength_ns float "Impulse" min=0 max=1000 default=50
   arg: now_ms int "Now ms" default=0
   out: return bool "Posted"
*/
/* Posts a blast at x, y, z (physics frame, m) of strength_ns (N.s) as the AL_PHYS_BLAST_SND
 * one-shot; now_ms: producer ms. Returns 1 posted, 0 the ring full. */
int al_phys_blast(float x, float y, float z, float strength_ns, uint32_t now_ms);

/* Posts body's roll at x, y, z (physics frame, m) at speed_ms (m/s); speed_ms 0 ends it. body
 * outside 0..AL_PHYS_BODIES - 1 is ignored. The first body to roll holds the roll until it ends;
 * others are ignored meanwhile. Start and end post at
 * once, updates at most every AL_PHYS_ROLL_GAP_MS. Returns 1 posted, 0 held back or the ring
 * full. */
int al_phys_roll(al_phys_t *p, int body, float x, float y, float z, float speed_ms,
                 uint32_t now_ms);

/* kosmos:node
   id: al.phys.yaw
   title: Phys mailbox yaw
   call: al_phys_yaw
   stage: pure
   arg: heading_rad float "Heading rad" default=0
   out: return float "Mailbox yaw"
*/
/* Mailbox yaw (rad, counter-clockwise about +z, 0 = +y) of a physics heading heading_rad (0 = +z,
 * positive toward +x). Pure. */
static inline float al_phys_yaw(float heading_rad) {
    return -heading_rad;
}

#endif
