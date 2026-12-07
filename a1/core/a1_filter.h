#ifndef A1_FILTER_H
#define A1_FILTER_H

#include "mico.h"

#define A1_FILTER_DEFAULT_HOURS 800U
#define A1_FILTER_MIN_HOURS 100U
#define A1_FILTER_MAX_HOURS 5000U

typedef struct {
    uint32_t runtime_seconds;
    uint32_t equivalent_seconds;
    uint32_t remaining_seconds;
    unsigned rating_hours;
    unsigned percent;
    bool migrated;
} a1_filter_status_t;

/* 装载滤芯扩展数据，首次升级时折算旧累计。 */
void a1_filter_init(void);
/* 按实际经过时间累计滤芯运行与消耗。 */
void a1_filter_tick(void);
/* 获取供网页和 MQTT 共用的滤芯估算。 */
a1_filter_status_t a1_filter_status(void);
/* 调整等效额定寿命，保留已有累计。 */
bool a1_filter_set_rating(unsigned hours);
/* 更换滤芯后清除滤芯累计，保留额定寿命。 */
void a1_filter_reset(void);

#endif
