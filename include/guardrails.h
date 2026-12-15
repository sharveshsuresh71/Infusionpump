/*
 * guardrails.h: dose-limit and occlusion checks for the infusion pump.
 * Original code written from the requirements in README.md.
 */
#ifndef GUARDRAILS_H
#define GUARDRAILS_H

#include <stdbool.h>

#define GUARD_MAX_RATE_ML_H        250.0  /* hard rate ceiling */
#define GUARD_MAX_VOLUME_ML         50.0  /* session volume limit (dose stop) */
#define GUARD_OCCL_CMD_MIN_ML_H     20.0  /* "we are asking for flow" */
#define GUARD_OCCL_FLOW_MAX_ML_H     2.0  /* "sensor sees almost none" */
#define GUARD_OCCL_TICKS            30    /* consecutive ticks (300 ms) */

typedef struct {
    double delivered_ml;     /* volume delivered this session */
    int    occlusion_count;  /* consecutive suspicious ticks */
    bool   alarm;            /* latched: pump held at zero until restart */
} guard_state_t;

/* Clamp a requested rate to [0, max]; force zero when alarmed or dose complete. */
static inline double guard_limit_rate(const guard_state_t *g, double requested)
{
    if (g->alarm || g->delivered_ml >= GUARD_MAX_VOLUME_ML)
        return 0.0;
    if (requested < 0.0)
        return 0.0;
    if (requested > GUARD_MAX_RATE_ML_H)
        return GUARD_MAX_RATE_ML_H;
    return requested;
}

/* Add the volume delivered during one tick (flow in ml/h, dt in seconds). */
static inline void guard_integrate(guard_state_t *g, double flow_ml_h, double dt_s)
{
    if (flow_ml_h > 0.0)
        g->delivered_ml += flow_ml_h * dt_s / 3600.0;
}

/*
 * Occlusion: the pump is asked for meaningful flow but the sensor reads
 * almost none for GUARD_OCCL_TICKS in a row. Returns true once latched.
 */
static inline bool guard_check_occlusion(guard_state_t *g, double requested, double flow)
{
    if (requested >= GUARD_OCCL_CMD_MIN_ML_H && flow <= GUARD_OCCL_FLOW_MAX_ML_H) {
        if (++g->occlusion_count >= GUARD_OCCL_TICKS)
            g->alarm = true;
    } else {
        g->occlusion_count = 0;
    }
    return g->alarm;
}

#endif
