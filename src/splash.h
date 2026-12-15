#ifndef SPLASH_H
#define SPLASH_H

#include "theme.h"

#define SPLASH_MS 4600
#define SPLASH_APP_MS 4300 // from here the app fades in, so paint it first

#define SPLASH_LOGO_PIXEL_ROWS 8
extern const char *const SPLASH_LOGO[SPLASH_LOGO_PIXEL_ROWS]; // half-block pixels, one to a column

Rect splash_logo_area(const Screen *scr);

void splash_paint(const Screen *scr, ThemeId theme, Mode mode, int elapsed_ms);

int splash_timeout(int elapsed_ms);

#endif //SPLASH_H
