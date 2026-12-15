#include "theme.h"

#include "themes/themes.h"

const Theme *theme_get(const ThemeId id)
{
    switch (id) {
        case THEME_EPHEMERIS:
            return &EPHEMERIS_THEME;
        case THEME_AFTERGLOW:
        default:
            return &AFTERGLOW_THEME;
    }
}
