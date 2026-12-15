#include "settings.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

#include "files.h"

static const char *const MODE_NAMES[MODE_COUNT] = { [MODE_DARK] = "dark", [MODE_LIGHT] = "light" };

// What the themes used to be called, for files saved back then.
static const char *const OLD_NAMES[THEME_COUNT] = { [THEME_AFTERGLOW] = "window", [THEME_EPHEMERIS] = "almanac" };

static bool settings_path(char *out, const int space)
{
    return file_path("XDG_CONFIG_HOME", ".config", "theme", out, space);
}

Settings settings_load()
{
    Settings settings = { .theme = THEME_AFTERGLOW, .mode = MODE_DARK };
    char path[PATH_MAX];
    if (!settings_path(path, sizeof(path))) {
        return settings;
    }
    FILE *file = fopen(path, "r");
    if (file == nullptr) {
        return settings;
    }

    char theme[16] = "", mode[16] = "";
    if (fscanf(file, "%15s %15s", theme, mode) == 2) {
        for (ThemeId id = 0; id < THEME_COUNT; id++) {
            if (strcmp(theme, theme_get(id)->name) == 0 || strcmp(theme, OLD_NAMES[id]) == 0) {
                settings.theme = id;
            }
        }
        for (Mode id = 0; id < MODE_COUNT; id++) {
            if (strcmp(mode, MODE_NAMES[id]) == 0) {
                settings.mode = id;
            }
        }
    }
    fclose(file);
    return settings;
}

void settings_save(const Settings *settings)
{
    char path[PATH_MAX];
    if (!settings_path(path, sizeof(path))) {
        return;
    }
    file_make_parents(path);
    FILE *file = fopen(path, "w");
    if (file == nullptr) {
        return;
    }
    fprintf(file, "%s %s\n", theme_get(settings->theme)->name, MODE_NAMES[settings->mode]);
    fclose(file);
}
