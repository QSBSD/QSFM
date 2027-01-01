#ifndef FM_CLIPBOARD_H
#define FM_CLIPBOARD_H

#include <xcb/xcb.h>
#include "util/textinput.h"

void clip_copy(void);
void clip_cut(void);
void clip_paste(void);
void clip_copy_text(const char *text);
void clip_request_text(TI *t);
void clip_cut_done(void); /* the cut files are being moved: forget them */
void clip_on_selreq(xcb_selection_request_event_t *r);
void clip_on_selnotify(xcb_selection_notify_event_t *e);
/* reads and deletes a property of the main window; NUL-terminated, free() it */
char *clip_read_prop(xcb_atom_t prop, int *len);
char *uri_list_build(char *const *paths, int n, size_t *len);
char **uri_list_parse(const char *s, int *n); /* local file:// entries only */
#endif
