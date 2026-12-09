# Repository Guidelines

## Project Overview

Windows 控制台工具：把 `7z` 加密分卷拼接到 PNG 图片尾部，生成“看起来是图片、实际是加密包”的文件；反向从图片中拆出分卷。真正的口令加密由外部 `7z.exe` 完成，本程序只做字节拼接与文件名的单字节 XOR 混淆。

项目名与 README 提到的“pass 内网文件监控”只是动机描述；源码中没有任何文件监控、进程枚举、注册表或杀进程逻辑。不要按名字补监控功能。

- 唯一源码：`FuckFileMonitor/FuckFileMonitor.cpp`。
- 运行产物：`FuckFileMonitor.exe` 与 `7z.exe`、`7z.dll`（26.06）同目录。
- 工具性质敏感，仅用于授权测试。

## Architecture & Data Flow

单文件控制台程序，C++14，无第三方编译期依赖。磁盘容器格式固定为三段：

```
[图片字节][7z 分卷字节][FileInformation 结构体]
```

```cpp
struct FileInformation
{
    size_t encSize;   // 分卷字节数
    size_t picSize;   // 图片字节数
    char picName[64]; // 分卷文件名，逐字节 XOR 'x' (0x78)，NUL 结尾
};
```

`size_t` 使尾部结构体随位数变化：x64 80 字节（8+8+64）、x86 72 字节（4+4+64）。**x86 产物与 x64 产物不能互相解密**。分卷名最长 63 字符；写入时保留 NUL。

数据流：

- `main`：`exe <encrypt|decrypt> <picDir> <inDir> <outDir>`。`decrypt` 不使用 `picDir`；`argc < 5` 打印用法并返回 1；任何逐文件失败都会计数并最终返回 1。
- `encrypt`：枚举 `pic` 与分卷目录（仅当前层、无排序），按环形顺序配对，每轮 `k++`。输出名 = 图片名最后一个 `.` 前的 stem + `k` + 最后扩展名。无扩展名的图片会报错并计数，不会静默跳过。第一段写入使用截断，后续两段追加；失败时删除半成品。
- `decrypt`：读入整个文件；要求 `size >= sizeof(FileInformation)`；用 `memcpy` 复制尾部结构；要求 `picSize + encSize` 不超过 payload；`picName` 必须在 64 字节内以 NUL 结尾；XOR 解码后只允许普通文件名（拒绝 `\ / : * ? " < > |` 与 `..`）；每个分卷用截断方式写出。
- 文件 I/O：读取检查 `gcount()`，写入检查 `write`/`close`；内存用 `std::vector` 持有并捕获 `std::bad_alloc`，不使用裸 `new`/`delete`。
- 外部脚本：`zencrypt.bat` 先构建到 `done.building`，成功后才替换 `done`；`zdecrypt.bat` 从 `incoming` 读取，清空 `tmp`，7z 以 `-aou` 解压到 `zdecrypt`（不覆盖同名文件）。脚本失败时返回 1 并 `pause`；密码由 7z 运行时提示，不存储。

## Key Directories

- `FuckFileMonitor/` — 唯一源码与 MSVC 工程文件。
- `sample/` — 运行时布局：
  - `pic/` 载体图；`zencrypt/` 待加密输入（含 `demo.txt`）；`done/` 加密输出；`incoming/` 待解密输入（脚本创建）；`tmp/` 工作目录（每次清空）；`zdecrypt/` 解密输出。
  - `7z.exe`、`7z.dll`（26.06）、`7-Zip-License.txt`、`FuckFileMonitor.exe`（由 `build.bat` 刷新）。
- `bin/`、`tmp/` — 构建输出与中间目录。
- `tests/` — `roundtrip.ps1` 回归测试。
- `build.bat` — 构建 Release x64 并复制 exe 到 `sample/`。

## Development Commands

从 Visual Studio Developer Command Prompt 运行：

```bat
build.bat
```

直接构建：

```bat
msbuild FuckFileMonitor.sln /m /p:Configuration=Release /p:Platform=x64
```

- 工程固定 `PlatformToolset=v141`、`WindowsTargetPlatformVersion=10.0.26100.0`、Unicode、Console；换机器时按已安装 SDK 覆盖版本。
- 输出：`bin\x64\Release\FuckFileMonitor.exe`；中间目录：`tmp\x64\Release\...`。
- 测试：`powershell -ExecutionPolicy Bypass -File tests\roundtrip.ps1`。测试默认使用 `sample\FuckFileMonitor.exe`，因此先运行 `build.bat`。
- 运行契约：`FuckFileMonitor.exe encrypt <picDir> <volumeDir> <outDir>`、`FuckFileMonitor.exe decrypt <unused> <inDir> <outDir>`。脚本会提示密码。
- 无 CMake、无 NuGet/vcpkg；不要用 `dotnet build`。

## Code Conventions & Common Patterns

- 风格：Allman 大括号、4 空格缩进；函数与局部变量 camelCase，结构体 PascalCase，编译期常量用 `k` 前缀（`kNameXorKey`）；注释中文，运行消息英文小写。
- 错误处理：`bool` 返回值 + `printf`；仅捕获 `std::bad_alloc`；不调用 `GetLastError`/`errno`。工程启用 `/EHsc`（`ExceptionHandling Sync`）。
- 所有权：`std::vector<char>` 持有文件内容，`std::array` 序列化尾部；不要新增裸 `new`/`delete` 或 `reinterpret_cast`。`setFileContent` 的 `const char* + size` 只是非拥有视图。
- 文件枚举：`_findfirst` 仅当前层、顺序不稳定；不要假设排序。
- 写入：`setFileContent(path, data, size, append)`；`append=false` 用于第一个 encrypt 段和每个 decrypt 分卷，确保覆盖/截断；目录必须由调用方创建。
- 冻结磁盘格式：字段顺序/类型、`size_t` 宽度、XOR key `'x'`、64 字节名字上限都不要改；名字必须 NUL 结尾；改动会破坏已有载荷和跨位数兼容性。
- 路径安全：解密文件名来自不可信输入，必须经过 `isValidFileName`；禁止分隔符、`..` 和 Windows 非法字符。
- 命名：按最后一个 `.` 拆分 stem/extension；无扩展名直接失败；不要恢复旧的“首点切分”逻辑。
- 编码：`.cpp`、`.sln`、`.vcxproj.filters` 为 UTF-8 BOM；`.vcxproj` 为无 BOM 的 UTF-8；`.bat` 为纯 ASCII；`README.md`/`AGENTS.md` 为 UTF-8。编辑时保留原编码。
- 密码：脚本不存密码；由 7z 运行时提示。不要在脚本或命令行写死密码。

## Important Files

| Path | Role |
| --- | --- |
| `FuckFileMonitor/FuckFileMonitor.cpp` | 全部逻辑：路径/目录枚举、文件读写、`encrypt`、`decrypt`、`main`。 |
| `FuckFileMonitor.sln` | 四个配置 `Debug/Release × x86/x64`；`x86` 映射到 `Win32`。 |
| `FuckFileMonitor/FuckFileMonitor.vcxproj` | v141、SDK 10.0.26100.0、Unicode、Console、四配置静态 CRT、`/EHsc`；无 CxImage/未使用库；输出 `bin\...`。 |
| `build.bat` | `msbuild` Release x64，并把 exe 复制到 `sample/`。 |
| `sample/zencrypt.bat` | 7z 加密分卷 + `encrypt`；构建到 `done.building`，成功后替换 `done`；密码提示。 |
| `sample/zdecrypt.bat` | 从 `incoming` 调 `decrypt` 还原分卷，再 7z `-aou` 解压到 `zdecrypt`；密码提示。 |
| `tests/roundtrip.ps1` | 往返字节比较、1 字节输入、路径穿越名、无扩展名图片四个回归用例。 |
| `README.md` | 中文使用说明与目录约定。 |
| `.gitignore` | 忽略构建输出、`*.user` 与 `sample/done`、`sample/incoming`、`sample/tmp`、`sample/zdecrypt`。 |
| `sample/7z.exe`、`sample/7z.dll` | 7-Zip 26.06；许可证见 `sample/7-Zip-License.txt`。 |

## Runtime/Tooling Preferences

- 仅 Windows + MSVC；控制台子系统；构建已用 VS 18 的 MSBuild + v141 + SDK 10.0.26100.0 验证。
- 构建用 `msbuild`；无包管理器、无 CI。
- 运行期外部依赖：同目录的 `7z.exe` 与 `7z.dll`（仓库自带 26.06），密码交互输入。
- 测试用 PowerShell；不需要额外框架。
- `sample/done`、`sample/tmp`、`sample/incoming`、`sample/zdecrypt` 是运行数据，已被忽略；`sample/zencrypt` 的 `demo.txt` 是受控示例。

## Testing & QA

- `tests/roundtrip.ps1` 是回归检查，覆盖：加密/解密字节一致、1 字节输入返回 1、路径穿越名返回 1 且不写出目录、无扩展名图片返回 1。
- 手工端到端：先 `build.bat`；运行 `sample\zencrypt.bat`（输入密码）；把 `done` 中的图片放进 `sample\incoming`；运行 `sample\zdecrypt.bat`（输入密码）；检查 `zdecrypt` 下的结果与 `zencrypt` 输入一致。7z 会保留输入目录结构。
- 脚本失败返回 1 并 `pause`；验证时同时看退出码和目录产物，不要只看窗口是否关闭。
- `sample/FuckFileMonitor.exe` 由 `build.bat` 刷新；改源码后先重新构建，避免测试旧二进制。
- 分卷名由脚本固定为 `tmp.7z.NNN`；容器保存的是分卷文件名。
