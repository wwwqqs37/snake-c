/*
 * render.c - ANSI 彩色渲染实现。
 *
 * 整帧先拼进一个内存缓冲区，再一次性写出，避免逐字符输出造成的闪烁。
 */
#define _POSIX_C_SOURCE 200809L

#include "render.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <io.h>
#ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
#define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
#endif
#else
#include <sys/ioctl.h>
#include <unistd.h>
#endif

#define C_RESET  "\033[0m"
#define C_BORDER "\033[1;36m"
#define C_HEAD   "\033[1;92m"
#define C_BODY   "\033[32m"
#define C_FOOD   "\033[1;91m"
#define C_TEXT   "\033[37m"
#define C_DIM    "\033[90m"
#define C_WARN   "\033[1;33m"

static FILE *g_out = NULL;

#ifdef _WIN32
static DWORD g_old_mode = 0;
static bool g_mode_saved = false;
#endif

static render_sink_fn g_sink = NULL;
static void *g_sink_user = NULL;

/* 所有输出统一走这里：设置了回调就交给回调，否则写 FILE*。 */
static void emit(const char *data, size_t len)
{
    if (!data || len == 0) return;
    if (g_sink) {
        g_sink(data, len, g_sink_user);
        return;
    }
    fwrite(data, 1, len, render_stream());
    fflush(render_stream());
}

static void emit_str(const char *s)
{
    if (s) emit(s, strlen(s));
}

/* ---------- 内存缓冲区 ---------- */

typedef struct {
    char *data;
    size_t len;
    size_t cap;
    bool fail;
} sbuf_t;

static void sbuf_reserve(sbuf_t *b, size_t extra)
{
    size_t need;
    size_t cap;
    char *p;

    if (b->fail) return;
    need = b->len + extra + 1;
    if (need <= b->cap) return;

    cap = (b->cap == 0) ? 1024 : b->cap;
    while (cap < need) cap *= 2;

    p = (char *)realloc(b->data, cap);
    if (!p) {
        b->fail = true;
        return;
    }
    b->data = p;
    b->cap = cap;
}

static void sbuf_puts(sbuf_t *b, const char *s)
{
    size_t n;

    if (!s || b->fail) return;
    n = strlen(s);
    sbuf_reserve(b, n);
    if (b->fail) return;
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
}

static void sbuf_printf(sbuf_t *b, const char *fmt, ...)
{
    va_list ap;
    char tmp[256];
    int n;

    if (b->fail) return;

    va_start(ap, fmt);
    n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    va_end(ap);
    if (n < 0) return;

    if ((size_t)n < sizeof(tmp)) {
        sbuf_puts(b, tmp);
        return;
    }

    sbuf_reserve(b, (size_t)n);
    if (b->fail) return;
    va_start(ap, fmt);
    vsnprintf(b->data + b->len, (size_t)n + 1, fmt, ap);
    va_end(ap);
    b->len += (size_t)n;
}

static void sbuf_free(sbuf_t *b)
{
    free(b->data);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

static void sbuf_flush(sbuf_t *b)
{
    if (!b->fail && b->data && b->len > 0) emit(b->data, b->len);
    sbuf_free(b);
}

/* ---------- 输出流 / 终端 ---------- */

void render_set_stream(FILE *out)
{
    g_out = out;
}

FILE *render_stream(void)
{
    return g_out ? g_out : stdout;
}

void render_set_sink(render_sink_fn fn, void *user)
{
    g_sink = fn;
    g_sink_user = user;
}

bool render_is_tty(void)
{
#ifdef _WIN32
    return _isatty(_fileno(render_stream())) != 0;
#else
    return isatty(fileno(render_stream())) != 0;
#endif
}

void render_init(void)
{
#ifdef _WIN32
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);

    if (h != INVALID_HANDLE_VALUE) {
        DWORD mode = 0;
        if (GetConsoleMode(h, &mode)) {
            g_old_mode = mode;
            g_mode_saved = true;
            (void)SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
        }
    }
#endif
    emit_str("\033[2J\033[H\033[?25l");
}

void render_cleanup(void)
{
#ifdef _WIN32
    if (g_mode_saved) {
        HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
        if (h != INVALID_HANDLE_VALUE) (void)SetConsoleMode(h, g_old_mode);
        g_mode_saved = false;
    }
#endif
    emit_str(C_RESET "\033[?25h\n");
}

bool render_size(int *cols, int *rows)
{
    int c = 0;
    int r = 0;

#ifdef _WIN32
    CONSOLE_SCREEN_BUFFER_INFO csbi;
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);

    if (h == INVALID_HANDLE_VALUE) return false;
    if (!GetConsoleScreenBufferInfo(h, &csbi)) return false;
    c = (int)(csbi.srWindow.Right - csbi.srWindow.Left + 1);
    r = (int)(csbi.srWindow.Bottom - csbi.srWindow.Top + 1);
#else
    struct winsize ws;

    if (ioctl(fileno(render_stream()), TIOCGWINSZ, &ws) != 0) return false;
    c = (int)ws.ws_col;
    r = (int)ws.ws_row;
#endif

    if (c <= 0 || r <= 0) return false;
    if (cols) *cols = c;
    if (rows) *rows = r;
    return true;
}

/* 状态行最长的一行大约 66 列，棋盘本身需要 2*w+4 列。 */
static int min_cols(const game_t *g)
{
    int need = g->w * 2 + 4;
    return (need > 66) ? need : 66;
}

static int min_rows(const game_t *g)
{
    return g->h + 2 + 4;
}

bool render_fits(const game_t *g)
{
    int cols = 0;
    int rows = 0;

    if (!g) return false;
    if (!render_size(&cols, &rows)) return true; /* 探测不到就放行 */
    return cols >= min_cols(g) && rows >= min_rows(g);
}

void render_note(const char *text)
{
    if (!text) return;
    emit(text, strlen(text));
    emit("\n", 1);
}

/* ---------- 绘制 ---------- */

typedef struct {
    sbuf_t *b;
    const char *cur;
} pen_t;

/* 只有颜色真的变化时才输出转义序列，减少每帧字节数。 */
static void pen_color(pen_t *p, const char *code)
{
    if (p->cur && strcmp(p->cur, code) == 0) return;
    sbuf_puts(p->b, code);
    p->cur = code;
}

static const char *default_message(const game_t *g)
{
    switch (g->state) {
    case STATE_READY:   return "Press an arrow key or WASD to start";
    case STATE_RUNNING: return "Playing...";
    case STATE_PAUSED:  return "Paused - press P or SPACE to resume";
    case STATE_OVER:    return "Game over! Press R to restart, Q to quit";
    case STATE_WON:     return "Board full - you win! Press R to restart";
    default:            return "";
    }
}

static void put_cell(pen_t *p, cell_t c)
{
    switch (c) {
    case CELL_HEAD:  pen_color(p, C_HEAD);  sbuf_puts(p->b, "@ "); break;
    case CELL_SNAKE: pen_color(p, C_BODY);  sbuf_puts(p->b, "o "); break;
    case CELL_FOOD:  pen_color(p, C_FOOD);  sbuf_puts(p->b, "* "); break;
    default:         pen_color(p, C_RESET); sbuf_puts(p->b, "  "); break;
    }
}

static void sbuf_begin(sbuf_t *b, size_t cap)
{
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
    b->fail = false;
    sbuf_reserve(b, cap);
    if (!b->fail && b->data) b->data[0] = '\0';
}

static void draw_too_small(const game_t *g)
{
    sbuf_t b;
    int cols = 0;
    int rows = 0;
    bool have = render_size(&cols, &rows);

    sbuf_begin(&b, 512);
    if (b.fail || !b.data) return;

    sbuf_puts(&b, "\033[H" C_WARN);
    sbuf_printf(&b, "Terminal too small for a %dx%d board.\n", g->w, g->h);
    if (have) {
        sbuf_printf(&b, "Need at least %d cols x %d rows, now %d x %d.\n",
                    min_cols(g), min_rows(g), cols, rows);
    } else {
        sbuf_puts(&b, "Cannot detect the terminal size.\n");
    }
    sbuf_puts(&b, "Resize the window to continue, or press Q to quit." C_RESET "\033[J\n");
    sbuf_flush(&b);
}

void render_frame(const game_t *g, const render_opts_t *opts)
{
    sbuf_t b;
    pen_t pen;
    const char *msg;
    int x;
    int y;

    if (!g) return;
    if (!(opts && opts->force) && !render_fits(g)) {
        draw_too_small(g);
        return;
    }

    sbuf_begin(&b, 4096);
    if (b.fail || !b.data) return;

    pen.b = &b;
    pen.cur = NULL;

    sbuf_puts(&b, "\033[H");

    pen_color(&pen, C_BORDER);
    sbuf_puts(&b, "+");
    for (x = 0; x < g->w; x++) sbuf_puts(&b, "--");
    sbuf_puts(&b, "+\n");

    for (y = 0; y < g->h; y++) {
        pen_color(&pen, C_BORDER);
        sbuf_puts(&b, "|");
        for (x = 0; x < g->w; x++) put_cell(&pen, game_cell(g, x, y));
        pen_color(&pen, C_BORDER);
        sbuf_puts(&b, "|\n");
    }

    pen_color(&pen, C_BORDER);
    sbuf_puts(&b, "+");
    for (x = 0; x < g->w; x++) sbuf_puts(&b, "--");
    sbuf_puts(&b, "+\n");

    pen_color(&pen, C_TEXT);
    sbuf_printf(&b, " Score: %d   Best: %d   Length: %d   Speed: %s\n",
                g->score, g->high_score, g->len, game_level_name(g->level));

    msg = (opts && opts->message) ? opts->message : default_message(g);
    pen_color(&pen, (g->state == STATE_OVER || g->state == STATE_WON) ? C_WARN : C_TEXT);
    sbuf_printf(&b, " %s\n", msg);

    pen_color(&pen, C_DIM);
    sbuf_puts(&b, " move: arrows/WASD | P/Space pause | R restart | 1-3 speed | Q quit\n");

    pen_color(&pen, C_RESET);
    sbuf_puts(&b, "\033[J");

    sbuf_flush(&b);
}
