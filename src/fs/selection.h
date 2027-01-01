#ifndef FM_SELECTION_H
#define FM_SELECTION_H

#include <stdbool.h>
#include <stddef.h>

char **paths_selected(int *cnt);
void paths_free(char **p, int n);
/* appends a copy of s; false: no memory, the list is unchanged */
bool paths_push(char ***v, int *n, const char *s);
/* copy of the list, *cnt entries; NULL: no memory */
char **paths_dup(char *const *src, int n, int *cnt);
int sel_count(void);
bool selected_is_dir(void); /* exactly one entry selected and it is a folder */
void clear_sel(void);
/* full path of the first selected folder; false: none */
bool selected_dir(char *out, size_t n);
#endif
