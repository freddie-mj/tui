#ifndef CALENDAR_SYNC_H
#define CALENDAR_SYNC_H

#include <stdint.h>
#include <sys/types.h>
#include <time.h>

typedef enum {
    CALENDAR_SYNCING,
    CALENDAR_SYNCED,
    CALENDAR_PARTLY,  // some calendars couldn't be fetched. Run sync/calendar_sync.py sync to see why
    CALENDAR_OFFLINE,
    CALENDAR_SIGN_IN, // run sync/calendar_sync.py login
    CALENDAR_FAILED,  // run sync/calendar_sync.py sync to see why
} CalendarSyncState;

// Runs sync/calendar_sync.py in the background. It prints one line when it has finished.
typedef struct {
    CalendarSyncState state;
    time_t synced; // when, for CALENDAR_SYNCED and CALENDAR_PARTLY
    int finished;  // how many have, so others can tell when there may be something new
    bool again;    // something changed while it was running
    int64_t idle_ms; // when it was first seen to have stopped, or 0
    int fd;        // wait for this to be readable, or -1 when nothing is running
    pid_t pid;
    char line[64];
    int held; // bytes in line so far
} CalendarSync;

void calendar_sync_start(CalendarSync *sync);

// Call when something has changed. If a sync is running, another follows it.
void calendar_sync_again(CalendarSync *sync);

// Call often. now_ms is a clock that never jumps. Syncs every few minutes, for changes made elsewhere.
void calendar_sync_update(CalendarSync *sync, int64_t now_ms);

// Call when fd is readable.
void calendar_sync_read(CalendarSync *sync);

// Stops listening, after starting any sync that is still due. One that is still running carries on to the end by itself.
void calendar_sync_free(CalendarSync *sync);

#endif //CALENDAR_SYNC_H
