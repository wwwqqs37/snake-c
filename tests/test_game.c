/*
 * test_game.c - game 逻辑单元测试（纯逻辑，不需要终端）。
 *
 * 覆盖：棋盘边界、蛇长度为 1、连续反向输入、食物不会生成在蛇身上、
 * 满盘判定、撞自己、状态机、网格一致性等。
 */
#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "test_util.h"

/* game_t 约 14KB，放静态区避免撑爆栈。 */
static game_t g;

static void t_pt(point_t *p, int x, int y)
{
    p->x = x;
    p->y = y;
}

/* 测试用的「不会立刻死」方向选择器：用于长时间随机游走。 */
static dir_t safe_dir(const game_t *gm)
{
    point_t head = gm->body[0];
    point_t tail = gm->body[gm->len - 1];
    int i;

    for (i = 0; i < 4; i++) {
        dir_t d = (dir_t)i;
        int dx = 0;
        int dy = 0;
        int nx;
        int ny;

        if (dir_is_opposite(d, gm->dir)) continue;
        dir_delta(d, &dx, &dy);
        nx = head.x + dx;
        ny = head.y + dy;

        if (!game_in_bounds(gm, nx, ny)) continue;
        if (gm->grid[ny * gm->w + nx] != 0) {
            bool will_eat = gm->food_valid && nx == gm->food.x && ny == gm->food.y;
            if (will_eat || !(nx == tail.x && ny == tail.y)) continue;
        }
        return d;
    }
    return gm->dir;
}

static void test_helpers(void)
{
    int dx = 0;
    int dy = 0;

    t_section("direction helpers");

    dir_delta(DIR_UP, &dx, &dy);
    CHECK(dx == 0 && dy == -1);
    dir_delta(DIR_DOWN, &dx, &dy);
    CHECK(dx == 0 && dy == 1);
    dir_delta(DIR_LEFT, &dx, &dy);
    CHECK(dx == -1 && dy == 0);
    dir_delta(DIR_RIGHT, &dx, &dy);
    CHECK(dx == 1 && dy == 0);
    dir_delta(DIR_UP, NULL, NULL); /* 允许空指针 */

    CHECK(dir_is_opposite(DIR_UP, DIR_DOWN));
    CHECK(dir_is_opposite(DIR_DOWN, DIR_UP));
    CHECK(dir_is_opposite(DIR_LEFT, DIR_RIGHT));
    CHECK(dir_is_opposite(DIR_RIGHT, DIR_LEFT));
    CHECK(!dir_is_opposite(DIR_UP, DIR_LEFT));
    CHECK(!dir_is_opposite(DIR_UP, DIR_UP));
}

static void test_init(void)
{
    t_section("init and board sizes");

    CHECK(game_init(&g, 24, 14, 1u, 2));
    CHECK_EQ(g.w, 24);
    CHECK_EQ(g.h, 14);
    CHECK_EQ(g.len, 3);
    CHECK(g.state == STATE_READY);
    CHECK(g.dir == DIR_RIGHT);
    CHECK(g.food_valid);
    CHECK(game_in_bounds(&g, g.food.x, g.food.y));
    CHECK(game_cell(&g, g.food.x, g.food.y) == CELL_FOOD);
    CHECK(game_cell(&g, game_head(&g).x, game_head(&g).y) == CELL_HEAD);
    CHECK_EQ(game_free_cells(&g), 24 * 14 - 3);

    /* 1x1：蛇一出生就占满棋盘 */
    CHECK(game_init(&g, 1, 1, 1u, 2));
    CHECK_EQ(g.len, 1);
    CHECK(!g.food_valid);
    CHECK(g.state == STATE_WON);

    /* 蛇长受棋盘宽度限制 */
    CHECK(game_init(&g, 2, 5, 1u, 2));
    CHECK_EQ(g.len, 2);
    CHECK(game_in_bounds(&g, game_head(&g).x, game_head(&g).y));

    /* 最大棋盘 */
    CHECK(game_init(&g, GAME_MAX_W, GAME_MAX_H, 1u, 2));
    CHECK_EQ(g.len, 3);
    CHECK_EQ(game_free_cells(&g), GAME_MAX_CELLS - 3);

    /* 非法尺寸 */
    CHECK(!game_init(&g, 0, 5, 1u, 2));
    CHECK(!game_init(&g, 5, 0, 1u, 2));
    CHECK(!game_init(&g, -3, 5, 1u, 2));
    CHECK(!game_init(&g, GAME_MAX_W + 1, 5, 1u, 2));
    CHECK(!game_init(&g, 5, GAME_MAX_H + 1, 1u, 2));
    CHECK(!game_init(NULL, 5, 5, 1u, 2));

    /* 蛇身必须全部在界内 */
    CHECK(game_init(&g, 7, 3, 9u, 2));
    {
        int i;
        for (i = 0; i < g.len; i++) {
            CHECK(game_in_bounds(&g, g.body[i].x, g.body[i].y));
        }
    }
}

static void test_seed(void)
{
    point_t a[4];
    point_t b[4];
    point_t c[4];
    int i;

    t_section("seeded food is deterministic");

    CHECK(game_init(&g, 10, 10, 4242u, 2));
    for (i = 0; i < 4; i++) {
        CHECK(game_place_food(&g));
        a[i] = g.food;
    }

    CHECK(game_init(&g, 10, 10, 4242u, 2));
    for (i = 0; i < 4; i++) {
        CHECK(game_place_food(&g));
        b[i] = g.food;
    }

    for (i = 0; i < 4; i++) {
        CHECK(a[i].x == b[i].x && a[i].y == b[i].y);
    }

    CHECK(game_init(&g, 10, 10, 1u, 2));
    for (i = 0; i < 4; i++) {
        CHECK(game_place_food(&g));
        c[i] = g.food;
    }
    CHECK(!(a[0].x == c[0].x && a[0].y == c[0].y &&
            a[1].x == c[1].x && a[1].y == c[1].y));
}

static void test_bounds(void)
{
    static const point_t pos[4] = { {5, 0}, {5, 9}, {0, 5}, {9, 5} };
    static const dir_t dirs[4] = { DIR_UP, DIR_DOWN, DIR_LEFT, DIR_RIGHT };
    point_t body[1];
    point_t food;
    int d;

    t_section("board bounds");

    for (d = 0; d < 4; d++) {
        CHECK(game_init(&g, 10, 10, 7u, 2));
        body[0] = pos[d];
        CHECK(game_set_snake(&g, body, 1, dirs[d]));
        game_start(&g);

        CHECK(game_step(&g) == STEP_DIED_WALL);
        CHECK(g.state == STATE_OVER);
        CHECK(game_is_over(&g));
        CHECK(game_step(&g) == STEP_NONE); /* 结束后冻结 */
    }

    /* 贴着最后一列走是安全的，再走一步才越界 */
    CHECK(game_init(&g, 10, 10, 7u, 2));
    t_pt(&body[0], 8, 5);
    CHECK(game_set_snake(&g, body, 1, DIR_RIGHT));
    t_pt(&food, 0, 0);
    CHECK(game_set_food(&g, food));
    game_start(&g);

    CHECK(game_step(&g) == STEP_MOVED);
    CHECK_EQ(game_head(&g).x, 9);
    CHECK(game_in_bounds(&g, game_head(&g).x, game_head(&g).y));
    CHECK(game_step(&g) == STEP_DIED_WALL);

    /* 四个角：朝外走立刻越界 */
    {
        static const point_t corner[4] = { {0, 0}, {9, 0}, {0, 9}, {9, 9} };
        static const dir_t out[4] = { DIR_UP, DIR_RIGHT, DIR_LEFT, DIR_DOWN };

        for (d = 0; d < 4; d++) {
            CHECK(game_init(&g, 10, 10, 7u, 2));
            body[0] = corner[d];
            CHECK(game_set_snake(&g, body, 1, out[d]));
            game_start(&g);
            CHECK(game_step(&g) == STEP_DIED_WALL);
        }
    }
}

static void test_len_one(void)
{
    static const dir_t dirs[4] = { DIR_UP, DIR_DOWN, DIR_LEFT, DIR_RIGHT };
    point_t body[1];
    point_t food;
    int d;

    t_section("snake length 1");

    for (d = 0; d < 4; d++) {
        CHECK(game_init(&g, 9, 9, 5u, 2));
        t_pt(&body[0], 4, 4);
        CHECK(game_set_snake(&g, body, 1, dirs[d]));
        t_pt(&food, 0, 0);
        CHECK(game_set_food(&g, food));
        game_start(&g);

        CHECK(game_step(&g) == STEP_MOVED);
        CHECK_EQ(g.len, 1);
        CHECK(g.state == STATE_RUNNING);
    }

    /* 长度为 1 时吃到食物：长到 2 */
    CHECK(game_init(&g, 9, 9, 5u, 2));
    t_pt(&body[0], 4, 4);
    CHECK(game_set_snake(&g, body, 1, DIR_RIGHT));
    t_pt(&food, 5, 4);
    CHECK(game_set_food(&g, food));
    game_start(&g);

    CHECK(game_step(&g) == STEP_ATE);
    CHECK_EQ(g.len, 2);
    CHECK_EQ(g.score, GAME_SCORE_PER_FOOD);
    CHECK_EQ(g.eaten, 1);
    CHECK(g.food_valid);
    CHECK(game_head(&g).x == 5 && game_head(&g).y == 4);
}

static void test_reverse(void)
{
    point_t body[3];
    point_t food;

    t_section("consecutive reverse input");

    CHECK(game_init(&g, 12, 12, 3u, 2));
    t_pt(&body[0], 6, 6);
    t_pt(&body[1], 5, 6);
    t_pt(&body[2], 4, 6);
    CHECK(game_set_snake(&g, body, 3, DIR_RIGHT));
    t_pt(&food, 0, 0);
    CHECK(game_set_food(&g, food));

    /* 直接反向、重复反向、同方向：全部被忽略 */
    CHECK(!game_queue_dir(&g, DIR_LEFT));
    CHECK(!game_queue_dir(&g, DIR_LEFT));
    CHECK(!game_queue_dir(&g, DIR_RIGHT));
    CHECK_EQ(g.qlen, 0);

    game_start(&g);
    CHECK(game_step(&g) == STEP_MOVED);
    CHECK(g.dir == DIR_RIGHT);
    CHECK_EQ(g.len, 3);

    /* 「上 + 下」：第二个相对队尾方向是反向，必须被忽略 */
    CHECK(game_queue_dir(&g, DIR_UP));
    CHECK(!game_queue_dir(&g, DIR_DOWN));
    CHECK_EQ(g.qlen, 1);
    CHECK(game_step(&g) == STEP_MOVED);
    CHECK(g.dir == DIR_UP);

    /* 队列缓存两次转向，按顺序生效；第三次因为队列已满被丢弃 */
    CHECK(game_queue_dir(&g, DIR_LEFT));
    CHECK(game_queue_dir(&g, DIR_DOWN));
    CHECK(!game_queue_dir(&g, DIR_RIGHT));
    CHECK_EQ(g.qlen, 2);

    CHECK(game_step(&g) == STEP_MOVED);
    CHECK(g.dir == DIR_LEFT);
    CHECK(game_step(&g) == STEP_MOVED);
    CHECK(g.dir == DIR_DOWN);
    CHECK(g.state == STATE_RUNNING);
    CHECK_EQ(g.len, 3);
    CHECK_EQ(g.qlen, 0);
}

static void test_food(void)
{
    point_t body[2];
    point_t p;
    int i;

    t_section("food never spawns on the snake");

    /* 4x1 棋盘，蛇占 2 格：食物只能出现在剩下 2 格里 */
    CHECK(game_init(&g, 4, 1, 42u, 2));
    t_pt(&body[0], 0, 0);
    t_pt(&body[1], 1, 0);
    CHECK(game_set_snake(&g, body, 2, DIR_RIGHT));

    for (i = 0; i < 500; i++) {
        CHECK(game_place_food(&g));
        CHECK(g.food_valid);
        CHECK(game_in_bounds(&g, g.food.x, g.food.y));
        CHECK(g.food.x >= 2);
        CHECK(game_cell(&g, g.food.x, g.food.y) == CELL_FOOD);
        CHECK(g.grid[g.food.y * g.w + g.food.x] == 0);
    }

    /* 满盘：没有空格可放 */
    CHECK(game_init(&g, 2, 1, 42u, 2));
    CHECK(game_set_snake(&g, body, 2, DIR_RIGHT));
    CHECK(!game_place_food(&g));
    CHECK(!g.food_valid);

    /* set_food 的校验：不能越界，也不能压在蛇身上 */
    CHECK(game_init(&g, 6, 6, 42u, 2));
    t_pt(&body[0], 2, 2);
    t_pt(&body[1], 2, 3);
    CHECK(game_set_snake(&g, body, 2, DIR_RIGHT));

    t_pt(&p, 2, 2);
    CHECK(!game_set_food(&g, p));
    t_pt(&p, 2, 3);
    CHECK(!game_set_food(&g, p));
    t_pt(&p, 6, 0);
    CHECK(!game_set_food(&g, p));
    t_pt(&p, -1, 0);
    CHECK(!game_set_food(&g, p));
    t_pt(&p, 5, 5);
    CHECK(game_set_food(&g, p));
    CHECK(g.food_valid);
    CHECK(game_cell(&g, 5, 5) == CELL_FOOD);
}

static void test_full_board(void)
{
    point_t body[3];
    point_t food;

    t_section("full board detection");

    /* 2x2：蛇长 3，只剩 (1,0) 一格，食物就在那里 */
    CHECK(game_init(&g, 2, 2, 11u, 2));
    t_pt(&body[0], 0, 0);
    t_pt(&body[1], 0, 1);
    t_pt(&body[2], 1, 1);
    CHECK(game_set_snake(&g, body, 3, DIR_RIGHT));
    t_pt(&food, 1, 0);
    CHECK(game_set_food(&g, food));
    CHECK_EQ(game_free_cells(&g), 1);

    game_start(&g);
    CHECK(game_step(&g) == STEP_WON);
    CHECK(g.state == STATE_WON);
    CHECK(game_is_over(&g));
    CHECK_EQ(g.len, 4);
    CHECK(!g.food_valid);
    CHECK_EQ(game_free_cells(&g), 0);
    CHECK(game_step(&g) == STEP_NONE);

    /* 一开始就满盘：初始化即通关 */
    CHECK(game_init(&g, 3, 1, 11u, 2));
    CHECK(g.state == STATE_WON);
    CHECK(!g.food_valid);
}

static void test_self(void)
{
    point_t body[6];
    point_t food;

    t_section("self collision");

    /* 头 (5,5) 向右会撞上第 4 节（非尾巴）：必须判死 */
    t_pt(&body[0], 5, 5);
    t_pt(&body[1], 5, 6);
    t_pt(&body[2], 6, 6);
    t_pt(&body[3], 6, 5);
    t_pt(&body[4], 6, 4);
    t_pt(&body[5], 5, 4);

    CHECK(game_init(&g, 12, 12, 5u, 2));
    CHECK(game_set_snake(&g, body, 6, DIR_RIGHT));
    t_pt(&food, 0, 0);
    CHECK(game_set_food(&g, food));
    game_start(&g);

    CHECK(game_step(&g) == STEP_DIED_SELF);
    CHECK(g.state == STATE_OVER);
    CHECK(game_step(&g) == STEP_NONE);

    /* 追着尾巴走是安全的：尾巴本步会移走 */
    t_pt(&body[0], 5, 5);
    t_pt(&body[1], 5, 6);
    t_pt(&body[2], 6, 6);
    t_pt(&body[3], 6, 5);

    CHECK(game_init(&g, 12, 12, 5u, 2));
    CHECK(game_set_snake(&g, body, 4, DIR_RIGHT));
    t_pt(&food, 0, 0);
    CHECK(game_set_food(&g, food));
    game_start(&g);

    CHECK(game_step(&g) == STEP_MOVED);
    CHECK(g.state == STATE_RUNNING);
    CHECK_EQ(g.len, 4);

    /* 白盒：把食物强行放到尾巴上（进食时尾巴不动），必须判死 */
    CHECK(game_init(&g, 12, 12, 5u, 2));
    CHECK(game_set_snake(&g, body, 4, DIR_RIGHT));
    g.food.x = 6;
    g.food.y = 5;
    g.food_valid = true;
    game_start(&g);

    CHECK(game_step(&g) == STEP_DIED_SELF);
    CHECK(g.state == STATE_OVER);
}

static void test_states(void)
{
    point_t head0;
    point_t body[1];
    point_t food;

    t_section("state machine");

    CHECK(game_init(&g, 10, 10, 21u, 2));
    head0 = game_head(&g);
    CHECK(g.state == STATE_READY);
    CHECK(game_step(&g) == STEP_NONE); /* READY 不移动 */
    CHECK(game_head(&g).x == head0.x && game_head(&g).y == head0.y);

    game_start(&g);
    CHECK(g.state == STATE_RUNNING);
    game_toggle_pause(&g);
    CHECK(g.state == STATE_PAUSED);
    CHECK(game_step(&g) == STEP_NONE);
    game_start(&g);
    CHECK(g.state == STATE_RUNNING);
    game_toggle_pause(&g);
    CHECK(g.state == STATE_PAUSED);
    game_toggle_pause(&g);
    CHECK(g.state == STATE_RUNNING);

    /* 结束后不再接受转向 */
    CHECK(game_init(&g, 4, 4, 21u, 2));
    t_pt(&body[0], 3, 0);
    CHECK(game_set_snake(&g, body, 1, DIR_RIGHT));
    t_pt(&food, 0, 3);
    CHECK(game_set_food(&g, food));
    game_start(&g);
    CHECK(game_step(&g) == STEP_DIED_WALL);
    CHECK(!game_queue_dir(&g, DIR_UP));

    /* reset 保留最高分、尺寸与难度 */
    CHECK(game_init(&g, 10, 8, 21u, 3));
    g.high_score = 120;
    game_reset(&g);
    CHECK_EQ(g.high_score, 120);
    CHECK_EQ(g.w, 10);
    CHECK_EQ(g.h, 8);
    CHECK_EQ(g.level, 3);
    CHECK(g.state == STATE_READY);
    CHECK_EQ(g.score, 0);
    CHECK_EQ(g.len, 3);
    CHECK(g.food_valid);
}

static void test_levels(void)
{
    int easy;
    int normal;
    int hard;

    t_section("levels and speed");

    CHECK(game_init(&g, 10, 10, 1u, 0));
    CHECK_EQ(g.level, GAME_DEFAULT_LEVEL);

    CHECK(game_set_level(&g, 1));
    easy = game_tick_ms(&g);
    CHECK(game_set_level(&g, 2));
    normal = game_tick_ms(&g);
    CHECK(game_set_level(&g, 3));
    hard = game_tick_ms(&g);

    CHECK(easy > normal && normal > hard);
    CHECK(hard > 0);
    CHECK(!game_set_level(&g, 0));
    CHECK(!game_set_level(&g, 4));
    CHECK(!game_set_level(NULL, 2));

    CHECK_EQ(game_level_from_name("easy"), 1);
    CHECK_EQ(game_level_from_name("normal"), 2);
    CHECK_EQ(game_level_from_name("hard"), 3);
    CHECK_EQ(game_level_from_name("fast"), 0);
    CHECK_EQ(game_level_from_name(NULL), 0);
    CHECK(game_level_name(1) != NULL);
    CHECK(game_level_name(9) != NULL);
    CHECK(game_state_name(STATE_RUNNING) != NULL);
}

static void test_set_snake(void)
{
    point_t body[3];

    t_section("set_snake validation");

    CHECK(game_init(&g, 6, 6, 1u, 2));
    t_pt(&body[0], 1, 1);
    t_pt(&body[1], 1, 2);
    t_pt(&body[2], 1, 3);
    CHECK(game_set_snake(&g, body, 3, DIR_DOWN));
    CHECK_EQ(g.len, 3);
    CHECK(game_cell(&g, 1, 1) == CELL_HEAD);
    CHECK(game_cell(&g, 1, 3) == CELL_SNAKE);
    CHECK(game_cell(&g, 0, 0) == CELL_EMPTY);

    /* 越界 */
    t_pt(&body[0], 6, 1);
    CHECK(!game_set_snake(&g, body, 3, DIR_DOWN));
    /* 自重叠 */
    t_pt(&body[0], 1, 1);
    t_pt(&body[1], 1, 1);
    CHECK(!game_set_snake(&g, body, 3, DIR_DOWN));
    /* 长度非法 */
    CHECK(!game_set_snake(&g, body, 0, DIR_DOWN));
    CHECK(!game_set_snake(&g, body, 37, DIR_DOWN));
    CHECK(!game_set_snake(NULL, body, 3, DIR_DOWN));
    CHECK(!game_set_snake(&g, NULL, 3, DIR_DOWN));

    /* 非法调用不应破坏已有状态 */
    CHECK_EQ(g.len, 3);
    CHECK(game_cell(&g, 1, 1) == CELL_HEAD);
}

static void test_invariants(void)
{
    int round;
    int i;
    int x;
    int y;
    int marked;

    t_section("grid invariants after many steps");

    for (round = 0; round < 20; round++) {
        CHECK(game_init(&g, 14, 9, 1000u + (unsigned int)round, 3));
        game_start(&g);

        for (i = 0; i < 300 && !game_is_over(&g); i++) {
            (void)game_queue_dir(&g, safe_dir(&g));
            (void)game_step(&g);

            marked = 0;
            for (y = 0; y < g.h; y++) {
                for (x = 0; x < g.w; x++) {
                    if (g.grid[y * g.w + x] != 0) marked++;
                }
            }
            if (marked != g.len) {
                CHECK_EQ(marked, g.len);
                break;
            }
        }

        marked = 0;
        for (y = 0; y < g.h; y++) {
            for (x = 0; x < g.w; x++) {
                if (g.grid[y * g.w + x] != 0) marked++;
            }
        }
        CHECK_EQ(marked, g.len);
        CHECK_EQ(game_free_cells(&g), g.w * g.h - g.len);

        for (i = 0; i < g.len; i++) {
            CHECK(game_in_bounds(&g, g.body[i].x, g.body[i].y));
            CHECK(g.grid[g.body[i].y * g.w + g.body[i].x] != 0);
        }

        if (g.food_valid) {
            CHECK(game_in_bounds(&g, g.food.x, g.food.y));
            CHECK(g.grid[g.food.y * g.w + g.food.x] == 0);
        }
    }
}

int main(void)
{
    printf("test_game: game logic\n");

    test_helpers();
    test_init();
    test_seed();
    test_bounds();
    test_len_one();
    test_reverse();
    test_food();
    test_full_board();
    test_self();
    test_states();
    test_levels();
    test_set_snake();
    test_invariants();

    return t_summary("test_game");
}
