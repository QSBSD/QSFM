#include "config.h"
#include "util/path.h"
#include <ctype.h>
#include <stdarg.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

Config cfg;

static char warns[1024];

void config_warn(const char *fmt, ...)
{
    char m[300];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(m, sizeof m, fmt, ap);
    va_end(ap);
    fprintf(stderr, "QSFM: %s\n", m);
    size_t n = strlen(warns);
    if (n + strlen(m) + 2 < sizeof warns)
        snprintf(warns + n, sizeof warns - n, "%s%s", n ? "\n" : "", m);
}

const char *config_warnings(void)
{
    return warns;
}

typedef enum { T_DOUBLE, T_INT, T_BOOL, T_STR, T_COLOR } OptType;

typedef struct {
    const char *key;
    OptType type;
    void *ptr;
    size_t size;
    double lo, hi;
    const char *doc;
    const char *def; /* NULL: empty or zero */
} Opt;

static const Opt opts[] = {
    {"scale", T_DOUBLE, &cfg.scale, 0, 0.5, 10.0,
     "Масштаб интерфейса: 1.0 = 100%, 1.5 = 150%, 2.0 = 200%. Масштабируются размеры элементов, значки,\n"
     "размер окна и шрифт.", "1.0"},
    {"font", T_STR, cfg.font, sizeof cfg.font, 0, 0,
     "Шрифт: имя для fontconfig (список: fc-list :spacing=mono family style) или путь к файлу .ttf/.otf.\n"
     "Примеры: monospace, JetBrains Mono, JetBrains Mono NL:style=ExtraLight, ~/fonts/Mono.ttf. Шрифт должен\n"
     "быть моноширинным.", "monospace"},
    {"font_size", T_INT, &cfg.font_size, 0, 6, 72, "Размер шрифта в пикселях при scale = 1.0.", "13"},
    {"window_width", T_INT, &cfg.window_width, 0, 300, 10000, "Ширина окна при запуске (до масштабирования).", "900"},
    {"window_height", T_INT, &cfg.window_height, 0, 200, 10000, "Высота окна при запуске (до масштабирования).", "600"},
    {"sidebar_width", T_INT, &cfg.sidebar_width, 0, 100, 1000, "Ширина боковой панели (до масштабирования).", "190"},
    {"icon_size", T_INT, &cfg.icon_size, 0, 16, 256, "Размер значков файлов и папок (до масштабирования).", "48"},
    {"place_icon_size", T_INT, &cfg.place_icon_size, 0, 8, 128,
     "Размер значков в боковой панели «Места» (до масштабирования).", "16"},
    {"up_icon_size", T_INT, &cfg.up_icon_size, 0, 8, 128, "Размер значка кнопки «вверх» (до масштабирования).", "20"},
    {"cell_width", T_INT, &cfg.cell_width, 0, 48, 400, "Ширина ячейки файла в сетке (до масштабирования).", "96"},
    {"show_hidden", T_BOOL, &cfg.show_hidden, 0, 0, 0, "Показывать скрытые файлы при запуске (Ctrl+H переключает).", "false"},
    {"scroll_lines", T_INT, &cfg.scroll_lines, 0, 1, 50, "Рядов сетки за один шаг колеса мыши.", "1"},
    {"date_format", T_STR, cfg.date_format, sizeof cfg.date_format, 0, 0, "Формат даты в свойствах (strftime).", "%Y-%m-%d %H:%M"},
    {"start_dir", T_STR, cfg.start_dir, sizeof cfg.start_dir, 0, 0, "Папка при запуске (~ = домашняя).", "~"},
    {"opener", T_STR, cfg.opener, sizeof cfg.opener, 0, 0, "Программа для открытия файлов (вызывается как: opener путь).", "xdg-open"},
    {"terminal", T_STR, cfg.terminal, sizeof cfg.terminal, 0, 1,
     "Скрипт или программа для пункта «Открыть в терминале»: вызывается как «terminal путь_к_папке»,\n"
     "рабочая папка — эта папка. Пример: ~/bin/term.sh. Пусто — пункт выдаёт подсказку.", NULL},

    {"dir_desktop", T_STR, cfg.dir_desktop, sizeof cfg.dir_desktop, 0, 1,
     "Папки боковой панели (~ = домашняя). Пусто — значение из ~/.config/user-dirs.dirs, «-» — не показывать.", NULL},
    {"dir_downloads", T_STR, cfg.dir_downloads, sizeof cfg.dir_downloads, 0, 1, "Загрузки.", NULL},
    {"dir_pictures", T_STR, cfg.dir_pictures, sizeof cfg.dir_pictures, 0, 1, "Изображения.", NULL},
    {"dir_music", T_STR, cfg.dir_music, sizeof cfg.dir_music, 0, 1, "Музыка.", NULL},
    {"dir_videos", T_STR, cfg.dir_videos, sizeof cfg.dir_videos, 0, 1, "Видео.", NULL},
    {"dir_trash", T_STR, cfg.dir_trash, sizeof cfg.dir_trash, 0, 1,
     "Корзина (внутри неё папки files и info). Пусто — ~/.local/share/Trash, «-» — отключить корзину (Delete удаляет навсегда).", NULL},

    {"color_bg", T_COLOR, &cfg.c_bg, 0, 0, 0, "Цвета: #rrggbb. Фон списка файлов и полей ввода.", "#000000"},
    {"color_toolbar", T_COLOR, &cfg.c_toolbar, 0, 0, 0, "Фон верхней панели и строки состояния.", "#000000"},
    {"color_sidebar", T_COLOR, &cfg.c_sidebar, 0, 0, 0, "Фон боковой панели и диалогов.", "#000000"},
    {"color_border", T_COLOR, &cfg.c_border, 0, 0, 0, "Линии и рамки.", "#ffffff"},
    {"color_text", T_COLOR, &cfg.c_text, 0, 0, 0, "Текст.", "#ffffff"},
    {"color_text_dim", T_COLOR, &cfg.c_text_dim, 0, 0, 0, "Неактивный текст, подсказки.", "#808080"},
    {"color_selection", T_COLOR, &cfg.c_selection, 0, 0, 0, "Фон выделения, пункта меню, заголовка диалога.", "#ffffff"},
    {"color_selection_text", T_COLOR, &cfg.c_selection_text, 0, 0, 0, "Текст и значки на выделении.", "#000000"},
    {"color_place_selection", T_COLOR, &cfg.c_place_selection, 0, 0, 0, "Фон текущего места в боковой панели.", "#303030"},
    {"color_focus", T_COLOR, &cfg.c_focus, 0, 0, 0, "Рамка активного поля ввода.", "#ffffff"},
    {"color_button", T_COLOR, &cfg.c_button, 0, 0, 0, "Фон кнопок.", "#000000"},
    {"color_menu", T_COLOR, &cfg.c_menu, 0, 0, 0, "Фон контекстного меню.", "#000000"},
    {"color_scrollbar", T_COLOR, &cfg.c_scrollbar, 0, 0, 0, "Полоса прокрутки и индикатор прогресса.", "#202020"},
    {"color_scrollbar_thumb", T_COLOR, &cfg.c_scrollbar_thumb, 0, 0, 0, "Ползунок прокрутки.", "#ffffff"},
    {"color_icon", T_COLOR, &cfg.c_icon, 0, 0, 0, "Значки.", "#ffffff"},
    {"color_icon_dim", T_COLOR, &cfg.c_icon_dim, 0, 0, 0, "Неактивные значки.", "#808080"},
};

#define NOPTS (sizeof opts / sizeof *opts)

static char *trim(char *s)
{
    while (isspace((unsigned char)*s))
        s++;
    size_t n = strlen(s);
    while (n && isspace((unsigned char)s[n - 1]))
        s[--n] = 0;
    return s;
}

static bool parse_value(const Opt *o, const char *v)
{
    char *end;
    switch (o->type) {
    case T_DOUBLE: {
        double d = strtod(v, &end);
        if (end == v || *end || d < o->lo || d > o->hi)
            return false;
        *(double *)o->ptr = d;
        return true;
    }
    case T_INT: {
        long n = strtol(v, &end, 10);
        if (end == v || *end || n < (long)o->lo || n > (long)o->hi)
            return false;
        *(int *)o->ptr = (int)n;
        return true;
    }
    case T_BOOL:
        if (!strcasecmp(v, "true") || !strcasecmp(v, "yes") || !strcasecmp(v, "on") || !strcmp(v, "1"))
            *(bool *)o->ptr = true;
        else if (!strcasecmp(v, "false") || !strcasecmp(v, "no") || !strcasecmp(v, "off") || !strcmp(v, "0"))
            *(bool *)o->ptr = false;
        else
            return false;
        return true;
    case T_STR:
        if ((!*v && o->hi != 1) || strlen(v) >= o->size) /* hi == 1: empty value allowed */
            return false;
        snprintf((char *)o->ptr, o->size, "%s", v);
        return true;
    case T_COLOR: {
        if (*v == '#')
            v++;
        else if (v[0] == '0' && (v[1] == 'x' || v[1] == 'X'))
            v += 2;
        if (strlen(v) != 6)
            return false;
        unsigned long c = strtoul(v, &end, 16);
        if (*end)
            return false;
        *(uint32_t *)o->ptr = (uint32_t)c;
        return true;
    }
    }
    return false;
}

static void defaults(void)
{
    memset(&cfg, 0, sizeof cfg);
    for (size_t i = 0; i < NOPTS; i++)
        if (opts[i].def)
            parse_value(&opts[i], opts[i].def);
}

static void write_default(const char *path)
{
    FILE *f = fopen(path, "w");
    if (!f)
        return;
    fprintf(f, "# QSFM: настройки. Формат: параметр = значение.\n"
               "# Комментарии — только на отдельной строке (начинаются с #).\n"
               "# Пропущенные параметры принимают значения по умолчанию.\n");
    for (size_t i = 0; i < NOPTS; i++) {
        const Opt *o = &opts[i];
        if (i == 0 || (o->type == T_COLOR && opts[i - 1].type != T_COLOR) || !strcmp(o->key, "window_width") ||
            !strcmp(o->key, "show_hidden"))
            fputc('\n', f);
        const char *d = o->doc;
        while (*d) {
            const char *nl = strchr(d, '\n');
            int len = nl ? (int)(nl - d) : (int)strlen(d);
            fprintf(f, "# %.*s\n", len, d);
            d += len + (nl ? 1 : 0);
        }
        fprintf(f, "%s = ", o->key);
        switch (o->type) {
        case T_DOUBLE: fprintf(f, "%.2f", *(double *)o->ptr); break;
        case T_INT: fprintf(f, "%d", *(int *)o->ptr); break;
        case T_BOOL: fprintf(f, "%s", *(bool *)o->ptr ? "true" : "false"); break;
        case T_STR: fprintf(f, "%s", (char *)o->ptr); break;
        case T_COLOR: fprintf(f, "#%06x", (unsigned)*(uint32_t *)o->ptr); break;
        }
        fputc('\n', f);
    }
    fclose(f);
}

/* "~/x" and "$HOME/x" -> absolute path */
static void expand(char *s, size_t n, const char *home)
{
    const char *rest = s[0] == '~' ? s + 1 : !strncmp(s, "$HOME", 5) ? s + 5 : NULL;
    if (!rest || (*rest && *rest != '/'))
        return;
    char tmp[1024];
    snprintf(tmp, sizeof tmp, "%s%s", home, rest);
    snprintf(s, n, "%s", tmp);
}

static void user_dir(const char *base, const char *key, const char *def, char *out, size_t n, const char *home)
{
    if (!out[0]) {
        char path[700], line[1024];
        snprintf(path, sizeof path, "%s/user-dirs.dirs", base);
        FILE *f = fopen(path, "r");
        size_t kl = strlen(key);
        while (f && fgets(line, sizeof line, f)) {
            char *s = trim(line);
            if (strncmp(s, key, kl) || s[kl] != '=' || s[kl + 1] != '"')
                continue;
            s += kl + 2;
            s[strcspn(s, "\"")] = 0;
            snprintf(out, n, "%s", s);
        }
        if (f)
            fclose(f);
        if (!out[0])
            snprintf(out, n, "%s", def);
    }
    expand(out, n, home);
    size_t l = strlen(out);
    while (l > 1 && out[l - 1] == '/')
        out[--l] = 0;
}

static void resolve_dirs(const char *base, const char *home)
{
    user_dir(base, "XDG_DESKTOP_DIR", "~/Desktop", cfg.dir_desktop, sizeof cfg.dir_desktop, home);
    user_dir(base, "XDG_DOWNLOAD_DIR", "~/Downloads", cfg.dir_downloads, sizeof cfg.dir_downloads, home);
    user_dir(base, "XDG_PICTURES_DIR", "~/Pictures", cfg.dir_pictures, sizeof cfg.dir_pictures, home);
    user_dir(base, "XDG_MUSIC_DIR", "~/Music", cfg.dir_music, sizeof cfg.dir_music, home);
    user_dir(base, "XDG_VIDEOS_DIR", "~/Videos", cfg.dir_videos, sizeof cfg.dir_videos, home);
    bool hide = !strcmp(cfg.dir_trash, "-");
    if (!cfg.dir_trash[0] || hide) {
        const char *x = getenv("XDG_DATA_HOME");
        if (x && x[0] == '/')
            snprintf(cfg.dir_trash, sizeof cfg.dir_trash, "%s/Trash", x);
        else
            snprintf(cfg.dir_trash, sizeof cfg.dir_trash, "%s/.local/share/Trash", home);
        cfg.trash_hidden = hide;
    }
    expand(cfg.dir_trash, sizeof cfg.dir_trash, home);
}

static void config_read(void)
{
    defaults();
    char base[600], dir[600], path[700];
    if (!config_dir(dir, sizeof dir))
        return;
    path_parent(dir, base, sizeof base);
    snprintf(path, sizeof path, "%s/config.conf", dir);

    FILE *f = fopen(path, "r");
    if (!f) {
        if (errno == ENOENT) {
            mkdir(base, 0755);
            mkdir(dir, 0755);
            write_default(path);
        }
        return;
    }
    char line[1024];
    int ln = 0;
    while (fgets(line, sizeof line, f)) {
        ln++;
        char *s = trim(line);
        if (!*s || *s == '#' || *s == ';')
            continue;
        char *eq = strchr(s, '=');
        if (!eq) {
            config_warn("config.conf, строка %d: ожидается «параметр = значение».", ln);
            continue;
        }
        *eq = 0;
        char *k = trim(s), *v = trim(eq + 1);
        size_t i;
        for (i = 0; i < NOPTS; i++)
            if (!strcmp(k, opts[i].key))
                break;
        if (i == NOPTS && (!strcmp(k, "row_height") || !strcmp(k, "color_header") || !strcmp(k, "double_click_ms")))
            continue; /* removed options */
        if (i == NOPTS)
            config_warn("config.conf, строка %d: неизвестный параметр «%s».", ln, k);
        else {
            if (opts[i].type != T_STR) { /* inline comment: " # ..." after the value */
                for (char *c = v + (*v == '#'); *c; c++)
                    if (*c == '#' && c > v && isspace((unsigned char)c[-1])) {
                        *c = 0;
                        v = trim(v);
                        break;
                    }
            }
            if (!parse_value(&opts[i], v))
                config_warn("config.conf, строка %d: недопустимое значение «%s» для «%s» (значение по умолчанию).", ln, v, k);
        }
    }
    fclose(f);
}

/* the folder Qsfm keeps config.conf and bookmarks in */
bool config_dir(char *out, size_t n)
{
    const char *xdg = getenv("XDG_CONFIG_HOME"), *home = getenv("HOME");
    if (xdg && xdg[0] == '/')
        snprintf(out, n, "%s/QSFM", xdg);
    else if (home && *home)
        snprintf(out, n, "%s/.config/QSFM", home);
    else
        return false;
    return true;
}

void config_load(void)
{
    config_read();
    const char *home = getenv("HOME");
    if (!home || !*home)
        home = "/";
    char dir[600], base[600] = "/.config";
    if (config_dir(dir, sizeof dir))
        path_parent(dir, base, sizeof base);
    resolve_dirs(base, home);
}
