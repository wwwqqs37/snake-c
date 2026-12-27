# snake-c

终端贪吃蛇。C11、零第三方依赖、跨平台（Windows 终端 + Linux/macOS 终端），
ANSI 彩色渲染，非阻塞键盘输入，逻辑与渲染彻底分离，自带单元测试与自检模式。

## 特性

- 经典玩法：网格、食物、撞墙/撞自己结束、得分与最高分、三档速度、暂停、重新开始。
- 跨平台输入：Windows 用 `<conio.h>` 的 `_kbhit()` / `_getch()`；POSIX 用 `termios` + `select()` 非阻塞读取。方向键与 WASD 都支持。
- 逻辑与渲染分离：`game.c` 是纯逻辑（不碰终端），`render.c` 负责 ANSI 输出，`input.c` 负责平台输入，`main.c` 负责主循环与命令行。
- 命令行模式：`--selftest`（断言自检）、`--demo [秒]`（内置 AI 自动游玩）、`--help`，都不会阻塞，适合放进 CI。
- 单元测试：`tests/` 下用 C 写的自包含测试（极简断言宏），`make test` 真实运行。

## 目录结构

```
snake-c/
├── Makefile                 make / make test / make selftest / make demo / make clean
├── README.md
├── LICENSE                  MIT
├── .gitignore
├── .github/workflows/ci.yml ubuntu + windows 矩阵
├── src/
│   ├── game.h  game.c       纯逻辑：蛇移动、吃食物、碰撞、随机食物、状态机、输入队列
│   ├── render.h render.c    ANSI 彩色输出、终端尺寸探测、过小降级提示
│   ├── input.h  input.c     跨平台非阻塞键盘输入
│   └── main.c               主循环、命令行参数、--selftest、--demo 的 AI
└── tests/
    ├── test_util.h          极简断言宏（CHECK / CHECK_EQ）
    ├── test_game.c          逻辑边界测试
    └── test_render.c        渲染层测试（逐格核对字符画）
```

## 编译与运行

需要 C11 编译器（gcc / clang）和 `make`。没有任何第三方依赖。

```bash
make            # 生成 ./snake（Windows 下为 snake.exe）
./snake         # 进入交互游戏
```

不想用 make 也可以直接编译：

```bash
# Linux / macOS
gcc -std=c11 -Wall -Wextra -O2 src/*.c -o snake

# Windows（MSYS2 ucrt64 / mingw-w64）
gcc -std=c11 -Wall -Wextra -O2 src\*.c -o snake.exe
```

## 命令行参数

| 参数 | 说明 |
| --- | --- |
| `-h`, `--help` | 显示用法并退出 |
| `-V`, `--version` | 显示版本并退出 |
| `--selftest` | 运行内置自检，全部通过打印 `SELFTEST OK` 并返回 0，失败返回非 0 |
| `--demo [秒]` | 内置 AI 自动游玩指定秒数（默认 3，范围 0..600，0 按 1 秒处理）后退出，返回 0 |
| `--speed easy\|normal\|hard` | 难度/速度，默认 `normal` |
| `--board 宽x高` | 棋盘尺寸，默认 `24x14`（宽 4..48，高 4..32） |
| `--seed N` | 随机种子，默认取当前时间 |

无参数时进入正常交互游戏。`--selftest` 与 `--demo` 都不会读键盘，也不会卡死。

## 玩法与快捷键

| 按键 | 作用 |
| --- | --- |
| 方向键 / `W` `A` `S` `D` | 转向（开始前按任意方向键即开始） |
| `P` 或 空格 | 暂停 / 继续 |
| `R` | 重新开始 |
| `1` / `2` / `3` | 速度：简单 / 普通 / 困难 |
| `Q` 或 `Esc` | 退出 |

- 吃到食物 +10 分并变长一节；撞墙或撞到自己即结束。
- 直接反向的输入会被忽略；一帧内最多缓存两次转向，连续快速按键不会「绕过」反向检查。
- 追着自己的尾巴走是安全的（尾巴本步会移走）。
- 棋盘被蛇占满即判定通关。
- 终端窗口过小时不会崩溃：只显示「Terminal too small」提示并暂停推进，把窗口放大即可继续。

## 测试

```bash
make test        # 编译并运行 tests/ 下的单元测试（test_game + test_render）
make selftest    # 运行 snake --selftest
make demo        # 运行 snake --demo 3
make clean       # 删除可执行文件与目标文件
```

`test_game.c` 覆盖：棋盘边界与四角、蛇长度为 1、连续反向输入、食物不会生成在蛇身上、
满盘判定、撞自己与追尾巴、状态机（READY/RUNNING/PAUSED/OVER/WON）、难度与速度映射、
`game_set_snake` / `game_set_food` 的非法输入、随机游走后的网格一致性。

`test_render.c` 覆盖：把一帧抓进内存缓冲区后剥掉 ANSI 序列，逐格核对字符画与 `game` 状态一致，
边框与状态行结构、两次渲染字节一致、各状态提示文案、输出流与回调接口。

CI（`.github/workflows/ci.yml`）在 ubuntu 与 windows 上各跑一遍 `make`、`make test`、`make selftest`、`make demo`。

## 实现要点

- **纯逻辑**：`game_t` 里有蛇身数组、占用网格、食物、输入队列、状态机和一个 xorshift32 随机数状态。
  食物用蓄水池抽样在空格中均匀选取，不需要额外缓冲区；同一个种子必然得到同一串食物，测试可复现。
  `game_step()` 返回这一步的结果（`STEP_MOVED` / `STEP_ATE` / `STEP_DIED_WALL` / `STEP_DIED_SELF` / `STEP_WON` / `STEP_NONE`）。
- **渲染**：整帧先拼进内存缓冲区，再一次性写出，避免逐字符输出造成的闪烁；颜色只在变化时才输出转义序列。
  Windows 上 `render_init()` 会尝试打开 `ENABLE_VIRTUAL_TERMINAL_PROCESSING`。
- **输入**：POSIX 分支用 `select()` 先探后读，因此即使 stdin 不是终端也绝不阻塞；单独按 `Esc` 视为退出，
  `Ctrl+C` 会先还原终端再退出，不会留下无回显的终端。
- **测试接口**：`render_set_sink()` 可以把输出改写到回调，测试因此不需要临时文件，也不依赖终端。

## 已知限制

- 最高分只在本次运行内保留，不落盘（重启程序后清零）。
- 界面与帮助文案是 ASCII 英文：Windows 传统控制台的代码页会把中文显示成乱码，所以运行时输出一律用 ASCII，中文只出现在源码注释与本文档里。
- 渲染依赖 ANSI 转义序列：Windows 10 1511 以后的控制台与 Windows Terminal 正常，极老的 `conhost` 可能显示为乱码。
- 终端过小时只提示并暂停，不会自动缩小棋盘；需要手动放大窗口或用 `--board` 选一个更小的棋盘。
- 交互模式没有处理终端 resize 信号：每帧都会重新查询尺寸，所以窗口变化能跟上，但没有做精细的局部重绘。
- 输入队列长度为 2，一帧内最多缓存两次转向；更快的连按会被丢弃（不会误判为反向）。
- 没有音效、不支持鼠标与手柄。
- POSIX 分支在 Windows 上只能做语法检查（见下），真实运行依赖 Linux/macOS 环境或 CI 的 ubuntu 任务。

### POSIX 分支在 Windows 上的验证方式

Windows 上没有 `termios.h` / `sys/select.h` / `sys/ioctl.h`，也没有 Linux 工具链，因此用最小桩头文件
（只声明 `termios`、`select`、`ioctl`、`read`/`isatty` 等 POSIX 接口，字段名与 glibc 一致）配合
`-fsyntax-only` 对 `input.c` 与 `render.c` 的 POSIX 分支做语法与类型检查：

```bash
# 把 #ifdef _WIN32 临时替换成 #if 0 后，用桩头文件做语法检查
gcc -std=c11 -Wall -Wextra -O2 -D_POSIX_C_SOURCE=200809L \
    -I<桩头文件目录> -Isrc -fsyntax-only input_posix.c render_posix.c
```

这只能证明 POSIX 分支的代码在 POSIX 形态的接口声明下能通过编译，**不能**证明在真实 Linux/macOS
上运行正确；真实编译与运行由 CI 的 ubuntu 任务覆盖。

## 许可证

[MIT](LICENSE) © 2026 wwwqqs37
