# GNU Go 人机对弈

本项目可使用 GNU Go 3.8 作为本地 AI 对手。它通过 GTP 子进程接入现有 C++ 服务，不需要 KataGo 模型；网页仍由 C++ 服务提供。当前配置使用 CPU、1 级棋力、中国规则和白贴 7.5，支持 9、13、19 路。

## 安装与启动

需要项目现有的 Windows x64、Visual Studio 2026 C++ 工具和 CMake 环境。先构建新版网站，再安装引擎：

```powershell
.\scripts\build.ps1 -Configuration Debug
.\scripts\install-gnugo.ps1
.\scripts\start-gnugo.ps1 -Configuration Debug -Port 8081
```

浏览器打开 <http://127.0.0.1:8081>，注册或登录，选择“人机对弈”。页面应显示“与 GNU Go 下一局”，选择棋盘后开始；你执黑，AI 执白。

安装脚本从 [GNU 官方发布目录](https://ftp.gnu.org/gnu/gnugo/) 下载 `gnugo-3.8.tar.gz`，SHA256 固定为 `da68d7a65f44dcf6ce6e4e630b6f6dd9897249d34425920bfdd4e07ff1866a72`。脚本调整旧版 CMake 的最低版本声明和目标文件引用，再用 MSVC 编译；引擎的 C 源码保持不变。若缓存源码已被手动修改，脚本会重用这些本机修改；固定哈希仅校验下载包，重现官方源码构建时应使用全新的缓存源码目录。

引擎、许可证和来源记录安装到被忽略的 `data/engines/gnugo/`；源码、下载包和日志在 `verification/gnugo/`，构建目录为 `build-msvc/gnugo/`。下载需要代理时可传入 `-Proxy 'http://127.0.0.1:7890'`。下载中断或校验失败时，检查并移走损坏的缓存包后重试，脚本不会运行校验不通过的源码。

## 配置

```powershell
# 单独保存人机对弈数据，棋力设置为 3
.\scripts\start-gnugo.ps1 -Configuration Debug -Level 3 -DatabasePath data/gnugo.sqlite3
```

`-Level` 接受 1 到 10；默认 1，高等级的实际耗时需要在目标机器验证。`-EnginePath` 可指定已有 GNU Go 可执行文件，包含中文或空格的路径可正常传入。启动脚本只为本次服务设置进程环境，服务结束后恢复调用终端原来的配置。

直接启动服务时可使用这些环境变量：

| 变量 | 用途 |
| --- | --- |
| `WEIQI_AI_ENGINE` | `gnugo` 或 `katago`；未设置时保留原 KataGo 行为 |
| `WEIQI_GNUGO_PATH` | GNU Go 可执行文件完整路径，不附加命令参数 |
| `WEIQI_GNUGO_LEVEL` | 棋力 1 到 10，默认 1 |
| `WEIQI_GTP_TIMEOUT_MS` | GTP 单条命令超时，默认 30000 毫秒，范围 100 到 300000 |
| `WEIQI_KATAGO_COMMAND` | 原 KataGo 启动命令，仍然支持 |
| `WEIQI_KATAGO_TIMEOUT_MS` | 原超时变量；未设置通用超时时作为兼容配置使用 |

引擎选择和参数无效时报告不可用，不自动切换到另一个引擎。状态接口保留 `/api/v1/katago` 兼容原客户端，并新增 `engine` 字段。人机房间中的白方统一标为“AI”，避免服务配置变化或重启后把旧棋局误标为某个具体引擎。

## 验证

真实引擎测试需要先构建 Debug 版本：

```powershell
& .\build-msvc\server-cpp\Debug\weiqi_gnugo_integration_test.exe "$PWD\data\engines\gnugo\gnugo.exe"
```

测试使用内存数据库，覆盖三个尺寸的真实 AI 应答、人类停一手、结束保存，以及两台真实 GNU Go 驱动的完整 9 路对局与 SGF / C++ 复盘。它不使用正式数据库。也可在 CMake 配置时指定 `WEIQI_GNUGO_TEST_PATH`，将真实引擎测试加入 CTest。

普通网页回归仍应验证未配置引擎时的行为；入口会自动从测试服务环境中移除引擎选择与启动配置，不影响当前终端和已运行的服务。执行：

```powershell
python .\scripts\run_web_e2e.py --output verification/gnugo/baseline --browser 'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe'
```

## 可行性边界

2026-12-02 本机验收：Debug 编译通过，8/8 C++ 测试和 14 项网页回归通过，前端 lint、build、format:check 通过。最终真实引擎测试中，9、13、19 路首手应答分别为 93、95、79 毫秒；完整 9 路对局共 57 手，白胜 2.5 目，导出 SGF 后的 C++ 复盘末帧与实际棋盘一致。这是 1 级棋力的单次验收结果，不是所有局面下的速度保证。

另用 Edge 和独立测试数据库完成注册、人机建房、落子应答、刷新恢复、停一手、认输、棋谱保存及复盘页面检查。回归报告在 `verification/gnugo/baseline/web-e2e.json`，真实引擎日志在 `verification/gnugo/real-integration.log`。

这套接入适合先提供本机人机练习。网页、房间和 AI 队列复用现有模块，后续仍可选择 KataGo。当前 AI 队列串行执行，每回合会清空引擎棋盘并重放该房间的历史，因此长棋局和多个同时运行的 AI 房间会增加等待时间。高并发容量与高等级棋力尚需专项测试。

双停后的计分仍由项目现有中国数子规则完成，不会自动调用 GNU Go 判死活；死子争议协商等功能仍遵循 README 的边界。本机接入不代表公网、HTTPS、Release 发布或多用户负载已通过验收。

GNU Go 的许可证见安装目录中的 `COPYING`，与本项目的 MIT 许可证分别保留。若分发引擎或运行包，应一并核对 GNU Go 的许可证和对应源码提供要求。
