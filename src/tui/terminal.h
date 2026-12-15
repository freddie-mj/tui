#ifndef TERMINAL_H
#define TERMINAL_H

int terminal_start();
void terminal_stop();

// Returns 0, or -1 with the reason in errno. Some terminals report 0 by 0 just after launch.
int terminal_size(int *rows, int *cols);

#endif //TERMINAL_H
