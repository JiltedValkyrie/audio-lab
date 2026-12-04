/* knock_data.h: the Knock demo's table types and the generated tables.
 *
 * Declares the room presets (COEF and MADRS words), the script and spike actions, the spike
 * blocks and the screen cues. tools/knockgen.py writes the tables into knock_data.c; the DSP
 * program is engine data (al_dsp_data.h). No disc data.
 *
 * Use: the engine walks ks_acts (or ks_spike) by t_ms and loads ks_coef / ks_madrs on a preset
 * action; the screen reads ks_cues.
 */
#ifndef KNOCK_DATA_H
#define KNOCK_DATA_H

#include <stdint.h>
#include "knock_script.h"
#include "al_dsp_data.h"         /* the program, buses, fade and probe tables (engine side) */

#define KS_PRESETS  7u      /* closet, corridor, hall, carpet, wood, tile, metal */
enum { KS_P_CLOSET, KS_P_CORRIDOR, KS_P_HALL, KS_P_CARPET, KS_P_WOOD, KS_P_TILE, KS_P_METAL };

/* One voice of a knock. */
typedef struct {
    uint8_t on;         /* 1 = voice used */
    uint8_t disdl;      /* direct level, AICA word 0x24 */
    uint8_t dipan;      /* direct pan, AICA word 0x24 */
    uint8_t tl;         /* total level, AICA word 0x28 */
    uint8_t isel;       /* DSP send bus */
    uint8_t imxl;       /* DSP send level, 0 = silent */
    uint8_t adl;        /* direct level with the encoder OFF (a surround voice folds to its side) */
    uint8_t adp;        /* direct pan with the encoder OFF */
    uint16_t flv;       /* filter word, 0 = filter off */
} ks_voice_t;

enum { KA_KNOCK, KA_PRESET, KA_FXFADE, KA_END };

/* One engine action. */
typedef struct {
    uint32_t t_ms;      /* script ms */
    uint8_t op;         /* KA_* */
    uint8_t sample;
    uint8_t preset;     /* KS_P_* */
    uint16_t freq;
    int16_t m[4];       /* meter weights x 1000: Lt, Rt encoder ON, then Lt, Rt encoder OFF */
    ks_voice_t v[3];    /* the knock voice(s) [0], [1]; the reverb feed voice [2] */
} ka_t;

extern const uint16_t ks_coef[KS_PRESETS][AL_DSP_STEPS];
extern const uint16_t ks_madrs[KS_PRESETS][AL_DSP_MADRS];
extern const ka_t ks_acts[];
extern const uint16_t ks_act_count;
extern const ka_t ks_spike[];                  /* spike run: same action type as the script */
extern const uint16_t ks_spike_count;
extern const uint32_t ks_spike_block[][2];     /* { t_ms, block }: 1 timing, 2 TL steps, */
extern const uint16_t ks_spike_block_count;    /* 3 cutoffs, 4 rooms, 5 end */
extern const ks_cue_t ks_cues[];
extern const uint16_t ks_cue_count;

#endif
