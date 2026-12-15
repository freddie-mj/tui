#include "calendar_sync.h"

#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#define EVERY_MS (5 * 60 * 1000)

extern char **environ;

static bool spawn(CalendarSync *sync, const int output)
{
    posix_spawn_file_actions_t files;
    if (posix_spawn_file_actions_init(&files) != 0) {
        return false;
    }
    posix_spawnattr_t attributes;
    if (posix_spawnattr_init(&attributes) != 0) {
        posix_spawn_file_actions_destroy(&files);
        return false;
    }

    // It must not read our keys or write over the screen. Its own process group keeps it going
    // if the terminal closes.
    char *const arguments[] = { "python3", "-I", CALENDAR_SYNC_SCRIPT, "sync", nullptr };
    const bool ok = posix_spawn_file_actions_addopen(&files, STDIN_FILENO, "/dev/null", O_RDONLY, 0) == 0
        && posix_spawn_file_actions_adddup2(&files, output, STDOUT_FILENO) == 0
        && posix_spawn_file_actions_addopen(&files, STDERR_FILENO, "/dev/null", O_WRONLY, 0) == 0
        && posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETPGROUP) == 0
        && posix_spawnattr_setpgroup(&attributes, 0) == 0
        && posix_spawnp(&sync->pid, arguments[0], &files, &attributes, arguments, environ) == 0;

    posix_spawnattr_destroy(&attributes);
    posix_spawn_file_actions_destroy(&files);
    return ok;
}

void calendar_sync_start(CalendarSync *sync)
{
    const int finished = sync->finished;
    *sync = (CalendarSync){ .state = CALENDAR_FAILED, .finished = finished, .fd = -1 };
    int ends[2];
    if (pipe(ends) == -1) {
        return;
    }
    fcntl(ends[0], F_SETFD, FD_CLOEXEC);
    fcntl(ends[1], F_SETFD, FD_CLOEXEC);
    if (spawn(sync, ends[1])) {
        sync->state = CALENDAR_SYNCING;
        sync->fd = ends[0];
    } else {
        close(ends[0]);
    }
    close(ends[1]); // or we would never see the end of the file
}

static void finish(CalendarSync *sync)
{
    close(sync->fd);
    sync->fd = -1;
    sync->finished++;
    while (waitpid(sync->pid, nullptr, 0) == -1 && errno == EINTR) {
    }

    static const struct { const char *word; CalendarSyncState state; } words[] = {
        { "synced", CALENDAR_SYNCED },
        { "partly", CALENDAR_PARTLY },
        { "offline", CALENDAR_OFFLINE },
        { "signin", CALENDAR_SIGN_IN },
    };
    sync->state = CALENDAR_FAILED;
    sync->line[sync->held] = '\0';
    char word[16];
    long long when;
    int waiting; // the app counts these itself, as they change between syncs
    if (sscanf(sync->line, "%15s %lld %d", word, &when, &waiting) != 3) {
        return;
    }
    sync->synced = (time_t)when;
    for (size_t i = 0; i < sizeof(words) / sizeof(words[0]); i++) {
        if (strcmp(word, words[i].word) == 0) {
            sync->state = words[i].state;
        }
    }
}

void calendar_sync_read(CalendarSync *sync)
{
    char bytes[sizeof(sync->line)];
    const ssize_t count = read(sync->fd, bytes, sizeof(bytes));
    if (count == -1 && errno == EINTR) {
        return;
    }
    if (count <= 0) {
        finish(sync);
        return;
    }
    const int space = (int)sizeof(sync->line) - 1 - sync->held;
    const int kept = count < space ? (int)count : space;
    memcpy(sync->line + sync->held, bytes, kept);
    sync->held += kept;
}

void calendar_sync_again(CalendarSync *sync)
{
    if (sync->fd == -1) {
        calendar_sync_start(sync);
    } else {
        sync->again = true;
    }
}

void calendar_sync_update(CalendarSync *sync, const int64_t now_ms)
{
    if (sync->fd != -1) {
        return;
    }
    if (sync->idle_ms == 0) {
        sync->idle_ms = now_ms;
    }
    if (sync->again || now_ms - sync->idle_ms >= EVERY_MS) {
        calendar_sync_start(sync);
    }
}

void calendar_sync_free(CalendarSync *sync)
{
    if (sync->again) {
        if (sync->fd != -1) {
            close(sync->fd);
        }
        calendar_sync_start(sync); // it waits its turn by itself
    }
    if (sync->fd != -1) {
        close(sync->fd);
        sync->fd = -1;
    }
}
