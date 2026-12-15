#include "header.h"

#include <stdlib.h>

#define TICKS_PER_SECOND (1000 / TICK_LENGTH_MS)

static bool allowed(const Animation *animation, const Mode mode)
{
    return animation->only == ANY_MODE || (animation->only == ONLY_DARK) == (mode == MODE_DARK);
}

static int frame_at(const Header *header, const int index, const int64_t tick)
{
    const Animation *animation = &header->theme->animations[index];
    if (!allowed(animation, header->state.mode)) {
        return AT_REST;
    }
    if (animation->rhythm == ALWAYS) {
        return (int)(tick / animation->ticks);
    }

    int64_t since;
    if (animation->rhythm == REGULAR) {
        since = (tick + animation->gap / 2) % animation->gap; // starting half way, so they don't all begin at once
    } else if (header->starts[index] == -1 || tick < header->starts[index]) {
        return AT_REST;
    } else {
        since = tick - header->starts[index];
    }
    const int64_t frame = since / animation->ticks;
    return frame < animation->frames ? (int)frame : AT_REST;
}

// Somewhere from half to one and a half times the average.
static int64_t random_rest(const Animation *animation)
{
    const int average = animation->gap * TICKS_PER_SECOND - animation->frames * animation->ticks;
    return average / 2 + rand() % (average + 1);
}

static void start_theme(Header *header, const Theme *theme)
{
    header->theme = theme;
    for (int i = 0; i < theme->animation_count; i++) {
        const Animation *animation = &theme->animations[i];
        header->state.plays[i] = (Play){ .frame = AT_REST };
        // the first wait is shorter, so a new theme doesn't look empty
        header->starts[i] = animation->rhythm == RANDOM ? header->tick + random_rest(animation) / 2 : -1;
    }
}

void header_init(Header *header)
{
    *header = (Header){ .entering = true };
}

static void update_plays(Header *header)
{
    for (int i = 0; i < header->theme->animation_count; i++) {
        const Animation *animation = &header->theme->animations[i];
        Play *play = &header->state.plays[i];
        if (animation->rhythm == REGULAR) {
            play->turn = (int)((header->tick + animation->gap / 2) / animation->gap);
        } else if (header->starts[i] != -1 && header->tick >= header->starts[i] + animation->frames * animation->ticks) {
            header->starts[i] = animation->rhythm == RANDOM ? header->tick + random_rest(animation) : -1;
            play->turn++;
        }
        play->frame = frame_at(header, i, header->tick);
    }
}

void header_update(Header *header, const Theme *theme, const Mode mode, const bool visible, const int64_t now_ms, const time_t time)
{
    HeaderState *state = &header->state;
    const struct tm before = state->now;
    const bool first = state->time == 0;
    state->mode = mode;
    state->time = time;
    localtime_r(&time, &state->now);
    const bool new_day = !first && (before.tm_yday != state->now.tm_yday || before.tm_year != state->now.tm_year);

    if (first) {
        header->started_ms = now_ms;
    }
    header->tick = (now_ms - header->started_ms) / TICK_LENGTH_MS;
    header->visible = visible;
    if (theme != header->theme) {
        start_theme(header, theme);
    }
    if (visible && header->entering) {
        header->entering = false;
        header->starts[theme->entrance] = header->tick;
    } else if (visible && new_day && theme->midnight != NO_ANIMATION) {
        header->starts[theme->midnight] = header->tick;
    }
    update_plays(header);
}

int header_timeout(const Header *header, const int64_t now_ms, const int limit)
{
    if (!header->visible) {
        return limit;
    }
    for (int64_t tick = header->tick + 1;; tick++) {
        const int64_t wait = header->started_ms + tick * TICK_LENGTH_MS - now_ms;
        if (wait >= limit) {
            return limit;
        }
        for (int i = 0; i < header->theme->animation_count; i++) {
            if (frame_at(header, i, tick) != header->state.plays[i].frame) {
                return wait > 0 ? (int)wait : 0;
            }
        }
    }
}
