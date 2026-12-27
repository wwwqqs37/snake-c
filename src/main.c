/*
 * main.c - 主循环、命令行参数、--selftest 与 --demo。
 */
#include "game.h"
#include "input.h"
#include "render.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SNAKE_VERSION "1.0.0"

#define DEFAULT_BOARD_W 24
#define DEFAULT_BOARD_H 14
#define MIN_BOARD_W 4
#define MIN_BOARD_H 4

#define DEMO_DEFAULT_SECONDS 3
#define DEMO_MAX_SECONDS 600

typedef enum {
    MODE_PLAY = 0,
    MODE_HELP,
    MODE_VERSION,
    MODE_SELFTEST,
    MODE_DEMO
} run_mode_t;

typedef struct {
    run_mode_t mode;
    int w;
    int h;
    int level;
    unsigned int seed;
    int demo_seconds;
} options_t;

static void print_usage(FILE *o)
{
    fprintf(o,
        "snake-c %s - terminal snake game (C11, ANSI colors, no dependencies)\n"
        "\n"
        "Usage:\n"
        "  snake [options]\n"
        "\n"
        "Options:\n"
        "  -h, --help          Show this help and exit\n"
        "  -V, --version       Print the version and exit\n"
        "      --selftest      Run the built-in self test (prints SELFTEST OK) and exit\n"
        "      --demo [SEC]    Let the built-in AI play for SEC seconds (default %d) and exit\n"
        "      --speed LEVEL   easy | normal | hard (default normal)\n"
        "      --board WxH     Board size (default %dx%d, W %d..%d, H %d..%d)\n"
        "      --seed N        Random seed (default: current time)\n"
        "\n"
        "Controls:\n"
        "  Arrow keys / WASD   move\n"
        "  P or Space          pause / resume\n"
        "  R                   restart\n"
        "  1 / 2 / 3           speed: easy / normal / hard\n"
        "  Q or Esc            quit\n",
        SNAKE_VERSION, DEMO_DEFAULT_SECONDS,
        DEFAULT_BOARD_W, DEFAULT_BOARD_H,
        MIN_BOARD_W, GAME_MAX_W, MIN_BOARD_H, GAME_MAX_H);
}

/* 匹配 --name 或 --name=value；命中时返回 true，value 指向内联值或 NULL。 */
static bool match_opt(const char *arg, const char *name, const char **value)
{
    size_t n = strlen(name);

    if (strcmp(arg, name) == 0) {
        *value = NULL;
        return true;
    }
    if (strncmp(arg, name, n) == 0 && arg[n] == '=') {
        *value = arg + n + 1;
        return true;
    }
    return false;
}

static bool parse_board(const char *s, int *w, int *h)
{
    char *end = NULL;
    long vw;
    long vh;

    if (!s) return false;
    vw = strtol(s, &end, 10);
    if (end == s) return false;
    if (*end != 'x' && *end != 'X') return false;

    s = end + 1;
    vh = strtol(s, &end, 10);
    if (end == s || *end != '\0') return false;

    if (vw < MIN_BOARD_W || vw > GAME_MAX_W) return false;
    if (vh < MIN_BOARD_H || vh > GAME_MAX_H) return false;

    *w = (int)vw;
    *h = (int)vh;
    return true;
}

static bool parse_int(const char *s, long lo, long hi, long *out)
{
    char *end = NULL;
    long v;

    if (!s || *s == '\0') return false;
    v = strtol(s, &end, 10);
    if (end == s || *end != '\0') return false;
    if (v < lo || v > hi) return false;
    *out = v;
    return true;
}

static bool parse_args(int argc, char **argv, options_t *opt, const char **err)
{
    int i;

    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        const char *val = NULL;

        if (strcmp(a, "-h") == 0 || strcmp(a, "--help") == 0) {
            opt->mode = MODE_HELP;
            continue;
        }
        if (strcmp(a, "-V") == 0 || strcmp(a, "--version") == 0) {
            opt->mode = MODE_VERSION;
            continue;
        }
        if (strcmp(a, "--selftest") == 0) {
            opt->mode = MODE_SELFTEST;
            continue;
        }

        if (match_opt(a, "--demo", &val)) {
            long seconds = DEMO_DEFAULT_SECONDS;

            opt->mode = MODE_DEMO;
            if (!val && i + 1 < argc && argv[i + 1][0] != '-') val = argv[++i];
            if (val) {
                if (!parse_int(val, 0, DEMO_MAX_SECONDS, &seconds)) {
                    *err = "--demo expects an integer number of seconds (0..600)";
                    return false;
                }
            }
            opt->demo_seconds = (seconds < 1) ? 1 : (int)seconds;
            continue;
        }

        if (match_opt(a, "--speed", &val)) {
            int level;

            if (!val) {
                if (i + 1 >= argc) {
                    *err = "--speed expects easy, normal or hard";
                    return false;
                }
                val = argv[++i];
            }
            level = game_level_from_name(val);
            if (level == 0) {
                *err = "--speed expects easy, normal or hard";
                return false;
            }
            opt->level = level;
            continue;
        }

        if (match_opt(a, "--board", &val)) {
            if (!val) {
                if (i + 1 >= argc) {
                    *err = "--board expects WxH, for example 24x14";
                    return false;
                }
                val = argv[++i];
            }
            if (!parse_board(val, &opt->w, &opt->h)) {
                *err = "--board expects WxH within the supported range";
                return false;
            }
            continue;
        }

        if (match_opt(a, "--seed", &val)) {
            long seed = 0;

            if (!val) {
                if (i + 1 >= argc) {
                    *err = "--seed expects a non-negative integer";
                    return false;
                }
                val = argv[++i];
            }
            if (!parse_int(val, 0, 4294967295L, &seed)) {
                *err = "--seed expects a non-negative integer";
                return false;
            }
            opt->seed = (unsigned int)seed;
            continue;
        }

        *err = "unknown option";
        return false;
    }

    return true;
}

/* ---------- 自动游玩用的简单 AI ---------- */

/* 贪心：先排除会立刻死亡的方向，再挑离食物曼哈顿距离最近的方向。 */
static dir_t ai_pick(const game_t *g)
{
    point_t head = g->body[0];
    point_t tail = g->body[g->len - 1];
    dir_t best = g->dir;
    int best_val = -1000000;
    int i;

    for (i = 0; i < 4; i++) {
        dir_t d = (dir_t)i;
        int dx = 0;
        int dy = 0;
        int nx;
        int ny;
        int val;

        if (dir_is_opposite(d, g->dir)) continue;
        dir_delta(d, &dx, &dy);
        nx = head.x + dx;
        ny = head.y + dy;

        if (!game_in_bounds(g, nx, ny)) continue;

        if (g->grid[ny * g->w + nx] != 0) {
            bool will_eat = g->food_valid && nx == g->food.x && ny == g->food.y;
            bool is_tail = (nx == tail.x && ny == tail.y);
            if (will_eat || !is_tail) continue; /* 尾巴本步会移走，可以追 */
        }

        val = -(abs(nx - g->food.x) + abs(ny - g->food.y)) * 10;
        if (d == g->dir) val += 2; /* 保持方向略优先，减少抖动 */
        if (val > best_val) {
            best_val = val;
            best = d;
        }
    }

    return best;
}

static int run_demo(const options_t *opt)
{
    static game_t g;
    render_opts_t ropts;
    bool draw = render_is_tty();
    long budget_ms = (long)opt->demo_seconds * 1000L;
    long elapsed = 0;
    int guard = 0;
    int max_steps = (int)(budget_ms / 20L) + 64;
    int total_steps = 0;
    int deaths = 0;

    if (!game_init(&g, opt->w, opt->h, opt->seed, opt->level)) {
        fprintf(stderr, "snake: invalid board size\n");
        return 2;
    }

    memset(&ropts, 0, sizeof(ropts));
    ropts.message = "Demo: the built-in AI is playing";
    ropts.force = true;

    if (draw) render_init();
    game_start(&g);

    while (elapsed < budget_ms && guard < max_steps) {
        int ms;

        if (game_is_over(&g)) {
            deaths++;
            game_reset(&g);
            game_start(&g);
        }

        (void)game_queue_dir(&g, ai_pick(&g));
        (void)game_step(&g);
        total_steps++;

        if (draw) render_frame(&g, &ropts);

        ms = game_tick_ms(&g);
        if (ms > 200) ms = 200;
        input_sleep_ms(ms);
        elapsed += ms;
        guard++;
    }

    if (draw) render_cleanup();

    printf("demo finished: seconds=%d steps=%d deaths=%d score=%d best=%d length=%d\n",
           opt->demo_seconds, total_steps, deaths, g.score, g.high_score, g.len);
    return 0;
}

/* ---------- --selftest ---------- */

static int g_checks = 0;
static int g_fails = 0;

static void st_report(bool ok, const char *expr, const char *file, int line)
{
    g_checks++;
    if (ok) return;
    g_fails++;
    printf("SELFTEST FAIL %s:%d: %s\n", file, line, expr);
}

#define ST(expr) st_report((expr) ? true : false, #expr, __FILE__, __LINE__)

static void st_init(void)
{
    static game_t g;
    int i;

    ST(game_init(&g, 20, 12, 12345u, 2));
    ST(g.w == 20 && g.h == 12);
    ST(g.len == 3);
    ST(g.state == STATE_READY);
    ST(g.dir == DIR_RIGHT);
    ST(game_in_bounds(&g, game_head(&g).x, game_head(&g).y));
    ST(game_cell(&g, game_head(&g).x, game_head(&g).y) == CELL_HEAD);
    ST(g.food_valid);
    ST(game_in_bounds(&g, g.food.x, g.food.y));
    ST(game_cell(&g, g.food.x, g.food.y) == CELL_FOOD);
    ST(game_free_cells(&g) == 20 * 12 - 3);

    for (i = 0; i < g.len; i++) {
        ST(!(g.body[i].x == g.food.x && g.body[i].y == g.food.y));
    }
}

static void st_eat(void)
{
    static game_t g;
    point_t body[1];
    point_t food;

    ST(game_init(&g, 10, 10, 7u, 2));
    body[0].x = 5;
    body[0].y = 5;
    ST(game_set_snake(&g, body, 1, DIR_RIGHT));
    food.x = 6;
    food.y = 5;
    ST(game_set_food(&g, food));

    game_start(&g);
    ST(game_step(&g) == STEP_ATE);
    ST(g.len == 2);
    ST(g.score == GAME_SCORE_PER_FOOD);
    ST(game_head(&g).x == 6 && game_head(&g).y == 5);
    ST(g.food_valid);
    ST(game_cell(&g, g.food.x, g.food.y) == CELL_FOOD);
    ST(game_free_cells(&g) == 10 * 10 - 2);
}

static void st_walls(void)
{
    static game_t g;
    point_t body[1];
    int d;

    for (d = 0; d < 4; d++) {
        static const point_t pos[4] = { {5, 0}, {5, 9}, {0, 5}, {9, 5} };
        static const dir_t dirs[4] = { DIR_UP, DIR_DOWN, DIR_LEFT, DIR_RIGHT };

        ST(game_init(&g, 10, 10, 99u, 2));
        body[0] = pos[d];
        ST(game_set_snake(&g, body, 1, dirs[d]));
        game_start(&g);

        ST(game_step(&g) == STEP_DIED_WALL);
        ST(g.state == STATE_OVER);
        ST(game_is_over(&g));
        ST(game_step(&g) == STEP_NONE); /* 结束后不再移动 */
    }
}

static void st_self(void)
{
    static game_t g;
    point_t body[6];
    point_t food;

    /* 头 (5,5) 向右会撞上第 4 节（非尾巴）：必须判死。 */
    body[0].x = 5; body[0].y = 5;
    body[1].x = 5; body[1].y = 6;
    body[2].x = 6; body[2].y = 6;
    body[3].x = 6; body[3].y = 5;
    body[4].x = 6; body[4].y = 4;
    body[5].x = 5; body[5].y = 4;

    ST(game_init(&g, 12, 12, 5u, 2));
    ST(game_set_snake(&g, body, 6, DIR_RIGHT));
    food.x = 0;
    food.y = 0;
    ST(game_set_food(&g, food));
    game_start(&g);

    ST(game_step(&g) == STEP_DIED_SELF);
    ST(g.state == STATE_OVER);
}

static void st_tail_chase(void)
{
    static game_t g;
    point_t body[4];
    point_t food;

    /* 2x2 回环：头追着尾巴走是合法的，因为尾巴本步会移走。 */
    body[0].x = 5; body[0].y = 5;
    body[1].x = 5; body[1].y = 6;
    body[2].x = 6; body[2].y = 6;
    body[3].x = 6; body[3].y = 5;

    ST(game_init(&g, 12, 12, 5u, 2));
    ST(game_set_snake(&g, body, 4, DIR_RIGHT));
    food.x = 0;
    food.y = 0;
    ST(game_set_food(&g, food));
    game_start(&g);

    ST(game_step(&g) == STEP_MOVED);
    ST(g.state == STATE_RUNNING);
    ST(g.len == 4);
}

static void st_reverse(void)
{
    static game_t g;
    point_t body[3];
    point_t food;

    ST(game_init(&g, 12, 12, 3u, 2));
    body[0].x = 6; body[0].y = 6;
    body[1].x = 5; body[1].y = 6;
    body[2].x = 4; body[2].y = 6;
    ST(game_set_snake(&g, body, 3, DIR_RIGHT));
    food.x = 0;
    food.y = 0;
    ST(game_set_food(&g, food));

    /* 直接反向 / 同方向：都被忽略。 */
    ST(!game_queue_dir(&g, DIR_LEFT));
    ST(!game_queue_dir(&g, DIR_RIGHT));
    ST(g.qlen == 0);

    /* 一帧内按「上 + 左」：第二次按键相对队尾方向（UP）合法。 */
    ST(game_queue_dir(&g, DIR_UP));
    ST(game_queue_dir(&g, DIR_LEFT));
    ST(g.qlen == 2);
    ST(!game_queue_dir(&g, DIR_DOWN)); /* 队列已满 */

    game_start(&g);
    ST(game_step(&g) == STEP_MOVED);
    ST(g.dir == DIR_UP);
    ST(game_step(&g) == STEP_MOVED);
    ST(g.dir == DIR_LEFT);
    ST(g.state == STATE_RUNNING);
    ST(g.len == 3);
}

static void st_food_placement(void)
{
    static game_t g;
    point_t body[2];
    int i;

    /* 4x1 棋盘，蛇占 2 格：食物只能出现在剩下的 2 格里。 */
    ST(game_init(&g, 4, 1, 42u, 2));
    body[0].x = 0; body[0].y = 0;
    body[1].x = 1; body[1].y = 0;
    ST(game_set_snake(&g, body, 2, DIR_RIGHT));

    for (i = 0; i < 200; i++) {
        ST(game_place_food(&g));
        ST(g.food_valid);
        ST(game_in_bounds(&g, g.food.x, g.food.y));
        ST(g.food.x >= 2);
        ST(game_cell(&g, g.food.x, g.food.y) == CELL_FOOD);
    }

    /* 满盘：没有空格可放。 */
    ST(game_init(&g, 2, 1, 42u, 2));
    ST(game_set_snake(&g, body, 2, DIR_RIGHT));
    ST(!game_place_food(&g));
    ST(!g.food_valid);
}

static void st_win(void)
{
    static game_t g;
    point_t body[3];
    point_t food;

    /* 2x2：蛇长 3，只剩 (1,0) 一格，食物就放在那里。 */
    ST(game_init(&g, 2, 2, 11u, 2));
    body[0].x = 0; body[0].y = 0;
    body[1].x = 0; body[1].y = 1;
    body[2].x = 1; body[2].y = 1;
    ST(game_set_snake(&g, body, 3, DIR_RIGHT));
    food.x = 1;
    food.y = 0;
    ST(game_set_food(&g, food));
    game_start(&g);

    ST(game_step(&g) == STEP_WON);
    ST(g.state == STATE_WON);
    ST(g.len == 4);
    ST(!g.food_valid);
    ST(game_step(&g) == STEP_NONE);
}

static void st_pause(void)
{
    static game_t g;
    point_t head0;

    ST(game_init(&g, 10, 10, 21u, 2));
    head0 = game_head(&g);

    ST(game_step(&g) == STEP_NONE); /* READY 状态不移动 */
    ST(game_head(&g).x == head0.x && game_head(&g).y == head0.y);

    game_start(&g);
    game_toggle_pause(&g);
    ST(g.state == STATE_PAUSED);
    ST(game_step(&g) == STEP_NONE);

    game_toggle_pause(&g);
    ST(g.state == STATE_RUNNING);
    ST(game_step(&g) != STEP_NONE);
}

static void st_grid_consistency(void)
{
    static game_t g;
    int i;
    int x;
    int y;
    int marked = 0;

    ST(game_init(&g, 16, 10, 2024u, 3));
    game_start(&g);

    for (i = 0; i < 400 && !game_is_over(&g); i++) {
        (void)game_queue_dir(&g, ai_pick(&g));
        (void)game_step(&g);
    }

    for (y = 0; y < g.h; y++) {
        for (x = 0; x < g.w; x++) {
            if (g.grid[y * g.w + x] != 0) marked++;
        }
    }
    ST(marked == g.len);

    for (i = 0; i < g.len; i++) {
        ST(game_in_bounds(&g, g.body[i].x, g.body[i].y));
        ST(g.grid[g.body[i].y * g.w + g.body[i].x] != 0);
    }
    ST(game_free_cells(&g) == g.w * g.h - g.len);
}

static void st_levels(void)
{
    static game_t g;
    int easy;

    ST(game_init(&g, 10, 10, 1u, 0));
    ST(g.level == GAME_DEFAULT_LEVEL);

    ST(game_set_level(&g, 1));
    easy = game_tick_ms(&g);
    ST(easy > 0);
    ST(game_set_level(&g, 3));
    ST(game_tick_ms(&g) < easy);

    ST(!game_set_level(&g, 0));
    ST(!game_set_level(&g, 4));

    ST(game_level_from_name("easy") == 1);
    ST(game_level_from_name("normal") == 2);
    ST(game_level_from_name("hard") == 3);
    ST(game_level_from_name("nope") == 0);

    ST(!game_init(&g, 0, 10, 1u, 2));
    ST(!game_init(&g, GAME_MAX_W + 1, 10, 1u, 2));
    ST(!game_init(&g, 10, GAME_MAX_H + 1, 1u, 2));
}

/* 渲染自检用：把一帧抓进内存缓冲区（不写临时文件、不碰终端）。 */
static char g_frame[8192];
static size_t g_frame_len;

static void capture_sink(const char *data, size_t len, void *user)
{
    (void)user;
    if (g_frame_len + len + 1 > sizeof(g_frame)) return; /* 放不下就丢弃 */
    memcpy(g_frame + g_frame_len, data, len);
    g_frame_len += len;
    g_frame[g_frame_len] = '\0';
}

static void st_render(void)
{
    static game_t g;
    render_opts_t o;

    ST(game_init(&g, 8, 4, 77u, 2));
    memset(&o, 0, sizeof(o));
    o.force = true;
    o.message = "selftest";

    g_frame_len = 0;
    g_frame[0] = '\0';
    render_set_sink(capture_sink, NULL);
    render_frame(&g, &o);
    render_set_sink(NULL, NULL);

    ST(g_frame_len > 0);
    ST(strstr(g_frame, "+--") != NULL);
    ST(strstr(g_frame, "@ ") != NULL);
    ST(strstr(g_frame, "* ") != NULL);
    ST(strstr(g_frame, "Score:") != NULL);
    ST(strstr(g_frame, "selftest") != NULL);
    ST(strstr(g_frame, "\033[") != NULL);
}

static int run_selftest(void)
{
    g_checks = 0;
    g_fails = 0;

    st_init();
    st_eat();
    st_walls();
    st_self();
    st_tail_chase();
    st_reverse();
    st_food_placement();
    st_win();
    st_pause();
    st_grid_consistency();
    st_levels();
    st_render();

    if (g_fails == 0) {
        printf("selftest: %d checks passed\n", g_checks);
        printf("SELFTEST OK\n");
        return 0;
    }

    printf("selftest: %d of %d checks FAILED\n", g_fails, g_checks);
    return 1;
}

/* ---------- 交互式主循环 ---------- */

static int run_play(const options_t *opt)
{
    static game_t g;
    render_opts_t ropts;
    const int slice = 10;
    int elapsed = 0;
    bool quit = false;

    if (!game_init(&g, opt->w, opt->h, opt->seed, opt->level)) {
        fprintf(stderr, "snake: invalid board size\n");
        return 2;
    }

    memset(&ropts, 0, sizeof(ropts));
    render_init();
    input_init();

    while (!quit) {
        key_t k;

        while (!quit && (k = input_poll()) != KEY_NONE) {
            switch (k) {
            case KEY_UP:
            case KEY_DOWN:
            case KEY_LEFT:
            case KEY_RIGHT: {
                dir_t d = (k == KEY_UP) ? DIR_UP
                        : (k == KEY_DOWN) ? DIR_DOWN
                        : (k == KEY_LEFT) ? DIR_LEFT : DIR_RIGHT;
                if (g.state == STATE_READY) game_start(&g);
                (void)game_queue_dir(&g, d);
                break;
            }
            case KEY_PAUSE:
                if (g.state == STATE_READY) game_start(&g);
                else game_toggle_pause(&g);
                break;
            case KEY_ENTER:
                game_start(&g);
                break;
            case KEY_RESTART:
                game_reset(&g);
                game_start(&g);
                elapsed = 0;
                break;
            case KEY_SPEED_1: (void)game_set_level(&g, 1); break;
            case KEY_SPEED_2: (void)game_set_level(&g, 2); break;
            case KEY_SPEED_3: (void)game_set_level(&g, 3); break;
            case KEY_QUIT:
                quit = true;
                break;
            default:
                break;
            }
        }

        render_frame(&g, &ropts);

        if (quit) break;

        input_sleep_ms(slice);
        if (g.state == STATE_RUNNING && render_fits(&g)) {
            elapsed += slice;
            if (elapsed >= game_tick_ms(&g)) {
                elapsed = 0;
                (void)game_step(&g);
            }
        }
    }

    input_cleanup();
    render_cleanup();
    printf("snake: final score %d (best %d)\n", g.score, g.high_score);
    return 0;
}

int main(int argc, char **argv)
{
    options_t opt;
    const char *err = NULL;

    opt.mode = MODE_PLAY;
    opt.w = DEFAULT_BOARD_W;
    opt.h = DEFAULT_BOARD_H;
    opt.level = GAME_DEFAULT_LEVEL;
    opt.seed = (unsigned int)time(NULL);
    opt.demo_seconds = DEMO_DEFAULT_SECONDS;

    if (!parse_args(argc, argv, &opt, &err)) {
        fprintf(stderr, "snake: %s\n", err ? err : "bad arguments");
        print_usage(stderr);
        return 2;
    }

    switch (opt.mode) {
    case MODE_HELP:
        print_usage(stdout);
        return 0;
    case MODE_VERSION:
        printf("snake-c %s\n", SNAKE_VERSION);
        return 0;
    case MODE_SELFTEST:
        return run_selftest();
    case MODE_DEMO:
        return run_demo(&opt);
    case MODE_PLAY:
    default:
        return run_play(&opt);
    }
}
