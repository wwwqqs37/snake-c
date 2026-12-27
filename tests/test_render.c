/*
 * test_render.c - 渲染层单元测试。
 *
 * 用 render_set_sink() 把一帧抓进内存缓冲区，再剥掉 ANSI 序列，逐格核对
 * 字符画是否与 game 逻辑一致。不依赖终端，也不写任何临时文件。
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "render.h"
#include "test_util.h"

#define BUF_SIZE 65536
#define MAX_LINES 64

static game_t g;
static char g_cap[BUF_SIZE];
static size_t g_cap_len;

typedef struct {
    char *lines[MAX_LINES];
    int count;
} lines_t;

static void cap_sink(const char *data, size_t len, void *user)
{
    (void)user;
    if (g_cap_len + len + 1 > sizeof(g_cap)) return; /* 缓冲区不够就丢弃 */
    memcpy(g_cap + g_cap_len, data, len);
    g_cap_len += len;
    g_cap[g_cap_len] = '\0';
}

static void capture_begin(void)
{
    g_cap_len = 0;
    g_cap[0] = '\0';
    render_set_sink(cap_sink, NULL);
}

static void capture_end(void)
{
    render_set_sink(NULL, NULL);
}

static void capture_frame(const game_t *gm, const render_opts_t *o)
{
    capture_begin();
    render_frame(gm, o);
    capture_end();
}

/* 去掉 ANSI 转义序列，只保留可见字符。 */
static size_t strip_ansi(const char *in, char *out, size_t outsz)
{
    size_t o = 0;

    while (*in != '\0' && o + 1 < outsz) {
        if (in[0] == '\033' && in[1] == '[') {
            in += 2;
            while (*in != '\0' && !((*in >= 'A' && *in <= 'Z') || (*in >= 'a' && *in <= 'z'))) {
                in++;
            }
            if (*in != '\0') in++;
            continue;
        }
        out[o++] = *in++;
    }
    out[o] = '\0';
    return o;
}

static void split_lines(char *text, lines_t *out)
{
    char *p = text;

    out->count = 0;
    while (*p != '\0' && out->count < MAX_LINES) {
        char *nl = strchr(p, '\n');

        if (nl) *nl = '\0';
        out->lines[out->count++] = p;
        if (!nl) break;
        p = nl + 1;
    }
}

static void test_frame(void)
{
    static char plain[BUF_SIZE];
    lines_t L;
    render_opts_t o;
    int x;
    int y;

    t_section("frame layout matches the game state");

    CHECK(game_init(&g, 8, 4, 77u, 2));
    memset(&o, 0, sizeof(o));
    o.force = true;
    o.message = "unit test frame";

    capture_frame(&g, &o);
    CHECK(g_cap_len > 0);
    CHECK(strstr(g_cap, "\033[") != NULL); /* 确实输出了 ANSI 序列 */

    strip_ansi(g_cap, plain, sizeof(plain));
    split_lines(plain, &L);

    /* 上边框 + h 行 + 下边框 + 状态行 + 消息行 + 帮助行 */
    CHECK_EQ(L.count, g.h + 5);
    if (L.count < g.h + 5) {
        printf("  (frame has only %d lines, skipping cell checks)\n", L.count);
        return;
    }

    CHECK(L.lines[0][0] == '+');
    CHECK_EQ(strlen(L.lines[0]), (size_t)(g.w * 2 + 2));

    for (y = 0; y < g.h; y++) {
        const char *row = L.lines[y + 1];

        CHECK(row[0] == '|');
        CHECK_EQ(strlen(row), (size_t)(g.w * 2 + 2));
        CHECK(row[g.w * 2 + 1] == '|');

        for (x = 0; x < g.w; x++) {
            char a = row[1 + 2 * x];
            char b = row[2 + 2 * x];
            cell_t c = game_cell(&g, x, y);
            char expect = ' ';

            if (c == CELL_HEAD) expect = '@';
            else if (c == CELL_SNAKE) expect = 'o';
            else if (c == CELL_FOOD) expect = '*';

            CHECK(a == expect);
            CHECK(b == ' ');
        }
    }

    CHECK(L.lines[g.h + 1][0] == '+');
    CHECK(strstr(L.lines[g.h + 2], "Score:") != NULL);
    CHECK(strstr(L.lines[g.h + 2], "Length:") != NULL);
    CHECK(strstr(L.lines[g.h + 3], "unit test frame") != NULL);
    CHECK(strstr(L.lines[g.h + 4], "move:") != NULL);
}

static void test_deterministic(void)
{
    static char first[BUF_SIZE];
    render_opts_t o;

    t_section("two frames of the same state are byte identical");

    CHECK(game_init(&g, 10, 6, 4242u, 3));
    memset(&o, 0, sizeof(o));
    o.force = true;

    capture_frame(&g, &o);
    CHECK(g_cap_len > 0);
    memcpy(first, g_cap, g_cap_len + 1);

    capture_frame(&g, &o);
    CHECK_EQ(g_cap_len, strlen(first));
    CHECK(strcmp(first, g_cap) == 0);
}

static void test_default_message(void)
{
    static char plain[BUF_SIZE];
    render_opts_t o;

    t_section("state messages");

    CHECK(game_init(&g, 6, 4, 5u, 2));
    memset(&o, 0, sizeof(o));
    o.force = true;

    capture_frame(&g, &o);
    strip_ansi(g_cap, plain, sizeof(plain));
    CHECK(strstr(plain, "start") != NULL); /* READY */

    game_start(&g);
    capture_frame(&g, &o);
    strip_ansi(g_cap, plain, sizeof(plain));
    CHECK(strstr(plain, "Playing") != NULL);

    game_toggle_pause(&g);
    capture_frame(&g, &o);
    strip_ansi(g_cap, plain, sizeof(plain));
    CHECK(strstr(plain, "Paused") != NULL);
}

static void test_stream(void)
{
    render_opts_t o;

    t_section("output stream and sink helpers");

    CHECK(render_stream() == stdout);
    render_set_stream(stdout);
    CHECK(render_stream() == stdout);

    capture_begin();
    render_note("hello from render_note");
    capture_end();
    CHECK(g_cap_len > 0);
    CHECK(strcmp(g_cap, "hello from render_note\n") == 0);

    /* 不强制时也必须能安全绘制（探测不到终端尺寸就放行）。 */
    CHECK(game_init(&g, 6, 4, 5u, 2));
    memset(&o, 0, sizeof(o));
    o.force = false;
    capture_frame(&g, &o);
    CHECK(g_cap_len > 0);
}

int main(void)
{
    printf("test_render: ANSI renderer\n");
    setvbuf(stdout, NULL, _IONBF, 0);

    test_frame();
    test_deterministic();
    test_default_message();
    test_stream();

    return t_summary("test_render");
}
