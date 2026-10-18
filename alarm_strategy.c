/**
 * alarm_strategy.c — 帧级概率 → 哭声事件报警 策略实现
 *
 * 用法:
 *   alarm_strategy_t *s = alarm_strategy_create("asymmetric_envelope", NULL);
 *   alarm_event_t event;
 *   for each frame:
 *       if (s->update(s, prob, timestamp, &event))
 *           on_alarm_event(&event);
 *   s->flush(s, &event);
 *   s->destroy(s);
 */

#include "alarm_strategy.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define STATE_SILENT          0
#define STATE_TRIGGERING      1
#define STATE_AWAITING_SECOND 1
#define STATE_ALARMING        2

#define INIT_CAPACITY  64

static int ensure_capacity(float **probs, float **ts_list,
                           int *capacity, int needed)
{
    if (needed <= *capacity) return 0;

    int new_cap = *capacity * 2;
    while (new_cap < needed) new_cap *= 2;

    float *new_probs = (float *)realloc(*probs, (size_t)new_cap * sizeof(float));
    float *new_ts    = (float *)realloc(*ts_list, (size_t)new_cap * sizeof(float));
    if (!new_probs || !new_ts) {
        free(new_probs);
        free(new_ts);
        return -1;
    }

    *probs    = new_probs;
    *ts_list  = new_ts;
    *capacity = new_cap;
    return 0;
}

static void build_event(float alarm_start_ts,
                        const float *probs, const float *ts_list, int count,
                        alarm_event_t *out)
{
    if (!probs || count == 0) {
        memset(out, 0, sizeof(*out));
        out->start_time = alarm_start_ts;
        return;
    }

    double sum = 0.0;
    float  max_val = 0.0f;
    for (int i = 0; i < count; i++) {
        sum += probs[i];
        if (probs[i] > max_val) max_val = probs[i];
    }

    out->start_time     = alarm_start_ts;
    out->end_time       = ts_list[count - 1];
    out->confidence     = (float)(sum / (double)count);
    out->max_confidence = max_val;
    out->frame_count    = count;
    out->is_onset       = 0;
}

static float parse_float_param(const char *params, const char *key, float defval)
{
    if (!params || !key) return defval;

    const char *pos = strstr(params, key);
    if (!pos) return defval;

    pos += strlen(key);
    if (*pos != '=') return defval;
    pos++;

    char *end;
    float val = strtof(pos, &end);
    if (end == pos) return defval;
    return val;
}

#define DEFAULT_ATTACK_COEF   0.5f
#define DEFAULT_RELEASE_COEF  0.92f
#define DEFAULT_HIGH_THR      0.9f
#define DEFAULT_LOW_THR       0.25f
#define DEFAULT_MIN_DURATION  0.5f

typedef struct {
    float attack_coef;
    float release_coef;
    float high_thr;
    float low_thr;
    float min_duration;

    float envelope;

    int    state;
    float  trigger_entry_ts;
    float  high_since_ts;
    float  alarm_start_ts;

    float *probs;
    float *ts_list;
    int    count;
    int    capacity;
} asym_env_priv_t;

static void asym_env_reset(alarm_strategy_t *self)
{
    asym_env_priv_t *p = (asym_env_priv_t *)self->priv;
    p->envelope         = 0.0f;
    p->state            = STATE_SILENT;
    p->trigger_entry_ts = 0.0f;
    p->high_since_ts    = 0.0f;
    p->alarm_start_ts   = 0.0f;
    p->count            = 0;
    self->is_alarming   = 0;
}

static int asym_env_update(alarm_strategy_t *self, float prob, float timestamp,
                           alarm_event_t *out_event)
{
    asym_env_priv_t *p = (asym_env_priv_t *)self->priv;

    if (p->count == 0 && p->state == STATE_SILENT) {
        p->envelope = prob;
    } else if (prob > p->envelope) {
        p->envelope = p->attack_coef * prob +
                      (1.0f - p->attack_coef) * p->envelope;
    } else {
        p->envelope = p->release_coef * p->envelope +
                      (1.0f - p->release_coef) * prob;
    }

    if (p->state == STATE_SILENT) {
        if (p->envelope >= p->high_thr) {
            p->state = STATE_TRIGGERING;
            p->trigger_entry_ts = timestamp;
            p->high_since_ts    = timestamp;
            if (ensure_capacity(&p->probs, &p->ts_list,
                                &p->capacity, 1) != 0) return 0;
            p->probs[0]   = prob;
            p->ts_list[0] = timestamp;
            p->count = 1;
        }
        return 0;
    }

    if (p->state == STATE_TRIGGERING) {
        if (ensure_capacity(&p->probs, &p->ts_list,
                            &p->capacity, p->count + 1) != 0) return 0;
        p->probs[p->count]   = prob;
        p->ts_list[p->count] = timestamp;
        p->count++;

        if (p->envelope < p->low_thr) {
            p->state = STATE_SILENT;
            p->count = 0;
            p->high_since_ts = 0.0f;
            return 0;
        }

        if (p->envelope >= p->high_thr) {
            if (p->high_since_ts == 0.0f) {
                p->high_since_ts = timestamp;
            } else if (timestamp - p->high_since_ts >= p->min_duration) {
                p->state = STATE_ALARMING;
                p->alarm_start_ts = p->trigger_entry_ts;
                self->is_alarming = 1;
                build_event(p->alarm_start_ts,
                            p->probs, p->ts_list, p->count, out_event);
                out_event->is_onset = 1;
                return 1;
            }
        } else {
            p->high_since_ts = 0.0f;
        }
        return 0;
    }

    if (p->state == STATE_ALARMING) {
        if (ensure_capacity(&p->probs, &p->ts_list,
                            &p->capacity, p->count + 1) != 0) return 0;
        p->probs[p->count]   = prob;
        p->ts_list[p->count] = timestamp;
        p->count++;

        if (p->envelope < p->low_thr) {
            p->state = STATE_SILENT;
            self->is_alarming = 0;
            build_event(p->alarm_start_ts,
                        p->probs, p->ts_list, p->count, out_event);
            p->count = 0;
            return 1;
        }
        return 0;
    }

    return 0;
}

static int asym_env_flush(alarm_strategy_t *self, alarm_event_t *out_event)
{
    asym_env_priv_t *p = (asym_env_priv_t *)self->priv;

    if (p->state == STATE_ALARMING) {
        self->is_alarming = 0;
        p->state = STATE_SILENT;
        build_event(p->alarm_start_ts,
                    p->probs, p->ts_list, p->count, out_event);
        p->count = 0;
        return 1;
    }

    p->state = STATE_SILENT;
    self->is_alarming = 0;
    p->count = 0;
    p->high_since_ts = 0.0f;
    return 0;
}

static void asym_env_destroy(alarm_strategy_t *self)
{
    if (!self || !self->priv) return;
    asym_env_priv_t *p = (asym_env_priv_t *)self->priv;
    free(p->probs);
    free(p->ts_list);
    free(p);
    free(self);
}

static alarm_strategy_t *asymmetric_envelope_create(
    float attack_coef, float release_coef,
    float high_thr, float low_thr, float min_duration)
{
    alarm_strategy_t *s = (alarm_strategy_t *)calloc(1, sizeof(alarm_strategy_t));
    asym_env_priv_t  *p = (asym_env_priv_t *)calloc(1, sizeof(asym_env_priv_t));
    if (!s || !p) { free(s); free(p); return NULL; }

    p->attack_coef   = attack_coef;
    p->release_coef  = release_coef;
    p->high_thr      = high_thr;
    p->low_thr       = low_thr;
    p->min_duration  = min_duration;
    p->envelope      = 0.0f;
    p->state         = STATE_SILENT;
    p->count         = 0;
    p->capacity      = INIT_CAPACITY;

    p->probs   = (float *)malloc((size_t)INIT_CAPACITY * sizeof(float));
    p->ts_list = (float *)malloc((size_t)INIT_CAPACITY * sizeof(float));
    if (!p->probs || !p->ts_list) {
        free(p->probs); free(p->ts_list); free(p); free(s);
        return NULL;
    }

    s->name        = ALARM_STRATEGY_ASYMMETRIC_ENVELOPE;
    s->priv        = p;
    s->is_alarming = 0;
    s->update      = asym_env_update;
    s->reset       = asym_env_reset;
    s->flush       = asym_env_flush;
    s->destroy     = asym_env_destroy;

    return s;
}

#define DEFAULT_MIN_GAP  3.0f

typedef struct {
    float attack_coef;
    float release_coef;
    float high_thr;
    float low_thr;
    float min_gap;

    float envelope;

    int    state;
    float  first_high_ts;
    float  alarm_start_ts;

    float *probs;
    float *ts_list;
    int    count;
    int    capacity;
} dual_confirm_priv_t;

static void dual_env_reset(alarm_strategy_t *self)
{
    dual_confirm_priv_t *p = (dual_confirm_priv_t *)self->priv;
    p->envelope        = 0.0f;
    p->state           = STATE_SILENT;
    p->first_high_ts   = 0.0f;
    p->alarm_start_ts  = 0.0f;
    p->count           = 0;
    self->is_alarming  = 0;
}

static int dual_env_update(alarm_strategy_t *self, float prob, float timestamp,
                           alarm_event_t *out_event)
{
    dual_confirm_priv_t *p = (dual_confirm_priv_t *)self->priv;

    if (p->count == 0 && p->state == STATE_SILENT) {
        p->envelope = prob;
    } else if (prob > p->envelope) {
        p->envelope = p->attack_coef * prob +
                      (1.0f - p->attack_coef) * p->envelope;
    } else {
        p->envelope = p->release_coef * p->envelope +
                      (1.0f - p->release_coef) * prob;
    }

    if (p->state == STATE_SILENT) {
        if (prob >= p->high_thr) {
            p->state = STATE_AWAITING_SECOND;
            p->first_high_ts = timestamp;
            if (ensure_capacity(&p->probs, &p->ts_list,
                                &p->capacity, 1) != 0) return 0;
            p->probs[0]   = prob;
            p->ts_list[0] = timestamp;
            p->count = 1;
        }
        return 0;
    }

    if (p->state == STATE_AWAITING_SECOND) {
        if (ensure_capacity(&p->probs, &p->ts_list,
                            &p->capacity, p->count + 1) != 0) return 0;
        p->probs[p->count]   = prob;
        p->ts_list[p->count] = timestamp;
        p->count++;

        if (p->envelope < p->low_thr) {
            p->state = STATE_SILENT;
            p->count = 0;
            return 0;
        }

        if (prob >= p->high_thr &&
            timestamp - p->first_high_ts >= p->min_gap) {
            p->state = STATE_ALARMING;
            p->alarm_start_ts = p->first_high_ts;
            self->is_alarming = 1;
            build_event(p->alarm_start_ts,
                        p->probs, p->ts_list, p->count, out_event);
            out_event->is_onset = 1;
            return 1;
        }
        return 0;
    }

    if (p->state == STATE_ALARMING) {
        if (ensure_capacity(&p->probs, &p->ts_list,
                            &p->capacity, p->count + 1) != 0) return 0;
        p->probs[p->count]   = prob;
        p->ts_list[p->count] = timestamp;
        p->count++;

        if (p->envelope < p->low_thr) {
            p->state = STATE_SILENT;
            self->is_alarming = 0;
            build_event(p->alarm_start_ts,
                        p->probs, p->ts_list, p->count, out_event);
            p->count = 0;
            return 1;
        }
        return 0;
    }

    return 0;
}

static int dual_env_flush(alarm_strategy_t *self, alarm_event_t *out_event)
{
    dual_confirm_priv_t *p = (dual_confirm_priv_t *)self->priv;

    if (p->state == STATE_ALARMING) {
        self->is_alarming = 0;
        p->state = STATE_SILENT;
        build_event(p->alarm_start_ts,
                    p->probs, p->ts_list, p->count, out_event);
        p->count = 0;
        return 1;
    }

    p->state = STATE_SILENT;
    self->is_alarming = 0;
    p->count = 0;
    return 0;
}

static void dual_env_destroy(alarm_strategy_t *self)
{
    if (!self || !self->priv) return;
    dual_confirm_priv_t *p = (dual_confirm_priv_t *)self->priv;
    free(p->probs);
    free(p->ts_list);
    free(p);
    free(self);
}

static alarm_strategy_t *dual_confirm_envelope_create(
    float attack_coef, float release_coef,
    float high_thr, float low_thr, float min_gap)
{
    alarm_strategy_t *s = (alarm_strategy_t *)calloc(1, sizeof(alarm_strategy_t));
    dual_confirm_priv_t *p = (dual_confirm_priv_t *)calloc(1, sizeof(dual_confirm_priv_t));
    if (!s || !p) { free(s); free(p); return NULL; }

    p->attack_coef   = attack_coef;
    p->release_coef  = release_coef;
    p->high_thr      = high_thr;
    p->low_thr       = low_thr;
    p->min_gap       = min_gap;
    p->envelope      = 0.0f;
    p->state         = STATE_SILENT;
    p->count         = 0;
    p->capacity      = INIT_CAPACITY;

    p->probs   = (float *)malloc((size_t)INIT_CAPACITY * sizeof(float));
    p->ts_list = (float *)malloc((size_t)INIT_CAPACITY * sizeof(float));
    if (!p->probs || !p->ts_list) {
        free(p->probs); free(p->ts_list); free(p); free(s);
        return NULL;
    }

    s->name        = ALARM_STRATEGY_DUAL_CONFIRM_ENVELOPE;
    s->priv        = p;
    s->is_alarming = 0;
    s->update      = dual_env_update;
    s->reset       = dual_env_reset;
    s->flush       = dual_env_flush;
    s->destroy     = dual_env_destroy;

    return s;
}

alarm_strategy_t *alarm_strategy_create(const char *name, const char *params)
{
    if (!name) return NULL;

    if (strcmp(name, ALARM_STRATEGY_ASYMMETRIC_ENVELOPE) == 0) {
        float attack_coef  = parse_float_param(params, "attack_coef",  DEFAULT_ATTACK_COEF);
        float release_coef = parse_float_param(params, "release_coef", DEFAULT_RELEASE_COEF);
        float high_thr     = parse_float_param(params, "high_thr",     DEFAULT_HIGH_THR);
        float low_thr      = parse_float_param(params, "low_thr",      DEFAULT_LOW_THR);
        float min_duration = parse_float_param(params, "min_duration", DEFAULT_MIN_DURATION);

        printf("[alarm] strategy='%s' attack=%.2f release=%.2f "
               "high=%.2f low=%.2f min_dur=%.1fs\n",
               name, attack_coef, release_coef,
               high_thr, low_thr, min_duration);

        return asymmetric_envelope_create(attack_coef, release_coef,
                                          high_thr, low_thr, min_duration);
    }

    if (strcmp(name, ALARM_STRATEGY_DUAL_CONFIRM_ENVELOPE) == 0) {
        float attack_coef  = parse_float_param(params, "attack_coef",  DEFAULT_ATTACK_COEF);
        float release_coef = parse_float_param(params, "release_coef", DEFAULT_RELEASE_COEF);
        float high_thr     = parse_float_param(params, "high_thr",     DEFAULT_HIGH_THR);
        float low_thr      = parse_float_param(params, "low_thr",      DEFAULT_LOW_THR);
        float min_gap      = parse_float_param(params, "min_gap",      DEFAULT_MIN_GAP);

        printf("[alarm] strategy='%s' attack=%.2f release=%.2f "
               "high=%.2f low=%.2f min_gap=%.1fs\n",
               name, attack_coef, release_coef,
               high_thr, low_thr, min_gap);

        return dual_confirm_envelope_create(attack_coef, release_coef,
                                            high_thr, low_thr, min_gap);
    }

    fprintf(stderr, "[alarm] unknown strategy: '%s'\n", name);
    return NULL;
}
