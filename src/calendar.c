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
        .repeats = sqlite3_column_int(row, 6) != 0,
        .waiting = sqlite3_column_int(row, 7) != 0,
        .calendar = copy_text(row, 8), .calendar_name = copy_text(row, 9),
        .colour = sqlite3_column_type(row, 10) == SQLITE_NULL ? NO_COLOUR : (uint32_t)sqlite3_column_int(row, 10),
        .editable = sqlite3_column_int(row, 11) != 0,
    };
    work_out_days(event);
    return event->id != nullptr && event->calendar != nullptr && event->calendar_name != nullptr
        && event->fields.title != nullptr && event->fields.place != nullptr;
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
    static const char SQL[] =
        "SELECT * FROM ("
        " SELECT e.id, title, place, all_day, start, end, series IS NOT NULL, pending, calendar, ifnull(name, ''),"
        "  colour, ifnull(writable, 1) OR pending AS editable, row_number() OVER ("
        "   PARTITION BY ifnull(uid, calendar || ' ' || e.id), all_day, start"
        "   ORDER BY ifnull(writable, 1) OR pending DESC, calendar = '" CALENDAR_MAIN "' DESC, calendar, e.id) AS copy"
        " FROM events e LEFT JOIN calendars c ON c.id = calendar WHERE NOT deleted"
        ") WHERE copy = 1 ORDER BY start, title, id, calendar";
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
        && read_number(db, "SELECT count(*) FROM events WHERE pending", &calendar->waiting)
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

bool calendar_change(const CalendarEvent *event, const EventFields *fields, char *id, const int id_space)
{
    sqlite3 *db = open_database();
    if (db == nullptr) {
        return false;
    }
    snprintf(id, id_space, "%s", event->id);
    // A sync may have brought in something newer since the event was loaded, so only write what differs from that.
    const EventFields *old = &event->fields;
    char sql[256];
    snprintf(sql, sizeof(sql), "UPDATE events SET %s%s%spending = 1, edited = ?3 WHERE calendar = ?2 AND id = ?1 AND NOT deleted",
             strcmp(fields->title, old->title) != 0 ? "title = ?4, " : "",
             strcmp(fields->place, old->place) != 0 ? "place = ?5, " : "",
             same_time(fields, old) ? "" : "all_day = ?6, start = ?7, end = ?8, ");
    const int rows = run(db, sql, event->calendar, event->id, fields);
    const bool ok = rows > 0 || (rows == 0 && insert(db, event->calendar, fields, id));
    sqlite3_close(db);
    return ok;
}

bool calendar_delete(const CalendarEvent *event)
{
    sqlite3 *db = open_database();
    const bool ok = db != nullptr
        && run(db, "UPDATE events SET deleted = 1, pending = 1, edited = ?3 WHERE calendar = ?2 AND id = ?1",
               event->calendar, event->id, nullptr) >= 0;
    sqlite3_close(db);
    return ok;
}
