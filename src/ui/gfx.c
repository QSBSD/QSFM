#include "ui/gfx.h"
#include "app.h"
#include "ui/font.h"
#include "util/utf8.h"
#include <stdlib.h>
#include <string.h>

void gfx_setfg(uint32_t c)
{
    xcb_change_gc(g.c, g.gc, XCB_GC_FOREGROUND, &c);
}

void gfx_fill(int x, int y, int w, int h, uint32_t col)
{
    if (w <= 0 || h <= 0)
        return;
    xcb_rectangle_t r = {(int16_t)x, (int16_t)y, (uint16_t)w, (uint16_t)h};
    gfx_setfg(col);
    xcb_poly_fill_rectangle(g.c, g.dr, g.gc, 1, &r);
}

void gfx_frame(int x, int y, int w, int h, uint32_t col)
{
    xcb_rectangle_t r = {(int16_t)x, (int16_t)y, (uint16_t)(w - 1), (uint16_t)(h - 1)};
    gfx_setfg(col);
    xcb_poly_rectangle(g.c, g.dr, g.gc, 1, &r);
}

static int bpp = 32, pad = 32;
static bool lsb, direct;

void gfx_init(void)
{
    const xcb_setup_t *s = xcb_get_setup(g.c);
    for (xcb_format_iterator_t f = xcb_setup_pixmap_formats_iterator(s); f.rem; xcb_format_next(&f))
        if (f.data->depth == g.depth) {
            bpp = f.data->bits_per_pixel;
            pad = f.data->scanline_pad;
        }
    lsb = s->image_byte_order == XCB_IMAGE_ORDER_LSB_FIRST;
    const uint16_t one = 1;
    direct = bpp == 32 && lsb == (*(const uint8_t *)&one == 1);
}

/* grows and never shrinks; NULL: no memory */
static void *grow(void **buf, size_t *cap, size_t need)
{
    if (need > *cap) {
        void *nb = realloc(*buf, need);
        if (!nb)
            return NULL;
        *buf = nb;
        *cap = need;
    }
    return *buf;
}

uint32_t *gfx_pixels(size_t n)
{
    static void *buf;
    static size_t cap;
    return grow(&buf, &cap, n * sizeof(uint32_t));
}

/* pix: w * h pixels, row by row */
void gfx_put(int x, int y, int w, int h, const uint32_t *pix)
{
    static void *conv;
    static size_t conv_cap;
    if (w <= 0 || h <= 0)
        return;
    size_t stride = ((size_t)w * (size_t)bpp + (size_t)pad - 1) / (size_t)pad * ((size_t)pad / 8);
    const uint8_t *data = (const uint8_t *)pix;
    if (!direct) { /* 16 or 24 bits per pixel, or the server has the other byte order */
        uint8_t *buf = grow(&conv, &conv_cap, (size_t)h * stride);
        if (!buf)
            return;
        memset(buf, 0, (size_t)h * stride);
        int nb = bpp / 8;
        for (int j = 0; j < h; j++)
            for (int i = 0; i < w; i++) {
                uint8_t *p = buf + (size_t)j * stride + (size_t)i * (size_t)nb;
                uint32_t v = pix[(size_t)j * (size_t)w + (size_t)i];
                for (int k = 0; k < nb; k++)
                    p[lsb ? k : nb - 1 - k] = (uint8_t)(v >> (8 * k));
            }
        data = buf;
    }
    xcb_put_image(g.c, XCB_IMAGE_FORMAT_Z_PIXMAP, g.dr, g.gc, (uint16_t)w, (uint16_t)h, (int16_t)x, (int16_t)y, 0,
                  g.depth, (uint32_t)(stride * (size_t)h), data);
}

int gfx_u8_to_cp(const char *s, uint32_t *out, int max)
{
    int n = 0, k;
    uint32_t cp;
    while (n < max && (k = u8_decode(s, &cp)) > 0) {
        if (cp > 0x10FFFF || cp < 0x20 || (cp >= 0x7F && cp < 0xA0))
            cp = '?';
        out[n++] = cp;
        s += k;
    }
    return n;
}

/* y is the top of the text box */
void gfx_text(int x, int y, const char *s, uint32_t fg, uint32_t bg, int maxw)
{
    uint32_t buf[1024];
    int n = gfx_u8_to_cp(s, buf, 1024);
    int maxc = maxw / g.cw;
    if (n > maxc) {
        n = maxc;
        if (n >= 3)
            buf[n - 1] = buf[n - 2] = '.';
    }
    font_draw(x, y, buf, n, fg, bg);
}

xcb_window_t gfx_create_win(int x, int y, int w, int h, bool override, uint32_t mask)
{
    uint32_t v[4];
    int i = 0;
    uint32_t m = XCB_CW_BACK_PIXMAP;
    v[i++] = XCB_BACK_PIXMAP_NONE;
    if (override) {
        m |= XCB_CW_OVERRIDE_REDIRECT;
        v[i++] = 1;
    }
    m |= XCB_CW_EVENT_MASK;
    v[i++] = mask;
    if (g.cursor) {
        m |= XCB_CW_CURSOR;
        v[i++] = g.cursor;
    }
    xcb_window_t id = xcb_generate_id(g.c);
    xcb_create_window(g.c, XCB_COPY_FROM_PARENT, id, g.scr->root, (int16_t)x, (int16_t)y, (uint16_t)w, (uint16_t)h, 0,
                      XCB_WINDOW_CLASS_INPUT_OUTPUT, g.scr->root_visual, m, v);
    return id;
}
