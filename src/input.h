/*
 * input.h - 跨平台非阻塞键盘输入。
 *
 * Windows: <conio.h> 的 _kbhit() / _getch()
 * POSIX  : termios 原始模式 + select() 轮询
 */
#ifndef SNAKE_INPUT_H
#define SNAKE_INPUT_H

#include <stdbool.h>

typedef enum {
    KEY_NONE = 0,
    KEY_UP,
    KEY_DOWN,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_PAUSE,
    KEY_RESTART,
    KEY_QUIT,
    KEY_SPEED_1,
    KEY_SPEED_2,
    KEY_SPEED_3,
    KEY_ENTER
} key_t;

/* 进入非阻塞 / 无回显模式。失败时保持原样（仍然不会阻塞读取）。 */
void input_init(void);

/* 恢复终端原始设置。 */
void input_cleanup(void);

/* 非阻塞读取一个按键；没有输入时返回 KEY_NONE。 */
key_t input_poll(void);

/* 休眠若干毫秒。 */
void input_sleep_ms(int ms);

#endif /* SNAKE_INPUT_H */
