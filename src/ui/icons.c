#include "ui/icons.h"
#include "app.h"
#include "ui/gfx.h"
#include "config.h"
#include "ui/theme.h"
#include "svg/svgrender.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SVG_HEAD "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"24\" height=\"24\" viewBox=\"0 0 24 24\">"

/* '@' is replaced with the icon colour */
#define SVG_UP \
    SVG_HEAD "<path d=\"M12 3l8 9h-5v9H9v-9H4z\" fill=\"@\"/></svg>"
#define SVG_DRIVE \
    SVG_HEAD "<rect x=\"2.9\" y=\"8.9\" width=\"18.2\" height=\"8.2\" rx=\"2\" fill=\"none\" stroke=\"@\" stroke-width=\"1.8\"/>" \
    "<rect x=\"5.5\" y=\"11.5\" width=\"7\" height=\"3\" fill=\"@\"/>" \
    "<circle cx=\"18\" cy=\"13\" r=\"1.5\" fill=\"@\"/></svg>"

static const char *svg_src[IC_COUNT] = {
    SVG_HEAD "<path d=\"M2 5h7l2 2h11v3H2z\" fill=\"@\"/><path d=\"M2 11h20v9H2z\" fill=\"@\"/></svg>",
    SVG_HEAD "<path d=\"M5 2h9l5 5v15H5z\" fill=\"none\" stroke=\"@\" stroke-width=\"1.6\"/>"
             "<path d=\"M14 2v5h5\" fill=\"none\" stroke=\"@\" stroke-width=\"1.6\"/></svg>",
    SVG_UP,
    SVG_UP,
    SVG_HEAD "<path d=\"M12 3l10 9h-3v9h-5v-6h-4v6H5v-9H2z\" fill=\"@\"/></svg>",
    SVG_HEAD "<rect x=\"2.9\" y=\"4.9\" width=\"18.2\" height=\"11.2\" rx=\"1\" fill=\"none\" stroke=\"@\" stroke-width=\"1.8\"/>"
             "<rect x=\"9\" y=\"18\" width=\"6\" height=\"2\" fill=\"@\"/>"
             "<rect x=\"6\" y=\"20\" width=\"12\" height=\"1.5\" fill=\"@\"/></svg>",
    SVG_DRIVE,
    SVG_DRIVE,
    SVG_HEAD "<path d=\"M9 3h6v8h4l-7 7-7-7h4z\" fill=\"@\"/><path d=\"M4 19h16v2H4z\" fill=\"@\"/></svg>",
    SVG_HEAD "<rect x=\"3\" y=\"4\" width=\"18\" height=\"16\" fill=\"none\" stroke=\"@\" stroke-width=\"1.8\"/>"
             "<path d=\"M5 18l5-7 4 5 2-2 3 4z\" fill=\"@\"/></svg>",
    SVG_HEAD "<path d=\"M9 4h11v3h-9v11H9z\" fill=\"@\"/><path d=\"M18 6h2v10h-2z\" fill=\"@\"/>"
             "<circle cx=\"7.5\" cy=\"18\" r=\"3.5\" fill=\"@\"/><circle cx=\"16.5\" cy=\"16\" r=\"3.5\" fill=\"@\"/></svg>",
    SVG_HEAD "<rect x=\"3\" y=\"5\" width=\"18\" height=\"14\" fill=\"none\" stroke=\"@\" stroke-width=\"1.8\"/>"
             "<path d=\"M10 9l6 3-6 3z\" fill=\"@\"/></svg>",
    SVG_HEAD "<path d=\"M4 5h16v2H4z\" fill=\"@\"/><path d=\"M9 2h6v2H9z\" fill=\"@\"/>"
             "<path d=\"M6 8h12l-1 14H7z\" fill=\"@\"/></svg>",
    SVG_HEAD "<path d=\"M6 3h12v19l-6-5-6 5z\" fill=\"@\"/></svg>",
};

/* colour: 0 = normal, 1 = dim, 2 = on selection */
static const int svg_col[IC_COUNT] = {0, 0, 0, 1, 0, 0, 0, 1};
static SvgBitmap icons[IC_COUNT];
static SvgBitmap icons_sel[IC_COUNT];

static void render(const char *tpl, int size, uint32_t col, SvgBitmap *out)
{
    char c[8], *svg = malloc(strlen(tpl) * 8 + 1), *o = svg;
    if (!svg)
        return;
    snprintf(c, sizeof c, "#%06x", (unsigned)(col & 0xffffff));
    for (; *tpl; tpl++) {
        if (*tpl == '@') {
            memcpy(o, c, 7);
            o += 7;
        } else {
            *o++ = *tpl;
        }
    }
    *o = 0;
    svg_render(svg, size, out);
    free(svg);
}

void icons_init(void)
{
    for (int i = 0; i < IC_COUNT; i++) {
        int px = (i == IC_FOLDER || i == IC_FILE) ? met.icon_big : (i == IC_UP || i == IC_UP_OFF) ? met.icon_up : met.icon;
        render(svg_src[i], px, svg_col[i] ? cfg.c_icon_dim : cfg.c_icon, &icons[i]);
        render(svg_src[i], px, cfg.c_selection_text, &icons_sel[i]);
    }
}

void icon_draw(int id, int x, int y, uint32_t bg, bool on_sel)
{
    SvgBitmap *b = on_sel ? &icons_sel[id] : &icons[id];
    if (!b->rgba)
        return;
    uint32_t *pix = gfx_pixels((size_t)b->w * (size_t)b->h);
    if (!pix)
        return;
    unsigned br = (bg >> 16) & 255, bgc = (bg >> 8) & 255, bb = bg & 255;
    for (size_t i = 0; i < (size_t)b->w * (size_t)b->h; i++) {
        const uint8_t *p = b->rgba + i * 4;
        unsigned a = p[3];
        unsigned r = (p[0] * a + br * (255 - a)) / 255;
        unsigned gg = (p[1] * a + bgc * (255 - a)) / 255;
        unsigned bl = (p[2] * a + bb * (255 - a)) / 255;
        pix[i] = (r << 16) | (gg << 8) | bl;
    }
    gfx_put(x, y, b->w, b->h, pix);
}
