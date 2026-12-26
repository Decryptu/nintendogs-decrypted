#ifndef NINTENDOGS_NITRO_RTC_H
#define NINTENDOGS_NITRO_RTC_H

#include "nitro/types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum RTCResult {
    RTC_RESULT_SUCCESS = 0,
    RTC_RESULT_BUSY = 1,
    RTC_RESULT_ILLEGAL_PARAMETER = 2,
    RTC_RESULT_SEND_ERROR = 3,
    RTC_RESULT_INVALID_COMMAND = 4,
    RTC_RESULT_ILLEGAL_STATUS = 5,
    RTC_RESULT_FATAL_ERROR = 6
} RTCResult;

typedef enum RTCWeek {
    RTC_WEEK_SUNDAY = 0,
    RTC_WEEK_MONDAY = 1,
    RTC_WEEK_TUESDAY = 2,
    RTC_WEEK_WEDNESDAY = 3,
    RTC_WEEK_THURSDAY = 4,
    RTC_WEEK_FRIDAY = 5,
    RTC_WEEK_SATURDAY = 6
} RTCWeek;

typedef struct RTCDate {
    u32 year;     /* 0..99 (years since 2000) */
    u32 month;    /* 1..12 */
    u32 day;      /* 1..31 */
    RTCWeek week; /* 0..6 */
} RTCDate;

typedef struct RTCTime {
    u32 hour;   /* 0..23 */
    u32 minute; /* 0..59 */
    u32 second; /* 0..59 */
} RTCTime;

/* Host-side time-skip/offset control (seconds). */
void RTC_HostSetTimeOffsetSeconds(s64 offset_seconds);
s64 RTC_HostGetTimeOffsetSeconds(void);

/* NitroSDK RTC API */
void RTC_Init(void);
RTCResult RTC_GetDate(RTCDate *date);
RTCResult RTC_GetTime(RTCTime *time);
RTCResult RTC_GetDateTime(RTCDate *date, RTCTime *time);

#ifdef __cplusplus
}
#endif

#endif /* NINTENDOGS_NITRO_RTC_H */
