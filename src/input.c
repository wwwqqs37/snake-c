/*
 * input.c - 跨平台非阻塞键盘输入实现。
 */
#define _POSIX_C_SOURCE 200809L

#include "input.h"

#include <stdbool.h>

/* 平台无关的按键映射：方向键与 WASD 都支持。 */
static key_t map_char(int c)
{
    switch (c) {
    case 'w': case 'W': return KEY_UP;
    case 's': case 'S': return KEY_DOWN;
    case 'a': case 'A': return KEY_LEFT;
    case 'd': case 'D': return KEY_RIGHT;
    case ' ': case 'p': case 'P': return KEY_PAUSE;
    case 'r': case 'R': return KEY_RESTART;
    case 'q': case 'Q': case 27: case 3: return KEY_QUIT; /* ESC / Ctrl+C */
    case '1': return KEY_SPEED_1;
    case '2': return KEY_SPEED_2;
    case '3': return KEY_SPEED_3;
    case '\r': case '\n': return KEY_ENTER;
    default: return KEY_NONE;
    }
}

#ifdef _WIN32
/* ---------------- Windows: conio ---------------- */

#include <conio.h>
#include <windows.h>

static bool g_active = false;

void input_init(void)
{
    g_active = true;
}

void input_cleanup(void)
{
    g_active = false;
}

key_t input_poll(void)
{
    int c;

    if (!g_active) return KEY_NONE;
    if (!_kbhit()) return KEY_NONE;

    c = _getch();
    if (c == 0 || c == 224) { /* 方向键等扩展键：再读一个扫描码 */
        int c2 = _getch();
        switch (c2) {
        case 72: return KEY_UP;
        case 80: return KEY_DOWN;
        case 75: return KEY_LEFT;
        case 77: return KEY_RIGHT;
        default: return KEY_NONE;
        }
    }
    return map_char(c);
}

void input_sleep_ms(int ms)
{
    if (ms > 0) Sleep((DWORD)ms);
}

#else
/* ---------------- POSIX: termios + select ---------------- */

#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/select.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

static struct termios g_orig;
static bool g_saved = false;
static bool g_active = false;

static void input_restore(void)
{
    if (g_saved) {
        (void)tcsetattr(STDIN_FILENO, TCSANOW, &g_orig);
        g_saved = false;
    }
}

/* Ctrl+C 时先还原终端，再按默认方式退出，避免留下无回显的终端。 */
static void input_on_sigint(int sig)
{
    (void)sig;
    input_restore();
    g_active = false;
    signal(SIGINT, SIG_DFL);
    raise(SIGINT);
}

void input_init(void)
{
    struct termios raw;

    if (g_active) return;

    if (tcgetattr(STDIN_FILENO, &g_orig) == 0) {
        raw = g_orig;
        raw.c_lflag &= (tcflag_t)~(ICANON | ECHO);
        raw.c_cc[VMIN] = 0;
        raw.c_cc[VTIME] = 0;
        if (tcsetattr(STDIN_FILENO, TCSANOW, &raw) == 0) {
            g_saved = true;
            (void)atexit(input_restore);
            (void)signal(SIGINT, input_on_sigint);
        }
    }
    g_active = true;
}

void input_cleanup(void)
{
    input_restore();
    g_active = false;
}

static bool wait_readable(int timeout_ms)
{
    fd_set fds;
    struct timeval tv;
    int r;

    FD_ZERO(&fds);
    FD_SET(STDIN_FILENO, &fds);
    tv.tv_sec = timeout_ms / 1000;
    tv.tv_usec = (long)(timeout_ms % 1000) * 1000L;

    r = select(STDIN_FILENO + 1, &fds, NULL, NULL, &tv);
    return r > 0 && FD_ISSET(STDIN_FILENO, &fds);
}

static int read_byte(void)
{
    unsigned char c;
    ssize_t n = read(STDIN_FILENO, &c, 1);

    if (n == 1) return (int)c;
    return -1;
}

key_t input_poll(void)
{
    int c;

    if (!g_active) return KEY_NONE;
    if (!wait_readable(0)) return KEY_NONE;

    c = read_byte();
    if (c < 0) return KEY_NONE;

    if (c == 27) { /* ESC 或方向键转义序列 */
        int c1;
        int c2;

        if (!wait_readable(25)) return KEY_QUIT; /* 单独的 ESC */
        c1 = read_byte();
        if (c1 != '[' && c1 != 'O') return KEY_NONE;
        if (!wait_readable(25)) return KEY_NONE;
        c2 = read_byte();
        switch (c2) {
        case 'A': return KEY_UP;
        case 'B': return KEY_DOWN;
        case 'C': return KEY_RIGHT;
        case 'D': return KEY_LEFT;
        default: return KEY_NONE;
        }
    }

    return map_char(c);
}

void input_sleep_ms(int ms)
{
    struct timespec ts;

    if (ms <= 0) return;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;

    while (nanosleep(&ts, &ts) != 0 && errno == EINTR) {
        /* 被信号打断：ts 已被写成剩余时间，继续睡完 */
    }
}

#endif /* _WIN32 */
