/* al_gain.h: Audio Lab load-time level for a PCM16 clip.
 *
 * A voice's TL only attenuates, so a clip that must play above its file's own level is scaled
 * once while it is loaded, in the staging buffer, before it goes to sound RAM. The file on the
 * disc stays as it is; sound RAM holds the same number of bytes. Samples past full scale are held
 * at full scale. Integer maths only.
 *
 * Use: al_clip_load and al_bed_load take a gain; AL_GAIN_ONE leaves the samples untouched.
 */
#ifndef AL_GAIN_H
#define AL_GAIN_H

#include <stdint.h>

#define AL_GAIN_ONE  256u           /* gain 1.0 in 8.8 fixed point */
#define AL_GAIN_X2   512u           /* +6.02 dB */
#define AL_GAIN_X4   1024u          /* +12.04 dB */

/* kosmos:node
   id: al.gain.pcm_gain
   title: PCM fixed gain
   call: al_pcm_gain
   stage: step
   arg: buf runtime
   arg: n int "Sample count" default=0
   arg: gain int "Fixed gain" min=0 max=1024 default=256
*/
/* Scales n PCM16 samples in buf by gain (8.8 fixed point, AL_GAIN_ONE = 1.0), holding results at
 * the int16 limits. AL_GAIN_ONE returns at once. Changes buf in place. */
static inline void al_pcm_gain(int16_t *buf, unsigned n, unsigned gain) {
    if (gain == AL_GAIN_ONE) {
        return;
    }
    for (unsigned k = 0; k < n; ++k) {
        int32_t v = ((int32_t)buf[k] * (int32_t)gain) >> 8;
        if (v > INT16_MAX) {
            v = INT16_MAX;
        } else if (v < INT16_MIN) {
            v = INT16_MIN;
        }
        buf[k] = (int16_t)v;
    }
}

#endif
