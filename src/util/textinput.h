#ifndef FM_TEXTINPUT_H
#define FM_TEXTINPUT_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    char buf[1024];
    int len, cur, first;
    int sel; /* other end of the selection (byte offset); equal to cur: nothing selected */
} TI;

void ti_set(TI *t, const char *s);
int ti_key(TI *t, uint32_t ks, uint32_t cp, bool shift);
int ti_cur_index(const TI *t);
int ti_index_to_byte(const TI *t, int idx);
void ti_select_all(TI *t);
bool ti_sel_range(const TI *t, int *a, int *b); /* false: nothing selected */
void ti_delete_sel(TI *t);
void ti_paste(TI *t, const char *s, int n); /* replaces the selection; control characters are skipped */
#endif
