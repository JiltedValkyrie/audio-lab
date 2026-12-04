/* walk_gust.c: the gust level move of the walk demo's outdoor beds, see walk_gust.h.
 *
 * Turns a gust strength into a TL offset over a span around the bed's own TL and holds the result
 * inside the TL range; a silent bed stays silent. No KOS calls: builds on the host for the
 * checks.
 *
 * Use: walk_gust_tl from walk_audio.c, once a bed and listener update.
 */
#include "al_bed.h"
#include "walk_gust.h"

#define TL_TOP 254

/* tl moved by g over span, see walk_gust.h. */
uint8_t walk_gust_tl(uint8_t tl, float g, unsigned span) {
    if (tl == AL_BED_SILENT) {
        return tl;
    }
    int v = (int)tl + (int)(span / 2u) - (int)(g * (float)span + 0.5f);
    if (v < 0) {
        v = 0;
    } else if (v > TL_TOP) {
        v = TL_TOP;
    }
    return (uint8_t)v;
}
