#ifndef CALENDAR_H
#define CALENDAR_H

#include "date.h"

static constexpr uint32_t NO_COLOUR = UINT32_MAX;

#define CALENDAR_MAIN "primary" // the calendar that new events go in
#define CALENDAR_ID_BYTES 33 // for the ids made here
#define CALENDAR_ANY_ID_BYTES 1100 // Google's own have at most 1024 characters

// What can be edited. As in the database, start and end are Days if all_day, or else unix seconds,
// and end is the first one after the event.
typedef struct {
    const char *title, *place;
    bool all_day;
    int64_t start, end;
} EventFields;

typedef struct {
    char *calendar, *id; // ids are only unique within a calendar
    char *calendar_name;
    uint32_t colour; // the calendar's own, or NO_COLOUR
    bool editable;
    EventFields fields; // it owns the text
    char *series; // the repeating event that this is one occurrence of, or ""
    bool waiting; // Google doesn't have the latest change yet, to this or to all of its series

    // the same times, in local time
    Day first, last;
    int minute, end_minute; // since midnight on those days, unless all_day
} CalendarEvent;

// One event on one day. Long events have one for each day they cover.
typedef struct {
    Day day;
    int event; // index into events
    bool timed; // starts at a time on this day, rather than lasting all of it
} Occurrence;

typedef enum {
    CALENDAR_STORE_OK,
    CALENDAR_STORE_MISSING, // not made yet. The first sync does that
    CALENDAR_STORE_UNREADABLE,
} CalendarStore;

// The app's copy of calendar.db, which sync/calendar_sync.py creates and describes.
typedef struct {
    CalendarStore store;
    CalendarEvent *events;
    int event_count, event_space;
    Occurrence *occurrences; // in the order they are listed
    int count, space;
    int waiting;  // changes that Google doesn't have yet, deletions included
    int shown;    // how many calendars the events come from
    bool fetched; // Google's events have arrived at least once
} Calendar;

// Reads everything again. If that fails, what was there before stays.
void calendar_load(Calendar *calendar);
void calendar_free(Calendar *calendar);

// These write to the database, ready for the next sync to send. Only pass editable events. Load again to see the change.
// Each returns false if it couldn't be saved. New events go in CALENDAR_MAIN.
bool calendar_add(const EventFields *fields, char *id);
// Writes only what differs from event, so anything else that a sync has brought in since it was loaded stays.
// Adds it under a new id if it has gone in the meantime. id receives the one it ended up with.
bool calendar_change(const CalendarEvent *event, const EventFields *fields, char *id, int id_space);
// Changes every occurrence of a repeating event, again writing only what differs from event. Only the time of
// day can change, not the date or whether it lasts all day.
bool calendar_change_series(const CalendarEvent *event, const EventFields *fields);
bool calendar_delete(const CalendarEvent *event); // just this occurrence, if it repeats

#endif //CALENDAR_H
