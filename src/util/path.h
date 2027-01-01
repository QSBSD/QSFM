#ifndef FM_PATH_H
#define FM_PATH_H

#include <stdbool.h>
#include <stddef.h>

/* "." or ".." */
static inline bool is_dot(const char *n)
{
    return n[0] == '.' && (!n[1] || (n[1] == '.' && !n[2]));
}

int path_join(char *out, size_t n, const char *dir, const char *name);
const char *path_base(const char *p);
void path_parent(const char *p, char *out, size_t n);
/* "~" and "~/x" -> $HOME; anything else (also "~user") is copied as is */
void path_expand(const char *s, char *out, size_t n);
#endif
