#include "core/a1_config.h"

#if A1_ENABLE_DHT11
#include "hardware/a1_dht11.h"
#include "mico_board.h"
#include "web/a1_http.h"

/* 可调参数。毫秒参数使用 _MS，边沿等待使用 CPU 周期。 */
#define DHT11_GPIO                 MICO_GPIO_9  /* EMW3080B 模组物理 9 脚 */
#define DHT11_STARTUP_WAIT_MS      2000U        /* 上电稳定后才发出首次请求 */
#define DHT11_START_PULSE_MS       22U          /* 主机拉低，协议规定 18～30 ms */
#define DHT11_SAMPLE_INTERVAL_MS   5000U        /* 采样间隔需大于 2 秒 */
#define DHT11_STALE_MS             30000U       /* 无有效读数多久后显示采样失败 */
#define DHT11_EDGE_TIMEOUT_CYCLES  60000U       /* 单个边沿等待上限，接收时屏蔽中断 */
#define DHT11_HISTORY_HOURS        24U          /* 每小时一个历史分组，每组 12 字节 RAM */
#define DHT11_THREAD_STACK_BYTES   0x600U       /* 采样线程栈空间 */

/* 固定协议和序列化参数。 */
#define DHT11_HOUR_MS             3600000U
#define DHT11_FRAME_BYTES         5U
#define DHT11_FRAME_BITS          (DHT11_FRAME_BYTES * 8U)
#define DHT11_HISTORY_POINT_BYTES 16U           /* 每个 JSON 点含分隔符的最大空间 */

_Static_assert(DHT11_HISTORY_HOURS > 0, "DHT11 history needs at least one hour");

typedef enum {
    DHT11_PENDING,
    DHT11_OK,
    DHT11_GPIO_ERROR,
    DHT11_CLOCK_ERROR,
    DHT11_NO_RESPONSE,
    DHT11_PULSE_TIMEOUT,
    DHT11_CHECKSUM_ERROR,
    DHT11_RANGE_ERROR,
    DHT11_THREAD_ERROR,
} dht11_result_t;

typedef struct {
    dht11_result_t result;
    int temperature;
    unsigned humidity;
} dht11_sample_t;

static dht11_sample_t sample;

typedef struct {
    int32_t temperature_sum;
    uint32_t humidity_sum;
    uint16_t count;
} hourly_readings_t;

static hourly_readings_t history[DHT11_HISTORY_HOURS];
static unsigned current_hour;
static uint32_t hour_elapsed_ms;
static uint32_t last_tick;
static uint32_t last_valid_tick;
static bool stale_latched;


static const char *const result_names[] = {
    "pending", "ok", "gpio_error", "clock_error", "no_response",
    "pulse_timeout", "checksum_error", "range_error", "thread_error",
};

/* 等待总线达到指定电平，并记录边沿的时钟计数。 */
static bool wait_for_level(bool level, uint32_t *edge)
{
    uint32_t start = DWT->CYCCNT;
    do {
        if (MicoGpioInputGet(DHT11_GPIO) == level) {
            *edge = DWT->CYCCNT;
            return true;
        }
    } while (DWT->CYCCNT - start < DHT11_EDGE_TIMEOUT_CYCLES);
    return false;
}

/* 释放总线，接收响应和 40 位数据。用高低脉宽的比值区分 0 和 1。 */
static dht11_result_t read_frame(uint8_t frame[DHT11_FRAME_BYTES])
{
    if (MicoGpioInitialize(DHT11_GPIO, INPUT_PULL_UP) != kNoErr) return DHT11_GPIO_ERROR;

    uint32_t edge;
    if (!wait_for_level(true, &edge) || !wait_for_level(false, &edge) ||
        !wait_for_level(true, &edge) || !wait_for_level(false, &edge))
        return DHT11_NO_RESPONSE;

    for (unsigned bit = 0; bit < DHT11_FRAME_BITS; bit++) {
        uint32_t rising, falling;
        if (!wait_for_level(true, &rising) || !wait_for_level(false, &falling))
            return DHT11_PULSE_TIMEOUT;
        frame[bit / 8] = (uint8_t)((frame[bit / 8] << 1) | (falling - rising > rising - edge));
        edge = falling;
    }
    return DHT11_OK;
}

/* 拉低总线发起采样，接收期间短暂屏蔽中断以避免漏读边沿。 */
static dht11_sample_t read_sample(void)
{
    dht11_sample_t reading = { .result = DHT11_CLOCK_ERROR };
    uint32_t cycle = DWT->CYCCNT;
    __asm volatile("nop");
    if (cycle == DWT->CYCCNT) return reading;

    if (MicoGpioInitialize(DHT11_GPIO, OUTPUT_PUSH_PULL) != kNoErr ||
        MicoGpioOutputLow(DHT11_GPIO) != kNoErr) {
        MicoGpioInitialize(DHT11_GPIO, INPUT_PULL_UP);
        reading.result = DHT11_GPIO_ERROR;
        return reading;
    }
    mico_thread_msleep(DHT11_START_PULSE_MS);

    uint8_t frame[DHT11_FRAME_BYTES] = {0};
    uint32_t irq = __get_PRIMASK();
    __disable_irq();
    reading.result = read_frame(frame);
    __set_PRIMASK(irq);
    if (reading.result != DHT11_OK) return reading;

    if ((uint8_t)(frame[0] + frame[1] + frame[2] + frame[3]) != frame[4]) {
        reading.result = DHT11_CHECKSUM_ERROR;
        return reading;
    }
    uint8_t fraction = frame[3] & 0x7f;
    if (frame[0] > 100 || frame[1] > 9 || fraction > 9 || frame[2] > 80 ||
        (frame[0] == 100 && frame[1] != 0)) {
        reading.result = DHT11_RANGE_ERROR;
        return reading;
    }

    reading.temperature = frame[2] * 10 + fraction;
    if (frame[3] & 0x80) reading.temperature = -reading.temperature;
    reading.humidity = frame[0] * 10U + frame[1];
    return reading;
}

/* 按设备运行时间归档，每小时只汇总通过校验的样本。 */
static void record_reading(dht11_sample_t reading, uint32_t now)
{
    uint64_t elapsed = (uint64_t)hour_elapsed_ms + (uint32_t)(now - last_tick);
    last_tick = now;
    unsigned hours = elapsed / DHT11_HOUR_MS;
    hour_elapsed_ms = elapsed % DHT11_HOUR_MS;

    uint32_t irq = __get_PRIMASK();
    __disable_irq();

    if (hours >= DHT11_HISTORY_HOURS) {
        memset(history, 0, sizeof(history));
        current_hour = 0;
    } else {
        while (hours--) {
            current_hour = (current_hour + 1) % DHT11_HISTORY_HOURS;
            history[current_hour] = (hourly_readings_t){0};
        }
    }
    if (reading.result == DHT11_OK) {
        sample = reading;
        last_valid_tick = now;
        stale_latched = false;
        hourly_readings_t *hour = &history[current_hour];
        hour->temperature_sum += reading.temperature;
        hour->humidity_sum += reading.humidity;
        hour->count++;
    } else {
        if (now - last_valid_tick >= DHT11_STALE_MS) stale_latched = true;
        if (sample.result != DHT11_OK) sample = reading;
    }
    __set_PRIMASK(irq);
}

/* 按配置的间隔采样并打印诊断信息。 */
static void dht11_thread(mico_thread_arg_t arg)
{
    (void)arg;
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    last_tick = mico_rtos_get_time();
    mico_thread_msleep(DHT11_STARTUP_WAIT_MS);
    while (1) {
        dht11_sample_t reading = read_sample();
        record_reading(reading, mico_rtos_get_time());
        if (reading.result == DHT11_OK) {
            char json[A1_DHT11_JSON_SIZE];
            a1_dht11_json(json, sizeof(json));
            A1_LOG("DHT11 %s", json);
        } else {
            A1_LOG("DHT11 sample failed: %s", result_names[reading.result]);
        }
        mico_thread_msleep(DHT11_SAMPLE_INTERVAL_MS);
    }
}

/* 创建采样线程，使用原串口 TX 脚作为应用层 GPIO。 */
void a1_dht11_start(void)
{
    last_valid_tick = mico_rtos_get_time();
    if (mico_rtos_create_thread(NULL, MICO_APPLICATION_PRIORITY, "dht11",
                                dht11_thread, DHT11_THREAD_STACK_BYTES, 0) != kNoErr)
        sample.result = DHT11_THREAD_ERROR;
}

/* 输出最近有效读数并标记超时，首次读数前区分等待和失败。 */
void a1_dht11_json(char *output, size_t size)
{
    uint32_t irq = __get_PRIMASK();
    __disable_irq();
    dht11_sample_t reading = sample;
    uint32_t valid_tick = last_valid_tick;
    bool stale = stale_latched;
    __set_PRIMASK(irq);
    stale = stale || mico_rtos_get_time() - valid_tick >= DHT11_STALE_MS;

    if (reading.result != DHT11_OK) {
        snprintf(output, size, "{\"status\":\"%s\",\"temperature\":null,\"humidity\":null}",
                 stale || reading.result == DHT11_THREAD_ERROR ? "failed" : "pending");
        return;
    }
    int magnitude = reading.temperature < 0 ? -reading.temperature : reading.temperature;
    snprintf(output, size, "{\"status\":\"%s\",\"temperature\":%s%d.%d,\"humidity\":%u.%u}",
             stale ? "stale" : "ok", reading.temperature < 0 ? "-" : "", magnitude / 10, magnitude % 10,
             reading.humidity / 10, reading.humidity % 10);
}

/* 输出从旧到新的小时均值，单位为十分之一，缺测位置为 null。 */
int a1_dht11_history_http(httpd_request_t *req)
{
    hourly_readings_t copy[DHT11_HISTORY_HOURS];
    uint32_t irq = __get_PRIMASK();
    __disable_irq();
    unsigned newest = current_hour;
    memcpy(copy, history, sizeof(copy));
    __set_PRIMASK(irq);

    char json[3 + DHT11_HISTORY_HOURS * DHT11_HISTORY_POINT_BYTES];
    size_t used = 0;
    json[used++] = '[';
    for (unsigned i = 0; i < DHT11_HISTORY_HOURS; i++) {
        const hourly_readings_t *hour = &copy[(newest + 1 + i) % DHT11_HISTORY_HOURS];
        if (i) json[used++] = ',';
        if (hour->count) {
            used += snprintf(json + used, sizeof(json) - used, "[%ld,%lu]",
                             (long)(hour->temperature_sum / hour->count),
                             (unsigned long)(hour->humidity_sum / hour->count));
        } else {
            memcpy(json + used, "null", 4);
            used += 4;
        }
    }
    json[used++] = ']';
    json[used] = '\0';
    return send_json(req, json);
}

#endif /* A1_ENABLE_DHT11 */
