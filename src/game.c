/*
 * game.c - snake-c 的纯游戏逻辑实现（不依赖终端）。
 */
#include "game.h"

#include <string.h>

/* 难度 -> 每步间隔（毫秒）。下标即 level。 */
static const int k_tick_ms[GAME_LEVEL_MAX + 1] = { 0, 160, 110, 70 };

static const char *const k_level_names[GAME_LEVEL_MAX + 1] = {
    "?", "easy", "normal", "hard"
};

void dir_delta(dir_t d, int *dx, int *dy)
{
    int x = 0;
    int y = 0;

    switch (d) {
    case DIR_UP:    y = -1; break;
    case DIR_DOWN:  y = 1;  break;
    case DIR_LEFT:  x = -1; break;
    case DIR_RIGHT: x = 1;  break;
    default: break;
    }

    if (dx) *dx = x;
    if (dy) *dy = y;
}

bool dir_is_opposite(dir_t a, dir_t b)
{
    return (a == DIR_UP && b == DIR_DOWN) || (a == DIR_DOWN && b == DIR_UP) ||
           (a == DIR_LEFT && b == DIR_RIGHT) || (a == DIR_RIGHT && b == DIR_LEFT);
}

const char *game_state_name(state_t s)
{
    switch (s) {
    case STATE_READY:   return "ready";
    case STATE_RUNNING: return "running";
    case STATE_PAUSED:  return "paused";
    case STATE_OVER:    return "over";
    case STATE_WON:     return "won";
    default:            return "unknown";
    }
}

const char *game_level_name(int level)
{
    if (level < GAME_LEVEL_MIN || level > GAME_LEVEL_MAX) return "?";
    return k_level_names[level];
}

int game_level_from_name(const char *name)
{
    int i;

    if (!name) return 0;
    for (i = GAME_LEVEL_MIN; i <= GAME_LEVEL_MAX; i++) {
        if (strcmp(name, k_level_names[i]) == 0) return i;
    }
    return 0;
}

unsigned int game_rand(game_t *g)
{
    unsigned int x;

    if (!g) return 0u;
    x = g->rng;
    if (x == 0u) x = 0x9E3779B9u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g->rng = x;
    return x;
}

bool game_in_bounds(const game_t *g, int x, int y)
{
    if (!g) return false;
    return x >= 0 && y >= 0 && x < g->w && y < g->h;
}

bool game_set_level(game_t *g, int level)
{
    if (!g) return false;
    if (level < GAME_LEVEL_MIN || level > GAME_LEVEL_MAX) return false;
    g->level = level;
    g->tick_ms = k_tick_ms[level];
    return true;
}

int game_tick_ms(const game_t *g)
{
    return g ? g->tick_ms : 0;
}

bool game_is_over(const game_t *g)
{
    if (!g) return false;
    return g->state == STATE_OVER || g->state == STATE_WON;
}

point_t game_head(const game_t *g)
{
    point_t p;

    p.x = 0;
    p.y = 0;
    if (g && g->len > 0) {
        p.x = g->body[0].x;
        p.y = g->body[0].y;
    }
    return p;
}

int game_free_cells(const game_t *g)
{
    int i;
    int total;
    int free_cells = 0;

    if (!g) return 0;
    total = g->w * g->h;
    for (i = 0; i < total; i++) {
        if (g->grid[i] == 0) free_cells++;
    }
    return free_cells;
}

cell_t game_cell(const game_t *g, int x, int y)
{
    if (!g || !game_in_bounds(g, x, y)) return CELL_EMPTY;
    if (g->grid[y * g->w + x] != 0) {
        return (g->body[0].x == x && g->body[0].y == y) ? CELL_HEAD : CELL_SNAKE;
    }
    if (g->food_valid && g->food.x == x && g->food.y == y) return CELL_FOOD;
    return CELL_EMPTY;
}

bool game_place_food(game_t *g)
{
    int i;
    int total;
    int seen = 0;
    int chosen = -1;

    if (!g) return false;
    total = g->w * g->h;

    /* 蓄水池抽样：一次遍历即可等概率选中一个空格，且不需要额外缓冲区。 */
    for (i = 0; i < total; i++) {
        if (g->grid[i] != 0) continue;
        seen++;
        if ((int)(game_rand(g) % (unsigned int)seen) == 0) chosen = i;
    }

    if (chosen < 0) {
        g->food_valid = false;
        return false;
    }

    g->food.x = chosen % g->w;
    g->food.y = chosen / g->w;
    g->food_valid = true;
    return true;
}

bool game_init(game_t *g, int w, int h, unsigned int seed, int level)
{
    int maxlen;
    int head_x;
    int y;
    int i;

    if (!g) return false;
    if (w < 1 || h < 1 || w > GAME_MAX_W || h > GAME_MAX_H) return false;

    memset(g, 0, sizeof(*g));
    g->w = w;
    g->h = h;
    g->rng = (seed == 0u) ? 0x9E3779B9u : seed;
    g->dir = DIR_RIGHT;
    g->state = STATE_READY;

    if (!game_set_level(g, level)) (void)game_set_level(g, GAME_DEFAULT_LEVEL);

    /* 初始蛇：水平放置，长度 3（棋盘太窄时缩短），头朝右。 */
    maxlen = (w < 3) ? w : 3;
    y = h / 2;
    head_x = w - 1 - (w - maxlen) / 2;

    g->len = maxlen;
    for (i = 0; i < maxlen; i++) {
        int x = head_x - i;
        g->body[i].x = x;
        g->body[i].y = y;
        g->grid[y * w + x] = 1;
    }

    g->food_valid = false;
    if (!game_place_food(g)) g->state = STATE_WON; /* 棋盘一开始就被占满 */

    return true;
}

void game_reset(game_t *g)
{
    int w;
    int h;
    int level;
    int best;
    unsigned int rng;

    if (!g) return;

    w = g->w;
    h = g->h;
    level = g->level;
    best = g->high_score;
    rng = g->rng;

    (void)game_init(g, w, h, rng, level);
    g->high_score = best;
}

void game_start(game_t *g)
{
    if (!g) return;
    if (g->state == STATE_READY || g->state == STATE_PAUSED) g->state = STATE_RUNNING;
}

void game_toggle_pause(game_t *g)
{
    if (!g) return;
    if (g->state == STATE_RUNNING) g->state = STATE_PAUSED;
    else if (g->state == STATE_PAUSED) g->state = STATE_RUNNING;
}

bool game_queue_dir(game_t *g, dir_t d)
{
    dir_t last;

    if (!g) return false;
    if (g->state == STATE_OVER || g->state == STATE_WON) return false;
    if (g->qlen >= GAME_INPUT_QUEUE) return false;

    /* 与「队列中最后一个方向」比较：连续两次按键也绕不过反向检查。 */
    last = (g->qlen > 0) ? g->queue[g->qlen - 1] : g->dir;
    if (d == last || dir_is_opposite(d, last)) return false;

    g->queue[g->qlen++] = d;
    return true;
}

bool game_set_snake(game_t *g, const point_t *pts, int len, dir_t dir)
{
    int i;
    int j;

    if (!g || !pts) return false;
    if (len < 1 || len > g->w * g->h) return false;

    /* 先整体校验：越界或自重叠都视为非法布局。 */
    for (i = 0; i < len; i++) {
        if (!game_in_bounds(g, pts[i].x, pts[i].y)) return false;
        for (j = 0; j < i; j++) {
            if (pts[j].x == pts[i].x && pts[j].y == pts[i].y) return false;
        }
    }

    memset(g->grid, 0, sizeof(g->grid));
    for (i = 0; i < len; i++) {
        g->body[i] = pts[i];
        g->grid[pts[i].y * g->w + pts[i].x] = 1;
    }
    g->len = len;
    g->dir = dir;
    g->qlen = 0;

    if (g->food_valid && g->grid[g->food.y * g->w + g->food.x] != 0) {
        g->food_valid = false;
    }
    return true;
}

bool game_set_food(game_t *g, point_t p)
{
    if (!g) return false;
    if (!game_in_bounds(g, p.x, p.y)) return false;
    if (g->grid[p.y * g->w + p.x] != 0) return false; /* 食物不能放在蛇身上 */

    g->food = p;
    g->food_valid = true;
    return true;
}

step_t game_step(game_t *g)
{
    point_t head;
    point_t next;
    point_t tail;
    int dx = 0;
    int dy = 0;
    int idx;
    bool will_grow;
    bool blocked;

    if (!g) return STEP_NONE;
    if (g->state != STATE_RUNNING) return STEP_NONE;

    /* 取出一次转向；反向在入队时已被过滤，这里再兜底一次。 */
    if (g->qlen > 0) {
        dir_t d = g->queue[0];
        int i;
        for (i = 1; i < g->qlen; i++) g->queue[i - 1] = g->queue[i];
        g->qlen--;
        if (!dir_is_opposite(d, g->dir)) g->dir = d;
    }

    head = g->body[0];
    dir_delta(g->dir, &dx, &dy);
    next.x = head.x + dx;
    next.y = head.y + dy;
    g->steps++;

    if (!game_in_bounds(g, next.x, next.y)) {
        g->state = STATE_OVER;
        return STEP_DIED_WALL;
    }

    will_grow = g->food_valid && next.x == g->food.x && next.y == g->food.y;
    tail = g->body[g->len - 1];
    idx = next.y * g->w + next.x;
    blocked = (g->grid[idx] != 0);

    /* 不进食时尾巴会先移走，所以「追着尾巴走」不算撞到自己；
     * 进食时尾巴不动，任何被占用的格子都是致命的。 */
    if (blocked && !will_grow && !(next.x == tail.x && next.y == tail.y)) {
        g->state = STATE_OVER;
        return STEP_DIED_SELF;
    }
    if (blocked && will_grow) {
        g->state = STATE_OVER;
        return STEP_DIED_SELF;
    }

    if (will_grow) {
        if (g->len < g->w * g->h) {
            memmove(&g->body[1], &g->body[0], sizeof(point_t) * (size_t)g->len);
            g->len++;
        }
        g->body[0] = next;
        g->grid[idx] = 1;
        g->score += GAME_SCORE_PER_FOOD;
        g->eaten++;
        if (g->score > g->high_score) g->high_score = g->score;
        g->food_valid = false;

        if (!game_place_food(g)) {
            g->state = STATE_WON; /* 吃掉了最后一个空格：通关 */
            return STEP_WON;
        }
        return STEP_ATE;
    }

    g->grid[tail.y * g->w + tail.x] = 0;
    if (g->len > 1) {
        memmove(&g->body[1], &g->body[0], sizeof(point_t) * (size_t)(g->len - 1));
    }
    g->body[0] = next;
    g->grid[idx] = 1;
    return STEP_MOVED;
}
