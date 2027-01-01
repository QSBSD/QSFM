CC ?= cc
PKGS = xcb xcb-keysyms xcb-cursor xproto freetype2 fontconfig
CFLAGS ?= -O2
CFLAGS += -std=gnu11 -Wall -Wextra -Wno-format-truncation -MMD -MP -Isrc -Ithird_party $(shell pkg-config --cflags $(PKGS))
LDLIBS = $(shell pkg-config --libs $(PKGS)) -lpthread -lm
SRC = \
	src/app.c \
	src/config.c \
	src/fs/bookmarks.c \
	src/fs/copy.c \
	src/fs/delete.c \
	src/fs/dirsize.c \
	src/fs/launch.c \
	src/fs/listing.c \
	src/fs/mount.c \
	src/fs/opctx.c \
	src/fs/places.c \
	src/fs/selection.c \
	src/fs/trash.c \
	src/main.c \
	src/svg/svgrender.c \
	src/ui/actions.c \
	src/ui/clipboard.c \
	src/ui/dialog.c \
	src/ui/dnd.c \
	src/ui/font.c \
	src/ui/gfx.c \
	src/ui/icons.c \
	src/ui/keyboard.c \
	src/ui/layout.c \
	src/ui/menu.c \
	src/ui/mouse.c \
	src/ui/nav.c \
	src/ui/tabs.c \
	src/ui/theme.c \
	src/ui/ti_view.c \
	src/ui/transfer.c \
	src/ui/ui.c \
	src/ui/view.c \
	src/ui/winprops.c \
	src/util/fmt.c \
	src/util/keysym.c \
	src/util/path.c \
	src/util/textinput.c \
	src/util/uri.c \
	src/util/utf8.c \
	src/x11.c
OBJ = $(SRC:.c=.o)
PREFIX ?= /usr/local

QSFM: $(OBJ)
	$(CC) $(LDFLAGS) -o $@ $(OBJ) $(LDLIBS)

%.o: %.c
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f QSFM $(OBJ) $(OBJ:.o=.d)

install: QSFM
	install -d $(DESTDIR)$(PREFIX)/bin $(DESTDIR)$(PREFIX)/share/applications $(DESTDIR)$(PREFIX)/share/doc/qsfm
	install -m755 QSFM $(DESTDIR)$(PREFIX)/bin/qsfm
	install -m644 packaging/qsfm.desktop $(DESTDIR)$(PREFIX)/share/applications/qsfm.desktop
	install -m644 LICENSE $(DESTDIR)$(PREFIX)/share/doc/qsfm/LICENSE

-include $(OBJ:.o=.d)

.PHONY: clean install
