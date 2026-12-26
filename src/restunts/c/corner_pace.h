#ifndef RESTUNTS_CORNER_PACE_H
#define RESTUNTS_CORNER_PACE_H

#include "legacy.h"

#define CORNER_PACE_NORMAL 0U
#define CORNER_PACE_SAMPLES 3U

/* P50, P65 and P75 from tools/scripts/train-corner-pace.py. Each measures
 * typical speed relative to the instantaneous grip limit
 * during sustained human turns. Only propose these in native simulation.
 * The baseline is always available, including for unseen cars and tracks. */
static inline legacy_f64 corner_pace_scale(legacy_uint sample)
{
	static const legacy_f64 factors[CORNER_PACE_SAMPLES + 1U] = {1.0, 1.059643, 1.228230, 1.438131};
	return factors[sample <= CORNER_PACE_SAMPLES ? sample : CORNER_PACE_NORMAL];
}

#endif
