#include "nitro/rtc.h"
#include "platform_app.h"

static s64 g_rtc_offset_seconds = 0;

void RTC_HostSetTimeOffsetSeconds(s64 offset_seconds) {
    g_rtc_offset_seconds = offset_seconds;
}

s64 RTC_HostGetTimeOffsetSeconds(void) {
    return g_rtc_offset_seconds;
}

void RTC_Init(void) {
}

RTCResult RTC_GetDateTime(RTCDate *date, RTCTime *time) {
    PlatformRtcTime t;
    platform_rtc_get_time(g_rtc_offset_seconds, &t);
    if (date) {
        date->year = (t.year >= 2000u) ? (u32)(t.year - 2000u) : 0u;
        date->month = t.month;
        date->day = t.day;
        date->week = (RTCWeek)t.weekday;
    }
    if (time) {
        time->hour = t.hour;
        time->minute = t.minute;
        time->second = t.second;
    }
    return RTC_RESULT_SUCCESS;
}

RTCResult RTC_GetDate(RTCDate *date) {
    return RTC_GetDateTime(date, NULL);
}

RTCResult RTC_GetTime(RTCTime *time) {
    return RTC_GetDateTime(NULL, time);
}
