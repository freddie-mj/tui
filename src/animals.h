#ifndef ANIMALS_H
#define ANIMALS_H

#include "theme.h"


typedef struct {
    int pixel_row, col; // its top left
    int size;           // how many cells wide to draw each pixel of it
    bool flipped;       // facing the other way
    bool blinking;
} AnimalPose;

#define WALK_COLS 11
#define WALK_PIXEL_ROWS 6

void stamp_owl(const Screen *scr, Mode mode, AnimalPose pose);
void stamp_cat(const Screen *scr, ThemeId theme, Mode mode, AnimalPose pose);
void stamp_walking_cat(const Screen *scr, ThemeId theme, Mode mode, AnimalPose pose, int step);

#endif //ANIMALS_H
