/**
 * alarm_strategy.h — 帧级概率 → 哭声事件报警 策略框架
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

#ifndef ALARM_STRATEGY_H
#define ALARM_STRATEGY_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float start_time;
    float end_time;
    float confidence;
    float max_confidence;
    int   frame_count;
    int   is_onset;
} alarm_event_t;

typedef void (*alarm_callback_t)(const alarm_event_t *event, void *user_data);

typedef struct alarm_strategy_s alarm_strategy_t;

struct alarm_strategy_s {
    const char *name;
    void       *priv;
    int         is_alarming;

    int (*update)(alarm_strategy_t *self, float prob, float timestamp,
                  alarm_event_t *out_event);
    void (*reset)(alarm_strategy_t *self);
    int (*flush)(alarm_strategy_t *self, alarm_event_t *out_event);
    void (*destroy)(alarm_strategy_t *self);
};

#define ALARM_STRATEGY_ASYMMETRIC_ENVELOPE   "asymmetric_envelope"
#define ALARM_STRATEGY_DUAL_CONFIRM_ENVELOPE "dual_confirm_envelope"

alarm_strategy_t *alarm_strategy_create(const char *name, const char *params);

#ifdef __cplusplus
}
#endif

#endif /* ALARM_STRATEGY_H */
