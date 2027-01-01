#ifndef FM_GFX_H
#define FM_GFX_H

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>
#include <xcb/xcb.h>

void gfx_setfg(uint32_t c);
void gfx_fill(int x, int y, int w, int h, uint32_t col);
void gfx_frame(int x, int y, int w, int h, uint32_t col);
void gfx_put(int x, int y, int w, int h, const uint32_t *pix);
int gfx_u8_to_cp(const char *s, uint32_t *out, int max);
void gfx_text(int x, int y, const char *s, uint32_t fg, uint32_t bg, int maxw);
xcb_window_t gfx_create_win(int x, int y, int w, int h, bool override, uint32_t mask);
void gfx_init(void); /* needs g.c and g.depth */
/* shared scratch buffer for n pixels, valid until the next call; do not free */
uint32_t *gfx_pixels(size_t n);
#endif
