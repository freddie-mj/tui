#ifndef FILES_H
#define FILES_H

// Where this app keeps a file. variable is the environment variable naming the base directory,
// and fallback is what to use under the home directory when that isn't set.
// Returns false if there is nowhere to put it or the path doesn't fit.
bool file_path(const char *variable, const char *fallback, const char *name, char *out, int space);

// Makes any missing directories above path. If that fails, so will opening the file.
void file_make_parents(const char *path);

#endif //FILES_H
