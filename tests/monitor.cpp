#ifdef _WIN32
#define localtime_r(src, dest) localtime_s(dest, src)
#endif
#include "../KeroDisplay/kerodisplay/monitor.h"
#include <cassert>
int main() {
  time_t reading = local_stamp("2026-12-21 08:12:00");
  assert(reading > 0);
  assert(days_until(local_stamp("2026-12-22 22:00:00"), reading) == 1);
  assert(days_until(reading, reading) == 0);
  assert(!local_stamp("2026-02-30 08:12:00"));
  assert(!local_stamp(""));
  assert(!local_stamp("invalid"));
  assert(age_seconds(reading, reading + 3600) == 3600);
  assert(age_seconds(reading, 0) == -1);
  assert(age_seconds(0, reading) == -1);
  assert(age_seconds(reading, reading - 1200) == -1);
  assert(!recent(0, reading));
  assert(recent(reading, reading + 5399, 5400));
  assert(!recent(reading, reading + 5400, 5400));
  assert(!recent(reading, reading + 36 * 3600));
  assert(recent(reading, reading + 86401));
  assert(!recent(reading, reading + 2*86400));
  assert(!strcmp(buy_title("no_room"), "No order\nneeded"));
  assert(reserve_forecast("", "model"));
  assert(reserve_forecast("", "nest"));
  assert(!reserve_forecast("", "legacy"));
  assert(!reserve_forecast("empty", "model"));
  assert(reserve_forecast("reserve", ""));
  assert(gauge_pixels(96) == 154);
  assert(gauge_pixels(101) == 160);
  assert(gauge_pixels(-5) == 0);
  assert(!strcmp(buy_title("deadline"), "Order soon"));
  assert(!strcmp(buy_title("buy_now"), "Buy now"));
  assert(!strcmp(buy_title("overdue"), "Overdue"));
  assert(!strcmp(buy_title("wait"), "Wait"));
  assert(!strcmp(buy_title("bad"), "No advice"));
}
