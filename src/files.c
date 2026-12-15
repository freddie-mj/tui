#include "files.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

bool file_path(const char *variable, const char *fallback, const char *name, char *out, const int space)
{
    const char *base = getenv(variable);
    const char *home = getenv("HOME");
    int len;
    if (base != nullptr && base[0] == '/') {
        len = snprintf(out, space, "%s/tui/%s", base, name);
    } else if (home != nullptr && home[0] == '/') {
        len = snprintf(out, space, "%s/%s/tui/%s", home, fallback, name);
    } else {
        return false;
    }
    return len >= 0 && len < space;
}

void file_make_parents(const char *path)
{
    char parent[PATH_MAX];
    if (strlen(path) >= sizeof(parent)) {
        return;
    }
    strcpy(parent, path);
    for (char *slash = strchr(parent + 1, '/'); slash != nullptr; slash = strchr(slash + 1, '/')) {
        *slash = '\0';
        mkdir(parent, 0700);
        *slash = '/';
    }
}
