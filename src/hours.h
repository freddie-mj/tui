#ifndef HOURS_H
#define HOURS_H

#include <stdint.h>

#define HOURS_TEXT_BYTES 24

// Reads a time of day or a range of them, such as 14:00, 14-15:30 or 22-24:00, as minutes since
// midnight. A time on its own lasts an hour, even past midnight. Returns false if it can't be read,
// or if the end isn't after the start.
bool hours_parse(const char *text, int *start, int *end);

// Writes how long something lasts: 15m, 2h or 1h 30m. At most HOURS_TEXT_BYTES.
void hours_format_length(int64_t seconds, char *out);

#endif //HOURS_H
