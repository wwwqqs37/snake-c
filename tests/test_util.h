/*
 * test_util.h - 极简自写断言宏，供 tests/ 下的单元测试使用。
 */
#ifndef SNAKE_TEST_UTIL_H
#define SNAKE_TEST_UTIL_H

#include <stdio.h>

static int t_checks = 0;
static int t_fails = 0;

static void t_report(int ok, const char *expr, const char *file, int line)
{
    t_checks++;
    if (ok) return;
    t_fails++;
    printf("  FAIL %s:%d: %s\n", file, line, expr);
}

/* 断言表达式为真。 */
#define CHECK(expr) t_report((expr) ? 1 : 0, #expr, __FILE__, __LINE__)

/* 断言两个整数相等，失败时打印两边的值。 */
#define CHECK_EQ(a, b)                                                        \
    do {                                                                      \
        long va_ = (long)(a);                                                 \
        long vb_ = (long)(b);                                                 \
        if (va_ != vb_) {                                                     \
            printf("  FAIL %s:%d: %s == %s (%ld vs %ld)\n",                   \
                   __FILE__, __LINE__, #a, #b, va_, vb_);                     \
            t_checks++;                                                       \
            t_fails++;                                                        \
        } else {                                                              \
            t_checks++;                                                       \
        }                                                                     \
    } while (0)

static void t_section(const char *name)
{
    printf("- %s\n", name);
}

static int t_summary(const char *name)
{
    if (t_fails == 0) {
        printf("%s: %d checks passed\n", name, t_checks);
        return 0;
    }
    printf("%s: %d of %d checks FAILED\n", name, t_fails, t_checks);
    return 1;
}

#endif /* SNAKE_TEST_UTIL_H */
