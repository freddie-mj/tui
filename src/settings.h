#ifndef SETTINGS_H
#define SETTINGS_H

#include "theme.h"

typedef struct {
    ThemeId theme;
    Mode mode;
} Settings;

// Kept in $XDG_CONFIG_HOME/tui/theme, or ~/.config/tui/theme.
// Neither reports a failure: without the file you get the defaults, and nothing else depends on it.
Settings settings_load();
void settings_save(const Settings *settings);

#endif //SETTINGS_H
