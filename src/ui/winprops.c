#include "ui/winprops.h"
#include "app.h"
#include "x11.h"
#include <string.h>
#include <unistd.h>

static void set(xcb_window_t w, xcb_atom_t prop, xcb_atom_t type, int format, uint32_t n, const void *data)
{
    xcb_change_property(g.c, XCB_PROP_MODE_REPLACE, w, prop, type, (uint8_t)format, n, data);
}

void win_set_props(xcb_window_t w, const char *title, bool dialog, int x, int y, int width, int height)
{
    /* WM_NAME stays a plain STRING when the title is ASCII: old tools read nothing else */
    bool ascii = true;
    for (const char *c = title; *c; c++)
        ascii &= !(*c & 0x80);
    set(w, XCB_ATOM_WM_NAME, ascii ? XCB_ATOM_STRING : g.a_utf8, 8, (uint32_t)strlen(title), title);
    set(w, g.a_netwmname, g.a_utf8, 8, (uint32_t)strlen(title), title);
    set(w, XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 8, 10, "QSFM\0QSFM");
    set(w, g.a_protocols, XCB_ATOM_ATOM, 32, 1, &g.a_delete);

    uint32_t pid = (uint32_t)getpid();
    set(w, x11_atom("_NET_WM_PID"), XCB_ATOM_CARDINAL, 32, 1, &pid);
    char host[256] = "";
    if (!gethostname(host, sizeof host - 1))
        set(w, XCB_ATOM_WM_CLIENT_MACHINE, XCB_ATOM_STRING, 8, (uint32_t)strlen(host), host);

    xcb_atom_t type = x11_atom(dialog ? "_NET_WM_WINDOW_TYPE_DIALOG" : "_NET_WM_WINDOW_TYPE_NORMAL");
    set(w, x11_atom("_NET_WM_WINDOW_TYPE"), XCB_ATOM_ATOM, 32, 1, &type);

    /* WM_HINTS: input = True, initial state = normal */
    uint32_t hints[9] = {1 | 2, 1, 1, 0, 0, 0, 0, 0, 0};
    set(w, XCB_ATOM_WM_HINTS, XCB_ATOM_WM_HINTS, 32, 9, hints);

    if (dialog) {
        set(w, XCB_ATOM_WM_TRANSIENT_FOR, XCB_ATOM_WINDOW, 32, 1, &g.win);
        /* WM_NORMAL_HINTS: position, size, fixed min and max size */
        uint32_t sh[18] = {1 | 2 | 16 | 32, (uint32_t)x,     (uint32_t)y,      (uint32_t)width, (uint32_t)height,
                           (uint32_t)width, (uint32_t)height, (uint32_t)width, (uint32_t)height};
        set(w, XCB_ATOM_WM_NORMAL_HINTS, XCB_ATOM_WM_SIZE_HINTS, 32, 18, sh);
    }
}
