// Checks how the app reads and changes events that come from several calendars.
// The helper makes the database, so this also checks that the two agree about it.

#include <sqlite3.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "calendar.h"
#include "theme.h"
#include "tui/paint.h"

static int failures = 0;
static char database[1024];

static void expect(const bool ok, const char *what)
{
    if (!ok) {
        printf("FAIL %s\n", what);
        failures++;
    }
}

static void sql(const char *text)
{
    sqlite3 *db = nullptr;
    char *error = nullptr;
    sqlite3_open(database, &db);
    if (sqlite3_exec(db, text, nullptr, nullptr, &error) != SQLITE_OK) {
        printf("FAIL %s\n", error);
        failures++;
        sqlite3_free(error);
    }
    sqlite3_close(db);
}

static int count(const char *query)
{
    sqlite3 *db = nullptr;
    sqlite3_stmt *row = nullptr;
    sqlite3_open(database, &db);
    const bool ok = sqlite3_prepare_v2(db, query, -1, &row, nullptr) == SQLITE_OK && sqlite3_step(row) == SQLITE_ROW;
    const int number = ok ? sqlite3_column_int(row, 0) : -1;
    sqlite3_finalize(row);
    sqlite3_close(db);
    return number;
}

static const CalendarEvent *find(const Calendar *calendar, const char *title)
{
    for (int i = 0; i < calendar->event_count; i++) {
        if (strcmp(calendar->events[i].fields.title, title) == 0) {
            return &calendar->events[i];
        }
    }
    return nullptr;
}

static void test_reading()
{
    sql("INSERT INTO calendars (id, name, colour, writable, shown, token) VALUES"
        " ('primary', 'Me', 0x0088AA, 1, 1, 't'), ('work', 'Work', 0xFF0000, 1, 1, 't'),"
        " ('a-holidays', 'Holidays', NULL, 0, 1, 't'), ('off', 'Off', 1, 1, 0, NULL);"
        "INSERT INTO events (calendar, id, uid, title, all_day, start, end, pending) VALUES"
        " ('primary', '1', 'u1', 'mine', 0, 1000, 2000, 0), ('work', '1', 'u1', 'work copy', 0, 1000, 2000, 0),"
        " ('a-holidays', '2', 'u2', 'their copy', 0, 1000, 2000, 0), ('work', '2b', 'u2', 'my copy', 0, 1000, 2000, 0),"
        " ('work', '3_1', 'u3', 'monday', 0, 3000, 4000, 0), ('work', '3_2', 'u3', 'tuesday', 0, 90000, 91000, 0),"
        " ('a-holidays', '4', 'u4', 'holiday', 1, 400, 401, 0), ('a-holidays', '5', 'u5', 'refused', 1, 401, 402, 1),"
        " ('gone', '6', NULL, 'unsent', 1, 402, 403, 1), ('primary', '7', NULL, 'new', 1, 402, 403, 1);");

    Calendar calendar = {0};
    calendar_load(&calendar);
    expect(calendar.store == CALENDAR_STORE_OK && calendar.fetched, "it loads");
    expect(calendar.shown == 3, "three calendars are shown");
    expect(calendar.event_count == 8, "copies of the same event show once");
    expect(find(&calendar, "mine") != nullptr, "the main calendar's copy comes first");
    expect(find(&calendar, "my copy") != nullptr, "a copy that can be edited comes before one that can't");
    expect(find(&calendar, "monday") != nullptr && find(&calendar, "tuesday") != nullptr, "occurrences of a series all show");

    const CalendarEvent *event = find(&calendar, "holiday");
    expect(event != nullptr && !event->editable && event->colour == NO_COLOUR, "a calendar that can't be written to");
    expect(event != nullptr && strcmp(event->calendar_name, "Holidays") == 0, "its name");
    event = find(&calendar, "my copy");
    expect(event != nullptr && event->editable && event->colour == 0xFF0000, "a calendar that can");
    event = find(&calendar, "refused");
    expect(event != nullptr && event->editable, "a change that was refused can be taken back");
    event = find(&calendar, "unsent");
    expect(event != nullptr && event->editable && event->colour == NO_COLOUR, "a change to a calendar that has gone");
    calendar_free(&calendar);
}

static void test_changing()
{
    Calendar calendar = {0};
    calendar_load(&calendar);
    char id[64];
    const EventFields fields = { .title = "changed", .place = "", .start = 1000, .end = 2000 };
    expect(calendar_change(find(&calendar, "mine"), &fields, id, sizeof(id)), "changing saves");
    expect(count("SELECT count(*) FROM events WHERE title = 'changed' AND pending AND edited > 0") == 1, "only one copy changes");
    expect(count("SELECT count(*) FROM events WHERE calendar = 'work' AND title = 'work copy' AND NOT pending") == 1, "the other is left alone");

    expect(calendar_delete(find(&calendar, "my copy")), "deleting saves");
    expect(count("SELECT count(*) FROM events WHERE deleted") == 1, "only one copy is deleted");
    expect(count("SELECT count(*) FROM events WHERE deleted AND calendar = 'work' AND id = '2b'") == 1, "the right one");

    sql("DELETE FROM events WHERE title = 'monday'");
    const EventFields late = { .title = "late edit", .place = "", .start = 3000, .end = 4000 };
    expect(calendar_change(find(&calendar, "monday"), &late, id, sizeof(id)), "changing one that has gone saves it");
    expect(count("SELECT count(*) FROM events WHERE title = 'late edit' AND calendar = 'work' AND etag IS NULL") == 1, "in the same calendar");

    const EventFields fresh = { .title = "fresh", .place = "", .all_day = true, .start = 500, .end = 501 };
    expect(calendar_add(&fresh, id), "adding saves");
    expect(count("SELECT count(*) FROM events WHERE title = 'fresh' AND calendar = 'primary' AND pending") == 1, "in the main calendar");
    calendar_free(&calendar);
}

static void test_changing_after_a_sync()
{
    sql("INSERT INTO events (calendar, id, title, place, all_day, start, end) VALUES ('primary', 's', 'before', 'here', 0, 5000, 6000)");
    Calendar calendar = {0};
    calendar_load(&calendar);
    const CalendarEvent *event = find(&calendar, "before");
    char id[64];

    // a sync finishes while the form is open
    sql("UPDATE events SET title = 'renamed' WHERE id = 's'");
    EventFields fields = event->fields;
    fields.start = 7000;
    fields.end = 8000;
    expect(calendar_change(event, &fields, id, sizeof(id)), "changing the time saves");
    expect(count("SELECT count(*) FROM events WHERE id = 's' AND title = 'renamed' AND start = 7000 AND end = 8000 AND pending") == 1,
           "and keeps a title that arrived in the meantime");

    sql("UPDATE events SET start = 9000, end = 9500 WHERE id = 's'");
    fields = event->fields;
    fields.title = "mine";
    expect(calendar_change(event, &fields, id, sizeof(id)), "changing the title saves");
    expect(count("SELECT count(*) FROM events WHERE id = 's' AND title = 'mine' AND place = 'here' AND start = 9000") == 1,
           "and keeps a time that arrived in the meantime");
    calendar_free(&calendar);
}

// 10:00 on Tuesdays in London. The clocks go forward before the third, so these are 10:00, 10:00 and 09:00 in UTC.
#define TUESDAY_1 1805191200
#define TUESDAY_2 1805796000
#define TUESDAY_3 1806397200
#define HOUR 3600

static void start_series()
{
    char text[2048];
    snprintf(text, sizeof(text), "DELETE FROM events; DELETE FROM series;"
        "INSERT INTO events (calendar, id, uid, title, place, all_day, start, end, series, etag) VALUES"
        " ('primary', 's_20270316T100000Z', 'u', 'one', 'x', 0, %d, %d, 's', 'e'),"
        " ('primary', 's_20270323T100000Z', 'u', 'two', 'x', 0, %d, %d, 's', 'e'),"
        " ('primary', 's_20270330T090000Z', 'u', 'three', 'x', 0, %d, %d, 's', 'e'),"
        " ('work', 's_20270323T100000Z', 'w', 'other', 'x', 0, %d, %d, 's', 'e');"
        "UPDATE events SET google_title = title, google_place = place, google_all_day = 0, google_start = start, google_end = end",
        TUESDAY_1, TUESDAY_1 + HOUR, TUESDAY_2, TUESDAY_2 + HOUR, TUESDAY_3, TUESDAY_3 + HOUR, TUESDAY_2, TUESDAY_2 + HOUR);
    sql(text);
}

static const CalendarEvent *find_id(const Calendar *calendar, const char *id)
{
    for (int i = 0; i < calendar->event_count; i++) {
        if (strcmp(calendar->events[i].id, id) == 0 && strcmp(calendar->events[i].calendar, "primary") == 0) {
            return &calendar->events[i];
        }
    }
    return nullptr;
}

static bool is_at(const Calendar *calendar, const char *id, const int minute, const int end_minute)
{
    const CalendarEvent *event = find_id(calendar, id);
    return event != nullptr && event->minute == minute && event->end_minute == end_minute;
}

static void test_series()
{
    start_series();
    Calendar calendar = {0};
    calendar_load(&calendar);
    expect(calendar.event_count == 4, "the series loads");

    // a change waiting on one of them, to what will change and to what won't
    const CalendarEvent *event = find(&calendar, "two");
    EventFields fields = event->fields;
    fields.title = "own title";
    fields.place = "own place";
    char id[64];
    expect(calendar_change(event, &fields, id, sizeof(id)), "changing one saves");

    event = find(&calendar, "three");
    fields = event->fields;
    fields.title = "all";
    fields.start = event->fields.start + 4 * HOUR;
    fields.end = fields.start + HOUR + HOUR / 2;
    expect(calendar_change_series(event, &fields), "changing all of them saves");
    expect(count("SELECT count(*) FROM series WHERE id = 's' AND calendar = 'primary' AND place IS NULL AND google_title = 'three'") == 1, "only what changed");

    calendar_load(&calendar);
    expect(calendar.waiting == 2, "both are waiting");
    expect(is_at(&calendar, "s_20270316T100000Z", 14 * 60, 15 * 60 + 30), "the new time shows on the first");
    expect(is_at(&calendar, "s_20270323T100000Z", 14 * 60, 15 * 60 + 30), "and on one with another change waiting");
    expect(is_at(&calendar, "s_20270330T090000Z", 14 * 60, 15 * 60 + 30), "and after the clocks change");
    event = find_id(&calendar, "s_20270316T100000Z");
    expect(strcmp(event->fields.title, "all") == 0 && event->waiting, "the new title shows too");
    event = find_id(&calendar, "s_20270323T100000Z");
    expect(strcmp(event->fields.title, "all") == 0 && strcmp(event->fields.place, "own place") == 0, "it replaces a title of its own, but not a place");
    event = find(&calendar, "other");
    expect(event != nullptr && event->minute == 10 * 60 && !event->waiting, "the same series in another calendar is left alone");

    // then one of them again
    event = find_id(&calendar, "s_20270323T100000Z");
    fields = event->fields;
    fields.start -= HOUR;
    expect(calendar_change(event, &fields, id, sizeof(id)), "changing one afterwards saves");
    calendar_load(&calendar);
    expect(is_at(&calendar, "s_20270323T100000Z", 13 * 60, 15 * 60 + 30), "and shows");
    expect(is_at(&calendar, "s_20270316T100000Z", 14 * 60, 15 * 60 + 30), "only on that one");

    // and all of them, starting from another
    event = find_id(&calendar, "s_20270316T100000Z");
    fields = event->fields;
    fields.start += 2 * HOUR;
    fields.end = fields.start + HOUR;
    expect(calendar_change_series(event, &fields), "changing them all again saves");
    char query[256];
    snprintf(query, sizeof(query), "SELECT count(*) FROM series WHERE title = 'all' AND start = %d AND google_start = %d", TUESDAY_1 + 6 * HOUR, TUESDAY_1);
    expect(count(query) == 1, "along with what was waiting");
    calendar_load(&calendar);
    expect(is_at(&calendar, "s_20270323T100000Z", 16 * 60, 17 * 60), "and replaces the time of the one that had its own");
    calendar_free(&calendar);
}

static void test_series_renamed_by_a_sync()
{
    start_series();
    Calendar calendar = {0};
    calendar_load(&calendar);
    sql("UPDATE events SET id = 's_20270316T140000Z', start = start + 14400, end = end + 14400 WHERE title = 'one';"
        "UPDATE events SET id = 's_20270323T140000Z', start = start + 14400, end = end + 14400 WHERE title = 'two' AND calendar = 'primary'");
    const CalendarEvent *event = find(&calendar, "one");
    EventFields fields = event->fields;
    fields.title = "mine";
    char id[64];
    expect(calendar_change(event, &fields, id, sizeof(id)) && strcmp(id, "s_20270316T140000Z") == 0, "one with a new id is found");
    expect(count("SELECT count(*) FROM events") == 4, "rather than added again");
    expect(calendar_delete(find(&calendar, "two")), "deleting one with a new id saves");
    expect(count("SELECT count(*) FROM events WHERE deleted AND id = 's_20270323T140000Z'") == 1, "and deletes it");
    calendar_free(&calendar);
}

static void test_colours()
{
    for (int i = 0; i < THEME_COUNT * MODE_COUNT; i++) {
        const Palette *colours = &theme_get(i / MODE_COUNT)->colours[i % MODE_COUNT];
        const uint32_t backgrounds[] = { colours->panel, colours->raised, colours->select };
        for (int j = 0; j < 3; j++) {
            bool ok = true;
            for (uint32_t colour = 0; colour <= 0xFFFFFF; colour += 0x0F0F1) {
                ok = ok && colour_contrast(visible_colour(colour, colours->text, backgrounds[j]), backgrounds[j]) >= 3;
            }
            expect(ok, "every colour can be seen");
        }
    }
    expect(visible_colour(0xFFFFFF, 0x888888, 0x000000) == 0xFFFFFF, "a colour that is clear enough is left alone");
}

int main()
{
    char folder[] = "/tmp/calendar_test.XXXXXX", command[2048];
    if (mkdtemp(folder) == nullptr) {
        perror("Could not make a folder");
        return 1;
    }
    setenv("XDG_DATA_HOME", folder, 1);
    setenv("TZ", "Europe/London", 1);
    snprintf(database, sizeof(database), "%s/tui/calendar.db", folder);

    // with nobody signed in, this only makes the database
    snprintf(command, sizeof(command), "python3 -I '%s' sync 2>/dev/null", CALENDAR_SYNC_SCRIPT);
    expect(system(command) == 0, "the helper runs");
    test_reading();
    test_changing();
    test_changing_after_a_sync();
    test_series();
    test_series_renamed_by_a_sync();
    test_colours();

    snprintf(command, sizeof(command), "rm -r '%s'", folder);
    system(command);
    printf("%s\n", failures == 0 ? "ok" : "failed");
    return failures != 0;
}
