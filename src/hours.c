#include "hours.h"

#include <ctype.h>
#include <stdio.h>

#define HOUR 60
#define DAY (24 * HOUR)

static void skip_spaces(const char **text)
{
    while (**text == ' ') {
        (*text)++;
    }
}

// Steps past one or two digits. Returns their value, or -1 if there are none.
static int read_digits(const char **text, int *count)
{
    int value = 0;
    for (*count = 0; *count < 2 && isdigit((unsigned char)**text); (*count)++) {
        value = value * 10 + (**text - '0');
        (*text)++;
    }
    return *count > 0 ? value : -1;
}

// Returns minutes since midnight, or -1.
static int read_time(const char **text)
{
    skip_spaces(text);
    int digits, minute = 0;
    const int hour = read_digits(text, &digits);
    if (hour == -1) {
        return -1;
    }
    if (**text == ':') {
        (*text)++;
        minute = read_digits(text, &digits);
        if (digits != 2 || minute >= HOUR) {
            return -1;
        }
    }
    skip_spaces(text);
    const int time = hour * HOUR + minute;
    return time <= DAY ? time : -1;
}

bool hours_parse(const char *text, int *start, int *end)
{
    *start = read_time(&text);
    if (*start == -1 || *start == DAY) {
        return false;
    }
    if (*text == '\0') {
        *end = *start + HOUR;
        return true;
    }
    if (*text != '-') {
        return false;
    }
    text++;
    *end = read_time(&text);
    return *text == '\0' && *end > *start;
}

void hours_format_length(const int64_t seconds, char *out)
{
    const long long minutes = seconds / 60, hours = minutes / HOUR, rest = minutes % HOUR;
    if (hours == 0) {
        snprintf(out, HOURS_TEXT_BYTES, "%lldm", rest);
    } else if (rest == 0) {
        snprintf(out, HOURS_TEXT_BYTES, "%lldh", hours);
    } else {
        snprintf(out, HOURS_TEXT_BYTES, "%lldh %lldm", hours, rest);
    }
}
