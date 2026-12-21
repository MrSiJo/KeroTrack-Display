#pragma once
#include <time.h>
#include <stdio.h>
#include <string.h>

// KeroTrack publishes local UK timestamps. setup() configures UK DST before
// the MQTT loop starts. Reject impossible dates instead of normalising them.
inline time_t local_stamp(const char *value) {
  struct tm t = {};
  if (!value || strlen(value) != 19 ||
      sscanf(value, "%4d-%2d-%2d %2d:%2d:%2d", &t.tm_year, &t.tm_mon,
             &t.tm_mday, &t.tm_hour, &t.tm_min, &t.tm_sec) != 6 ||
      t.tm_year < 2020) return 0;
  t.tm_year -= 1900;
  --t.tm_mon;
  t.tm_isdst = -1;
  time_t result = mktime(&t);
  char check[20];
  if (result <= 0 || !strftime(check, sizeof(check), "%Y-%m-%d %H:%M:%S", &t)
      || strcmp(value, check)) return 0;
  return result;
}

inline long age_seconds(time_t stamp, time_t now) {
  if (!stamp || !now || stamp > now + 60) return -1;
  return stamp > now ? 0 : (long)difftime(now, stamp);
}

inline bool recent(time_t stamp, time_t now, long limit = 36 * 3600) {
  long age = age_seconds(stamp, now);
  return age >= 0 && age < limit;
}

inline int days_until(time_t forecast, time_t now) {
  struct tm t;
  localtime_r(&now, &t);
  t.tm_hour = t.tm_min = t.tm_sec = 0;
  t.tm_isdst = -1;
  time_t today = mktime(&t);
  localtime_r(&forecast, &t);
  t.tm_hour = t.tm_min = t.tm_sec = 0;
  t.tm_isdst = -1;
  // Round across the 23/25-hour days at the DST boundary.
  return (int)((difftime(mktime(&t), today) + 43200) / 86400);
}

// Older retained analyses distinguish the projection from the flat-rate
// fallback only by the heating model. Explicit targets always take priority.
inline bool reserve_forecast(const char *basis, const char *model) {
  if (*basis) return !strcmp(basis, "reserve");
  return !strcmp(model, "model") || !strcmp(model, "nest");
}

inline int gauge_pixels(float percent) {
  return percent <= 0 ? 0 : percent >= 100 ? 160 : int(percent * 1.6f + 0.5f);
}

inline const char *buy_title(const char *state) {
  if (!strcmp(state, "buy_now")) return "Buy now";
  if (!strcmp(state, "no_room")) return "No order\nneeded";
  if (!strcmp(state, "overdue")) return "Overdue";
  if (!strcmp(state, "deadline")) return "Order soon";
  if (!strcmp(state, "wait")) return "Wait";
  return "No advice";
}
