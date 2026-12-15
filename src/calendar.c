#include "calendar.h"

#include <limits.h>
#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "files.h"

#define BUSY_MS 1000 // how long to wait for a sync to finish writing
#define DAY_SECONDS 86400
#define LONGEST_DAYS 366 // an event is listed on at most this many days

static bool database_path(char *out, const int space)
{
    return file_path("XDG_DATA_HOME", ".local/share", "calendar.db", out, space);
}

// Returns nullptr if it isn't there or can't be opened.
static sqlite3 *open_database()
{
    char path[PATH_MAX];
    sqlite3 *db = nullptr;
    if (!database_path(path, sizeof(path))) {
        return nullptr;
    }
    if (sqlite3_open_v2(path, &db, SQLITE_OPEN_READWRITE, nullptr) != SQLITE_OK) {
        sqlite3_close(db);
        return nullptr;
    }
    sqlite3_busy_timeout(db, BUSY_MS);
    return db;
}

// ---- Reading ----

static void free_events(Calendar *calendar)
{
    for (int i = 0; i < calendar->event_count; i++) {
        free(calendar->events[i].calendar);
        free(calendar->events[i].id);
        free(calendar->events[i].calendar_name);
        free(calendar->events[i].series);
        free((char *)calendar->events[i].fields.title);
        free((char *)calendar->events[i].fields.place);
    }
    free(calendar->events);
    free(calendar->occurrences);
}

void calendar_free(Calendar *calendar)
{
    free_events(calendar);
    *calendar = (Calendar){0};
}

static char *copy_text(sqlite3_stmt *row, const int column)
{
    const unsigned char *text = sqlite3_column_text(row, column);
    return strdup(text != nullptr ? (const char *)text : "");
}

static void to_local(const int64_t seconds, Day *day, int *minute)
{
    const time_t time = (time_t)seconds;
    struct tm local = {0};
    localtime_r(&time, &local);
    *day = day_from_tm(&local);
    *minute = local.tm_hour * 60 + local.tm_min;
}

// Moves start and end to the times of day that a whole series is changing to, starting on this day.
static void set_times(const Day day, const int64_t series_start, const int64_t series_end, int64_t *start, int64_t *end)
{
    Day first, last;
    int minute, end_minute;
    to_local(series_start, &first, &minute);
    to_local(series_end, &last, &end_minute);
    *start = day_at(day, minute);
    *end = day_at(day + last - first, end_minute);
}

static void work_out_days(CalendarEvent *event)
{
    if (event->fields.all_day) {
        event->first = (Day)event->fields.start;
        event->last = event->fields.end > event->fields.start ? (Day)event->fields.end - 1 : event->first;
        return;
    }
    to_local(event->fields.start, &event->first, &event->minute);
    to_local(event->fields.end, &event->last, &event->end_minute);
    if (event->end_minute == 0 && event->last > event->first) {
        event->last--; // midnight belongs to the day before
        event->end_minute = 24 * 60;
    }
}

static bool add_event(Calendar *calendar, sqlite3_stmt *row)
{
    if (calendar->event_count == calendar->event_space) {
        const int space = calendar->event_space == 0 ? 64 : calendar->event_space * 2;
        CalendarEvent *events = realloc(calendar->events, space * sizeof(*events));
        if (events == nullptr) {
            return false;
        }
        calendar->events = events;
        calendar->event_space = space;
    }
    CalendarEvent *event = &calendar->events[calendar->event_count++];
    *event = (CalendarEvent){
        .id = copy_text(row, 0),
        .fields = {
            .title = copy_text(row, 1), .place = copy_text(row, 2), .all_day = sqlite3_column_int(row, 3) != 0,
            .start = sqlite3_column_int64(row, 4), .end = sqlite3_column_int64(row, 5),
        },
        .series = copy_text(row, 6),
        .waiting = sqlite3_column_int(row, 7) != 0,
        .calendar = copy_text(row, 8), .calendar_name = copy_text(row, 9),
        .colour = sqlite3_column_type(row, 10) == SQLITE_NULL ? NO_COLOUR : (uint32_t)sqlite3_column_int(row, 10),
        .editable = sqlite3_column_int(row, 11) != 0,
    };
    if (sqlite3_column_type(row, 12) != SQLITE_NULL) {
        Day day;
        int minute;
        to_local(event->fields.start, &day, &minute);
        set_times(day, sqlite3_column_int64(row, 12), sqlite3_column_int64(row, 13), &event->fields.start, &event->fields.end);
    }
    work_out_days(event);
    return event->id != nullptr && event->calendar != nullptr && event->calendar_name != nullptr
        && event->series != nullptr && event->fields.title != nullptr && event->fields.place != nullptr;
}

static int compare_events(const void *a, const void *b)
{
    const CalendarEvent *one = a, *two = b;
    if (one->fields.start != two->fields.start) {
        return one->fields.start < two->fields.start ? -1 : 1;
    }
    const int title = strcmp(one->fields.title, two->fields.title);
    const int id = title != 0 ? title : strcmp(one->id, two->id);
    return id != 0 ? id : strcmp(one->calendar, two->calendar);
}

static bool add_occurrence(Calendar *calendar, const Occurrence occurrence)
{
    if (calendar->count == calendar->space) {
        const int space = calendar->space == 0 ? 64 : calendar->space * 2;
        Occurrence *occurrences = realloc(calendar->occurrences, space * sizeof(*occurrences));
        if (occurrences == nullptr) {
            return false;
        }
        calendar->occurrences = occurrences;
        calendar->space = space;
    }
    calendar->occurrences[calendar->count++] = occurrence;
    return true;
}

static int compare_occurrences(const void *a, const void *b)
{
    const Occurrence *one = a, *two = b;
    if (one->day != two->day) {
        return one->day < two->day ? -1 : 1;
    }
    if (one->timed != two->timed) {
        return one->timed ? 1 : -1; // what lasts all day comes first
    }
    return one->event < two->event ? -1 : 1; // events are already in order of when they start
}

static bool list_occurrences(Calendar *calendar)
{
    if (calendar->event_count > 0) {
        qsort(calendar->events, calendar->event_count, sizeof(*calendar->events), compare_events);
    }
    for (int i = 0; i < calendar->event_count; i++) {
        const CalendarEvent *event = &calendar->events[i];
        const bool all_day = event->fields.all_day;
        // something that runs past midnight belongs to the evening it started, unless it is very long
        const bool spans = all_day || event->fields.end - event->fields.start >= DAY_SECONDS;
        const int days = spans && event->last > event->first ? event->last - event->first + 1 : 1;
        for (int day = 0; day < days && day < LONGEST_DAYS; day++) {
            if (!add_occurrence(calendar, (Occurrence){ .day = event->first + day, .event = i, .timed = !all_day && day == 0 })) {
                return false;
            }
        }
    }
    if (calendar->count > 0) {
        qsort(calendar->occurrences, calendar->count, sizeof(*calendar->occurrences), compare_occurrences);
    }
    return true;
}

static bool read_number(sqlite3 *db, const char *sql, int *number)
{
    sqlite3_stmt *row = nullptr;
    const bool ok = sqlite3_prepare_v2(db, sql, -1, &row, nullptr) == SQLITE_OK && sqlite3_step(row) == SQLITE_ROW;
    if (ok) {
        *number = sqlite3_column_int(row, 0);
    }
    sqlite3_finalize(row);
    return ok;
}

static bool read_all(sqlite3 *db, Calendar *calendar)
{
    // An event that is in several calendars shows once, as a copy that can be edited if there is one.
    // Changes that Google hasn't accepted can always be edited, or there would be no way to take them back.
    // A change to a whole series shows on every occurrence, apart from any part that has since been changed on its own.
    static const char SQL[] =
        "SELECT * FROM ("
        " SELECT e.id,"
        "  CASE WHEN s.title IS NULL OR (pending AND e.title IS NOT e.google_title) THEN e.title ELSE s.title END,"
        "  CASE WHEN s.place IS NULL OR (pending AND e.place IS NOT e.google_place) THEN e.place ELSE s.place END,"
        "  all_day, e.start, e.end, series, pending OR s.id IS NOT NULL, e.calendar, ifnull(name, ''), colour,"
        "  ifnull(writable, 1) OR pending OR s.id IS NOT NULL AS editable,"
        "  CASE WHEN all_day OR (pending AND (e.start IS NOT e.google_start OR e.end IS NOT e.google_end)) THEN NULL ELSE s.start END,"
        "  s.end, row_number() OVER ("
        "   PARTITION BY ifnull(uid, e.calendar || ' ' || e.id), all_day, e.start"
        "   ORDER BY ifnull(writable, 1) OR pending OR s.id IS NOT NULL DESC, e.calendar = '" CALENDAR_MAIN "' DESC, e.calendar, e.id) AS copy"
        " FROM events e LEFT JOIN calendars c ON c.id = e.calendar"
        " LEFT JOIN series s ON s.calendar = e.calendar AND s.id = e.series WHERE NOT deleted"
        ") WHERE copy = 1";
    sqlite3_stmt *row = nullptr;
    int step = SQLITE_ERROR;
    if (sqlite3_prepare_v2(db, SQL, -1, &row, nullptr) == SQLITE_OK) {
        while ((step = sqlite3_step(row)) == SQLITE_ROW) {
            if (!add_event(calendar, row)) {
                break;
            }
        }
    }
    sqlite3_finalize(row);

    int fetched = 0;
    const bool ok = step == SQLITE_DONE && list_occurrences(calendar)
        && read_number(db, "SELECT (SELECT count(*) FROM events WHERE pending) + (SELECT count(*) FROM series)", &calendar->waiting)
        && read_number(db, "SELECT count(*) FROM calendars WHERE shown", &calendar->shown)
        && read_number(db, "SELECT count(*) FROM calendars WHERE token IS NOT NULL", &fetched);
    calendar->fetched = fetched > 0;
    return ok;
}

void calendar_load(Calendar *calendar)
{
    char path[PATH_MAX];
    struct stat info;
    if (!database_path(path, sizeof(path)) || stat(path, &info) == -1) {
        calendar->store = CALENDAR_STORE_MISSING;
        return;
    }

    sqlite3 *db = open_database();
    Calendar fresh = { .store = CALENDAR_STORE_OK };
    if (db != nullptr && read_all(db, &fresh)) {
        free_events(calendar);
        *calendar = fresh;
    } else {
        free_events(&fresh);
        calendar->store = CALENDAR_STORE_UNREADABLE;
    }
    sqlite3_close(db);
}

// ---- Writing ----

static int64_t now_in_ms()
{
    struct timespec now;
    clock_gettime(CLOCK_REALTIME, &now);
    return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static void make_id(char *id)
{
    uint8_t bytes[(CALENDAR_ID_BYTES - 1) / 2];
    arc4random_buf(bytes, sizeof(bytes));
    for (size_t i = 0; i < sizeof(bytes); i++) {
        snprintf(id + 2 * i, 3, "%02x", bytes[i]);
    }
}

// Runs SQL that uses ?1 id, ?2 calendar, ?3 now, and if there are fields ?4 title, ?5 place, ?6 all_day,
// ?7 start, ?8 end.
// Returns how many rows it changed, or -1 if it failed.
static int run(sqlite3 *db, const char *sql, const char *calendar, const char *id, const EventFields *fields)
{
    sqlite3_stmt *change = nullptr;
    int rows = -1;
    if (sqlite3_prepare_v2(db, sql, -1, &change, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(change, 1, id, -1, SQLITE_STATIC);
        sqlite3_bind_text(change, 2, calendar, -1, SQLITE_STATIC);
        sqlite3_bind_int64(change, 3, now_in_ms());
        if (fields != nullptr) {
            sqlite3_bind_text(change, 4, fields->title, -1, SQLITE_STATIC);
            sqlite3_bind_text(change, 5, fields->place, -1, SQLITE_STATIC);
            sqlite3_bind_int(change, 6, fields->all_day);
            sqlite3_bind_int64(change, 7, fields->start);
            sqlite3_bind_int64(change, 8, fields->end);
        }
        if (sqlite3_step(change) == SQLITE_DONE) {
            rows = sqlite3_changes(db);
        }
    }
    sqlite3_finalize(change);
    return rows;
}

static bool insert(sqlite3 *db, const char *calendar, const EventFields *fields, char *id)
{
    make_id(id);
    return run(db, "INSERT INTO events (id, calendar, edited, title, place, all_day, start, end, pending)"
                   " VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, 1)", calendar, id, fields) == 1;
}

bool calendar_add(const EventFields *fields, char *id)
{
    sqlite3 *db = open_database();
    const bool ok = db != nullptr && insert(db, CALENDAR_MAIN, fields, id);
    sqlite3_close(db);
    return ok;
}

static bool same_time(const EventFields *a, const EventFields *b)
{
    return a->all_day == b->all_day && a->start == b->start && a->end == b->end;
}

// Finds which row an event is in now. When the time of a whole series changes, all of its occurrences get new ids,
// which a sync may have brought in since the event was loaded. start receives when it is according to Google.
static bool find_row(sqlite3 *db, const CalendarEvent *event, char *id, const int id_space, int64_t *start)
{
    static const char SQL[] =
        "SELECT id, ifnull(google_start, start) FROM events WHERE calendar = ?1"
        " AND (id = ?2 OR (series = ?3 AND NOT all_day AND start >= ?4 AND start < ?5)) ORDER BY id = ?2 DESC LIMIT 1";
    sqlite3_stmt *row = nullptr;
    bool found = false;
    if (sqlite3_prepare_v2(db, SQL, -1, &row, nullptr) == SQLITE_OK) {
        sqlite3_bind_text(row, 1, event->calendar, -1, SQLITE_STATIC);
        sqlite3_bind_text(row, 2, event->id, -1, SQLITE_STATIC);
        sqlite3_bind_text(row, 3, event->series, -1, SQLITE_STATIC);
        sqlite3_bind_int64(row, 4, day_at(event->first, 0));
        sqlite3_bind_int64(row, 5, day_at(event->first + 1, 0));
        found = sqlite3_step(row) == SQLITE_ROW;
        if (found) {
            snprintf(id, id_space, "%s", (const char *)sqlite3_column_text(row, 0));
            *start = sqlite3_column_int64(row, 1);
        }
    }
    sqlite3_finalize(row);
    return found;
}

// Returns a database where nobody else can write until commit(), or nullptr.
static sqlite3 *begin()
{
    sqlite3 *db = open_database();
    if (db != nullptr && sqlite3_exec(db, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr) != SQLITE_OK) {
        sqlite3_close(db);
        return nullptr;
    }
    return db;
}

// Closes it too. Changes are undone if ok is false.
static bool commit(sqlite3 *db, const bool ok)
{
    const bool done = ok && sqlite3_exec(db, "COMMIT", nullptr, nullptr, nullptr) == SQLITE_OK;
    sqlite3_close(db);
    return done;
}

bool calendar_change(const CalendarEvent *event, const EventFields *fields, char *id, const int id_space)
{
    sqlite3 *db = begin();
    if (db == nullptr) {
        return false;
    }
    int64_t start;
    if (!find_row(db, event, id, id_space, &start)) {
        snprintf(id, id_space, "%s", event->id);
    }
    // A sync may have brought in something newer since the event was loaded, so only write what differs from that.
    const EventFields *old = &event->fields;
    char sql[256];
    snprintf(sql, sizeof(sql), "UPDATE events SET %s%s%spending = 1, edited = ?3 WHERE calendar = ?2 AND id = ?1 AND NOT deleted",
             strcmp(fields->title, old->title) != 0 ? "title = ?4, " : "",
             strcmp(fields->place, old->place) != 0 ? "place = ?5, " : "",
             same_time(fields, old) ? "" : "all_day = ?6, start = ?7, end = ?8, ");
    const int rows = run(db, sql, event->calendar, id, fields);
    return commit(db, rows > 0 || (rows == 0 && insert(db, event->calendar, fields, id)));
}

bool calendar_change_series(const CalendarEvent *event, const EventFields *fields)
{
    const bool title = strcmp(fields->title, event->fields.title) != 0, place = strcmp(fields->place, event->fields.place) != 0;
    const bool time = !same_time(fields, &event->fields);
    if (!title && !place && !time) {
        return true;
    }
    sqlite3 *db = begin();
    if (db == nullptr) {
        return false;
    }
    char id[CALENDAR_ANY_ID_BYTES];
    int64_t google_start;
    if (!find_row(db, event, id, sizeof(id), &google_start)) {
        return commit(db, false);
    }

    // The new time goes on the day that Google has this occurrence, so that the two can be compared
    EventFields new = *fields;
    if (time) {
        Day day;
        int minute;
        to_local(google_start, &day, &minute);
        set_times(day, fields->start, fields->end, &new.start, &new.end);
    }
    char sql[1024];
    snprintf(sql, sizeof(sql),
             "INSERT INTO series (calendar, id, edited%s%s%s) SELECT calendar, series, ?3%s%s%s FROM events WHERE calendar = ?2 AND id = ?1"
             " ON CONFLICT (calendar, id) DO UPDATE SET edited = excluded.edited%s%s%s",
             title ? ", title, google_title" : "", place ? ", place, google_place" : "",
             time ? ", start, end, google_start, google_end" : "",
             title ? ", ?4, google_title" : "", place ? ", ?5, google_place" : "",
             time ? ", ?7, ?8, ifnull(google_start, start), ifnull(google_end, end)" : "",
             title ? ", title = excluded.title, google_title = excluded.google_title" : "",
             place ? ", place = excluded.place, google_place = excluded.google_place" : "",
             time ? ", start = excluded.start, end = excluded.end, google_start = excluded.google_start, google_end = excluded.google_end" : "");
    bool ok = run(db, sql, event->calendar, id, &new) == 1;

    // This replaces any change to the same thing that is waiting on just one of them
    snprintf(sql, sizeof(sql), "UPDATE events SET edited = edited%s%s%s WHERE calendar = ?2 AND pending"
                               " AND series = (SELECT series FROM events WHERE calendar = ?2 AND id = ?1)",
             title ? ", title = ifnull(google_title, title)" : "", place ? ", place = ifnull(google_place, place)" : "",
             time ? ", all_day = ifnull(google_all_day, all_day), start = ifnull(google_start, start), end = ifnull(google_end, end)" : "");
    ok = ok && run(db, sql, event->calendar, id, &new) >= 0;
    return commit(db, ok);
}

bool calendar_delete(const CalendarEvent *event)
{
    sqlite3 *db = begin();
    if (db == nullptr) {
        return false;
    }
    char id[CALENDAR_ANY_ID_BYTES];
    int64_t start;
    return commit(db, !find_row(db, event, id, sizeof(id), &start) // it has gone already
        || run(db, "UPDATE events SET deleted = 1, pending = 1, edited = ?3 WHERE calendar = ?2 AND id = ?1", event->calendar, id, nullptr) >= 0);
}
