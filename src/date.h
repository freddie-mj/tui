#ifndef DATE_H
#define DATE_H

#include <stdint.h>
#include <time.h>

// A date, as days since 1 January 1970. There is no time of day or time zone in it.
typedef int32_t Day;

static constexpr Day NO_DAY = INT32_MIN;

#define DAY_TEXT_BYTES 16

Day day_from_tm(const struct tm *date);
struct tm day_to_tm(Day day); // midnight at its start, with the weekday filled in
// When the clock here says that many minutes past midnight, in unix seconds. More than a day runs into the next.
int64_t day_at(Day day, int minute);

// The same day of another month, or the last one if that month is shorter.
Day day_add_months(Day day, int months);
// The nearest day that can be written down, which is any from 1970 to 9999.
Day day_clamp(Day day);

// Each writes at most DAY_TEXT_BYTES. A date more than about 10 months away is always written as
// 2027-12-18, because without its year it could be mistaken for a nearer one.
void day_format(Day day, Day today, char *out);         // Fri 18 Dec
void day_format_short(Day day, Day today, char *out);   // 18 Dec
void day_format_weekday(Day day, char *out);            // Fri
void day_format_month(Day day, char *out);              // December 2026
void day_format_iso(Day day, char *out);                // 2026-12-18
void day_format_typed(Day day, Day today, char *out);   // 18 dec, with the year if day_parse() needs it

// Reads what someone typed: nothing, today, tomorrow, fri, 18 dec, 18 dec 2027, 2027-12-18 or +3.
// Nothing gives NO_DAY. Returns false if it isn't a date.
bool day_parse(const char *text, Day today, Day *day);

#endif //DATE_H
