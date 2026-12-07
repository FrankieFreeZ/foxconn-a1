#ifndef A1_SCHEDULE_H
#define A1_SCHEDULE_H

#include "web/a1_http.h"

typedef struct { int32_t seconds; int action; } a1_countdown_status_t;

/* 启动周期性 SNTP 时间同步。 */
void a1_schedule_start(void);
/* 检查系统 UTC 是否已完成同步。 */
bool a1_schedule_time_ready(void);
/* 按秒推进倒计时并执行到期动作。 */
void a1_countdown_tick(void);
/* 检查定时任务和夜间状态。 */
void a1_schedule_tick(void);
/* 返回剩余时间和倒计时动作。 */
a1_countdown_status_t a1_countdown_status(void);
/* 处理网页定时任务配置。 */
int h_task(httpd_request_t *req);
/* 处理网页倒计时设置请求。 */
int h_countdown(httpd_request_t *req);

#endif
