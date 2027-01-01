#ifndef FM_TRASH_H
#define FM_TRASH_H

#include <stdbool.h>

const char *trash_files_dir(void); /* <trash>/files */
bool in_trash(const char *path);   /* the entry lies inside <trash>/files */
void trash_prepare(void);          /* creates the folders */
void start_trash(char **paths, int n);   /* takes ownership of paths */
void start_restore(char **paths, int n); /* takes ownership of paths */
void trash_forget(const char *path);     /* removes the .trashinfo of a deleted entry */
void trash_purge_info(void);             /* removes all .trashinfo files */
#endif
