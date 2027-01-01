#ifndef FM_DND_H
#define FM_DND_H

#include <stdbool.h>
#include <xcb/xcb.h>

/* drag and drop of files (XDND 5), between QSFM windows and with other programs */
void dnd_init(void);
void dnd_begin(void); /* drags the selected entries */
bool dnd_active(void);
void dnd_motion(int root_x, int root_y, unsigned state, xcb_timestamp_t time);
void dnd_release(xcb_timestamp_t time);
void dnd_abort(void);
bool dnd_client_message(xcb_client_message_event_t *e);
bool dnd_selection_notify(xcb_selection_notify_event_t *e);
void dnd_send_finished(xcb_window_t src, bool ok); /* safe from worker threads */
#endif
