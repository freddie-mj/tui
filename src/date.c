#include "date.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#define FAR_AWAY 300 // days
#define YEAR_MIN 1970
#define YEAR_MAX 9999
#define MAX_WORDS 3
#define WORD_BYTES 12

static const char *const MONTHS[] = {
    "january", "february", "march", "april", "may", "june",
    "july", "august", "september", "october", "november", "december",
};
static const char *const WEEKDAYS[] = { "sunday", "monday", "tuesday", "wednesday", "thursday", "friday", "saturday" };

typedef struct {
    int year, month, day; // month and day count from 1
} Civil;

// Both conversions count in 400-year cycles that start on 1 March, so a leap day comes last.
static Day day_from_civil(const Civil date)
{
    const int year = date.year - (date.month <= 2);
    const int cycle = year / 400;
    const int year_of_cycle = year % 400;
    const int day_of_year = (153 * ((date.month + 9) % 12) + 2) / 5 + date.day - 1;
    return cycle * 146097 + year_of_cycle * 365 + year_of_cycle / 4 - year_of_cycle / 100 + day_of_year - 719468;
}

static Civil civil_from_day(const Day day)
{
    const int shifted = day + 719468;
    const int cycle = shifted / 146097;
    const int rest = shifted % 146097;
    const int year = (rest - rest / 1460 + rest / 36524 - rest / 146096) / 365;
    const int day_of_year = rest - (365 * year + year / 4 - year / 100);
    const int month = (5 * day_of_year + 2) / 153;
    return (Civil){
        .year = year + cycle * 400 + (month >= 10),
        .month = month < 10 ? month + 3 : month - 9,
        .day = day_of_year - (153 * month + 2) / 5 + 1,
    };
}

static bool valid(const Civil date)
{
    if (date.year < YEAR_MIN || date.year > YEAR_MAX || date.month < 1 || date.month > 12 || date.day < 1 || date.day > 31) {
        return false;
    }
    return civil_from_day(day_from_civil(date)).day == date.day; // 31 February comes back as 3 March
}

static int weekday(const Day day)
{
    return ((day % 7) + 7 + 4) % 7; // 1 January 1970 was a Thursday
}

Day day_from_tm(const struct tm *date)
{
    return day_from_civil((Civil){ date->tm_year + 1900, date->tm_mon + 1, date->tm_mday });
}

struct tm day_to_tm(const Day day)
{
    const Civil date = civil_from_day(day);
    return (struct tm){ .tm_year = date.year - 1900, .tm_mon = date.month - 1, .tm_mday = date.day, .tm_wday = weekday(day), .tm_isdst = -1 };
}

int64_t day_at(const Day day, const int minute)
{
    struct tm date = day_to_tm(day);
    date.tm_min = minute; // mktime sorts out anything past the end of an hour or a day
    date.tm_isdst = -1;
    return mktime(&date);
}

Day day_clamp(const Day day)
{
    const Day first = day_from_civil((Civil){ YEAR_MIN, 1, 1 }), last = day_from_civil((Civil){ YEAR_MAX, 12, 31 });
    return day < first ? first : day > last ? last : day;
}

Day day_add_months(const Day day, const int months)
{
    Civil date = civil_from_day(day);
    const int month = date.year * 12 + date.month - 1 + months;
    date.year = month / 12;
    date.month = month % 12 + 1;
    if (date.year < YEAR_MIN || date.year > YEAR_MAX) {
        return day;
    }
    while (!valid(date)) {
        date.day--;
    }
    return day_from_civil(date);
}

static bool far_away(const Day day, const Day today)
{
    return day - today > FAR_AWAY || today - day > FAR_AWAY;
}

static void short_name(const char *name, char *out)
{
    snprintf(out, 4, "%c%.2s", toupper((unsigned char)name[0]), name + 1);
}

void day_format_iso(const Day day, char *out)
{
    const Civil date = civil_from_day(day);
    snprintf(out, DAY_TEXT_BYTES, "%04d-%02d-%02d", date.year, date.month, date.day);
}

void day_format_weekday(const Day day, char *out)
{
    short_name(WEEKDAYS[weekday(day)], out);
}

void day_format_month(const Day day, char *out)
{
    const Civil date = civil_from_day(day);
    const char *name = MONTHS[date.month - 1];
    snprintf(out, DAY_TEXT_BYTES, "%c%s %d", toupper((unsigned char)name[0]), name + 1, date.year);
}

void day_format_short(const Day day, const Day today, char *out)
{
    if (far_away(day, today)) {
        day_format_iso(day, out);
        return;
    }
    const Civil date = civil_from_day(day);
    char month[4];
    short_name(MONTHS[date.month - 1], month);
    snprintf(out, DAY_TEXT_BYTES, "%d %s", date.day, month);
}

void day_format(const Day day, const Day today, char *out)
{
    if (far_away(day, today)) {
        day_format_iso(day, out);
        return;
    }
    const Civil date = civil_from_day(day);
    char name[4], month[4];
    day_format_weekday(day, name);
    short_name(MONTHS[date.month - 1], month);
    snprintf(out, DAY_TEXT_BYTES, "%s %d %s", name, date.day, month);
}

void day_format_typed(const Day day, const Day today, char *out)
{
    const Civil date = civil_from_day(day);
    snprintf(out, DAY_TEXT_BYTES, "%d %.3s", date.day, MONTHS[date.month - 1]);
    Day read;
    if (!day_parse(out, today, &read) || read != day) {
        snprintf(out, DAY_TEXT_BYTES, "%d %.3s %d", date.day, MONTHS[date.month - 1], date.year);
    }
}

// Returns which name word is short for, or -1. It needs at least three letters.
static int find_name(const char *word, const char *const *names, const int count)
{
    const size_t len = strlen(word);
    for (int i = 0; i < count && len >= 3; i++) {
        if (strncmp(word, names[i], len) == 0) {
            return i;
        }
    }
    return -1;
}

// Returns the number word holds, or -1 if it is anything but 1 to max_digits digits.
static int read_number(const char *word, const int max_digits)
{
    int value = 0, digits = 0;
    for (; word[digits] != '\0'; digits++) {
        if (digits == max_digits || !isdigit((unsigned char)word[digits])) {
            return -1;
        }
        value = value * 10 + (word[digits] - '0');
    }
    return digits > 0 ? value : -1;
}

// Splits text into lowercase words. Returns how many, or -1 if there are too many or one is too long.
static int split(const char *text, char words[MAX_WORDS][WORD_BYTES])
{
    int count = 0, len = 0;
    for (;; text++) {
        if (*text != ' ' && *text != '\0') {
            if (count == MAX_WORDS || len == WORD_BYTES - 1) {
                return -1;
            }
            words[count][len++] = (char)tolower((unsigned char)*text);
            continue;
        }
        if (len > 0) {
            words[count++][len] = '\0';
            len = 0;
        }
        if (*text == '\0') {
            return count;
        }
    }
}

static bool parse_word(const char *word, const Day today, Day *day)
{
    if (strcmp(word, "today") == 0) {
        *day = today;
        return true;
    }
    if (strcmp(word, "tomorrow") == 0) {
        *day = today + 1;
        return true;
    }
    if (word[0] == '+') {
        const int days = read_number(word + 1, 4);
        *day = today + days;
        return days >= 0;
    }

    const int name = find_name(word, WEEKDAYS, 7);
    if (name != -1) {
        const int ahead = (name - weekday(today) + 7) % 7;
        *day = today + (ahead == 0 ? 7 : ahead);
        return true;
    }

    Civil date;
    int used = 0;
    if (strlen(word) == 10 && sscanf(word, "%4d-%2d-%2d%n", &date.year, &date.month, &date.day, &used) == 3 && used == 10 && valid(date)) {
        *day = day_from_civil(date);
        return true;
    }
    return false;
}

bool day_parse(const char *text, const Day today, Day *day)
{
    char words[MAX_WORDS][WORD_BYTES];
    const int count = split(text, words);
    if (count == 0) {
        *day = NO_DAY;
        return true;
    }
    if (count == 1) {
        return parse_word(words[0], today, day);
    }
    if (count < 0) {
        return false;
    }

    Civil date = { .day = read_number(words[0], 2), .month = find_name(words[1], MONTHS, 12) + 1 };
    if (count == 3) {
        date.year = read_number(words[2], 4);
        if (!valid(date)) {
            return false;
        }
        *day = day_from_civil(date);
        return true;
    }

    // the next time it comes round, which for 29 February can be 8 years
    const int this_year = civil_from_day(today).year;
    for (date.year = this_year; date.year <= this_year + 8; date.year++) {
        if (valid(date) && day_from_civil(date) >= today) {
            *day = day_from_civil(date);
            return true;
        }
    }
    return false;
}
