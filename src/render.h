/*
 * render.h - ANSI 彩色渲染（Windows 终端 + POSIX 终端）。
 */
#ifndef SNAKE_RENDER_H
#define SNAKE_RENDER_H

#include <stdbool.h>
#include <stdio.h>

#include "game.h"

typedef struct {
    const char *message; /* 状态行文本，NULL 时使用状态默认文案 */
    bool force;          /* 终端过小时仍然强制绘制棋盘 */
} render_opts_t;

/* 输出回调：设置后所有输出都交给回调（测试用），传 NULL 恢复为 FILE* 输出。 */
typedef void (*render_sink_fn)(const char *data, size_t len, void *user);

/* 输出目标，默认 stdout。测试通常改用 render_set_sink() 抓取输出。 */
void render_set_stream(FILE *out);
FILE *render_stream(void);

void render_set_sink(render_sink_fn fn, void *user);

/* 当前输出是否是终端。 */
bool render_is_tty(void);

/* 初始化：Windows 上打开 VT 序列支持，隐藏光标并清屏。 */
void render_init(void);

/* 复原：显示光标、复位颜色。 */
void render_cleanup(void);

/* 读取终端尺寸，失败返回 false。 */
bool render_size(int *cols, int *rows);

/* 终端是否足够容纳棋盘。无法探测尺寸时返回 true（放行）。 */
bool render_fits(const game_t *g);

/* 绘制一整帧（棋盘 + 状态行）。 */
void render_frame(const game_t *g, const render_opts_t *opts);

/* 在当前光标位置输出一行普通文本。 */
void render_note(const char *text);

#endif /* SNAKE_RENDER_H */
