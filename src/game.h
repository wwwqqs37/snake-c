/*
 * game.h - snake-c 的纯游戏逻辑。
 *
 * 这里没有任何终端 / 操作系统依赖：蛇的移动、吃食物、碰撞判定、随机食物、
 * 状态机与输入队列都在本文件对应的 game.c 中实现，因此可以在单元测试和
 * --selftest 里脱离终端直接驱动。
 */
#ifndef SNAKE_GAME_H
#define SNAKE_GAME_H

#include <stdbool.h>

/* 棋盘尺寸上限（同时也是蛇身数组与占用网格的容量） */
#define GAME_MAX_W 48
#define GAME_MAX_H 32
#define GAME_MAX_CELLS (GAME_MAX_W * GAME_MAX_H)

/* 输入队列长度：允许在一帧内缓存两次转向 */
#define GAME_INPUT_QUEUE 2

#define GAME_SCORE_PER_FOOD 10
#define GAME_LEVEL_MIN 1
#define GAME_LEVEL_MAX 3
#define GAME_DEFAULT_LEVEL 2

typedef enum { DIR_UP = 0, DIR_DOWN, DIR_LEFT, DIR_RIGHT } dir_t;

typedef enum {
    STATE_READY = 0,   /* 等待第一次按键 */
    STATE_RUNNING,
    STATE_PAUSED,
    STATE_OVER,        /* 撞墙或撞到自己 */
    STATE_WON          /* 棋盘被蛇占满 */
} state_t;

typedef enum {
    STEP_NONE = 0,     /* 没有处于运行状态，什么都没发生 */
    STEP_MOVED,
    STEP_ATE,
    STEP_DIED_WALL,
    STEP_DIED_SELF,
    STEP_WON
} step_t;

typedef enum { CELL_EMPTY = 0, CELL_SNAKE, CELL_HEAD, CELL_FOOD } cell_t;

typedef struct {
    int x;
    int y;
} point_t;

typedef struct {
    int w;
    int h;
    int len;                          /* 蛇长，body[0] 是头 */
    point_t body[GAME_MAX_CELLS];     /* 蛇身，body[len-1] 是尾巴 */
    unsigned char grid[GAME_MAX_CELLS]; /* 1 表示该格被蛇占用 */
    point_t food;
    bool food_valid;                  /* 棋盘被占满时为 false */
    dir_t dir;                        /* 当前前进方向 */
    dir_t queue[GAME_INPUT_QUEUE];    /* 待生效的转向 */
    int qlen;
    int score;
    int high_score;
    int eaten;
    int steps;
    int level;                        /* 1=简单 2=普通 3=困难 */
    int tick_ms;                      /* 每步间隔毫秒 */
    state_t state;
    unsigned int rng;                 /* xorshift32 状态，非 0 */
} game_t;

/* 初始化一局新游戏。w/h 需在 1..GAME_MAX_W / 1..GAME_MAX_H 内。
 * level 传 0 表示使用默认难度。失败返回 false。 */
bool game_init(game_t *g, int w, int h, unsigned int seed, int level);

/* 重新开始：保留棋盘尺寸、难度、最高分与随机数状态。 */
void game_reset(game_t *g);

bool game_set_level(game_t *g, int level);
int game_tick_ms(const game_t *g);

void game_start(game_t *g);        /* READY / PAUSED -> RUNNING */
void game_toggle_pause(game_t *g); /* RUNNING <-> PAUSED */

/* 把一次转向放入队列。与当前方向相同或相反的输入会被忽略并返回 false；
 * 队列已满时也返回 false。 */
bool game_queue_dir(game_t *g, dir_t d);

/* 前进一格并返回这一步的结果。 */
step_t game_step(game_t *g);

/* 在空格中随机放一个食物。没有空格时返回 false（并清除食物）。 */
bool game_place_food(game_t *g);

/* 测试 / 调试用：直接摆蛇（body[0] 为头）与食物。 */
bool game_set_snake(game_t *g, const point_t *pts, int len, dir_t dir);
bool game_set_food(game_t *g, point_t p);

cell_t game_cell(const game_t *g, int x, int y);
bool game_in_bounds(const game_t *g, int x, int y);
bool game_is_over(const game_t *g);
int game_free_cells(const game_t *g);  /* 未被蛇占用的格子数 */
point_t game_head(const game_t *g);

unsigned int game_rand(game_t *g);

bool dir_is_opposite(dir_t a, dir_t b);
void dir_delta(dir_t d, int *dx, int *dy);

const char *game_state_name(state_t s);
const char *game_level_name(int level);
int game_level_from_name(const char *name); /* 未知名字返回 0 */

#endif /* SNAKE_GAME_H */
