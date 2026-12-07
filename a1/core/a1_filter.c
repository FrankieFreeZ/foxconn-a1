#include "core/a1_config.h"
#include "core/a1_filter.h"
#include "hardware/a1_hardware.h"

#define FILTER_CONFIG_TAG 0x41314631U
#define FILTER_LEGACY_WEIGHT 70U
#define FILTER_CHECKPOINT_SECONDS 1800U
#define HOUR_SECONDS 3600U

static uint32_t last_tick;
static uint32_t pending_ms;
static uint32_t checkpoint_seconds;

/* 按风速在相邻档位权重之间线性插值，权重单位为百分比。 */
static unsigned filter_weight(unsigned speed)
{
    static const unsigned speeds[] = {20, 35, 60, 85, 100};
    static const unsigned weights[] = {45, 55, 70, 85, 100};
    for (unsigned i = 0; i < sizeof(speeds) / sizeof(speeds[0]); i++) {
        if (speed <= speeds[i]) {
            if (i == 0) return weights[0];
            return weights[i - 1] + (speed - speeds[i - 1]) *
                   (weights[i] - weights[i - 1]) / (speeds[i] - speeds[i - 1]);
        }
    }
    return 100;
}

/* 保留旧配置布局，只有缺少有效扩展标记时才迁移。 */
void a1_filter_init(void)
{
    last_tick = mico_rtos_get_time();
    if (cfg->filter_tag != FILTER_CONFIG_TAG ||
        cfg->filter_rating_hours < A1_FILTER_MIN_HOURS ||
        cfg->filter_rating_hours > A1_FILTER_MAX_HOURS ||
        cfg->filter_fraction >= 100) {
        uint64_t estimated = (uint64_t)cfg->filter_seconds * FILTER_LEGACY_WEIGHT;
        cfg->filter_equivalent_seconds = (uint32_t)(estimated / 100);
        cfg->filter_fraction = (uint8_t)(estimated % 100);
        cfg->filter_rating_hours = A1_FILTER_DEFAULT_HOURS;
        cfg->filter_migrated = cfg->filter_seconds != 0;
        cfg->filter_tag = FILTER_CONFIG_TAG;
        cfg_dirty = 1;
    }
}

/* 停机时停止累计，运行中每半小时请求一次配置保存。 */
void a1_filter_tick(void)
{
    uint32_t now = mico_rtos_get_time();
    uint32_t elapsed = now - last_tick;
    last_tick = now;
    if (!cfg->power || cfg->lock) return;

    uint64_t milliseconds = (uint64_t)elapsed + pending_ms;
    uint32_t seconds = (uint32_t)(milliseconds / 1000);
    pending_ms = (uint32_t)(milliseconds % 1000);
    unsigned weight = filter_weight((unsigned)a1_fan_target_speed());
    uint32_t irq = __get_PRIMASK();
    __disable_irq();
    if (UINT32_MAX - cfg->filter_seconds >= seconds) cfg->filter_seconds += seconds;
    else cfg->filter_seconds = UINT32_MAX;
    uint64_t equivalent = (uint64_t)seconds * weight + cfg->filter_fraction;
    uint32_t extra = (uint32_t)(equivalent / 100);
    if (UINT32_MAX - cfg->filter_equivalent_seconds >= extra)
        cfg->filter_equivalent_seconds += extra;
    else cfg->filter_equivalent_seconds = UINT32_MAX;
    cfg->filter_fraction = (uint8_t)(equivalent % 100);
    checkpoint_seconds += seconds;
    if (checkpoint_seconds >= FILTER_CHECKPOINT_SECONDS) {
        checkpoint_seconds %= FILTER_CHECKPOINT_SECONDS;
        cfg_dirty = 1;
    }
    __set_PRIMASK(irq);
}

/* 复制同一份计数后计算剩余寿命，百分比有余量时最少显示 1%。 */
a1_filter_status_t a1_filter_status(void)
{
    uint32_t irq = __get_PRIMASK();
    __disable_irq();
    a1_filter_status_t status = {
        .runtime_seconds = cfg->filter_seconds,
        .equivalent_seconds = cfg->filter_equivalent_seconds,
        .rating_hours = cfg->filter_rating_hours,
        .migrated = cfg->filter_migrated,
    };
    __set_PRIMASK(irq);

    uint32_t rated = status.rating_hours * HOUR_SECONDS;
    if (status.equivalent_seconds < rated) {
        status.remaining_seconds = rated - status.equivalent_seconds;
        status.percent = (status.remaining_seconds * 100 + rated - 1) / rated;
    }
    return status;
}

/* 更新额定寿命后安排保存。 */
bool a1_filter_set_rating(unsigned hours)
{
    if (hours < A1_FILTER_MIN_HOURS || hours > A1_FILTER_MAX_HOURS) return false;
    if (cfg->filter_rating_hours != hours) {
        cfg->filter_rating_hours = hours;
        cfg_dirty = 1;
    }
    return true;
}

/* 清除滤芯累计，不影响整机使用时间。 */
void a1_filter_reset(void)
{
    uint32_t irq = __get_PRIMASK();
    __disable_irq();
    cfg->filter_seconds = 0;
    cfg->filter_equivalent_seconds = 0;
    cfg->filter_fraction = 0;
    cfg->filter_migrated = false;
    pending_ms = 0;
    checkpoint_seconds = 0;
    cfg_dirty = 1;
    __set_PRIMASK(irq);
}
