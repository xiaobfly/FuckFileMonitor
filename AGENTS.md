# Repository Guidelines

## Project Overview

Windows 控制台工具：把 `7z` 加密分卷的字节写入载体 PNG 的 RGB 最低有效位（LSB），按载体容量分片，输出仍是普通 PNG；反向从像素重组分卷。真正的口令加密由外部 `7z.exe` 完成，本程序只做 LSB 位写入、分片与容器头。

项目名与 README 提到的“pass 内网文件监控”只是动机描述；源码中没有任何文件监控、进程枚举、注册表或杀进程逻辑。不要按名字补监控功能。

- 唯一源码：`FuckFileMonitor/FuckFileMonitor.cpp`。
- 运行产物：`FuckFileMonitor.exe` 与 `7z.exe`、`7z.dll`（26.06）同目录。
- 工具性质敏感，仅用于授权测试。

## Architecture & Data Flow

单文件控制台程序，C++14，用 WIC（`windowscodecs.lib`）做 PNG 编解码，无第三方编译期依赖。

每张输出图片的像素里依次是 108 字节容器头 + 分片数据：

```cpp
#pragma pack(push, 1)
struct StegoHeader
{
    uint32_t magic;       // 0x314D4646 "FFM1"
    uint32_t version;     // 1
    uint64_t groupId;     // FNV-1a(volumeName)
    uint64_t payloadSize; // 分卷总字节数
    uint64_t shardOffset; // 本片在分卷中的偏移
    uint64_t shardSize;   // 本片字节数
    uint32_t payloadCrc;  // CRC32(整个分卷)
    char volumeName[64];  // 分卷文件名，明文，NUL 结尾
};
#pragma pack(pop)
static_assert(sizeof(StegoHeader) == 108, "");
```

- 解码统一转成 32bppRGBA；每字节按 bit 0..7（LSB first）写入，第 `n` 位落在像素 `n/3` 的第 `n%3` 个通道（R,G,B），忽略 alpha。
- 单张容量 `像素数 * 3 / 8`：512×512 约 98KB，1080p 约 0.74MB，4K 约 2.97MB。
- 分片大小 = `min(剩余字节, 容量 - 108)`；容量不超过 108 字节的载体报错。
- 分卷上限 512MB：加密侧超过即失败，解密侧也拒绝超过上限的头。
- 输出名 = 载体 stem + 全局序号 + `.png`，与载体扩展名无关；写前发现同名文件会报 `output name collision` 并失败。
- 编码器若只接受 32bppBGRA，写入前对调 R/B 通道；解码始终回到 RGBA，位序不变。

数据流：

- `main`：`exe <encrypt|decrypt> <picDir> <inDir> <outDir>`。`decrypt` 不使用 `picDir`；`argc < 5` 打印用法并返回 1；任何逐文件失败计数并最终返回 1。启动时初始化 COM 并创建 WIC 工厂。
- `encrypt`：枚举载体目录与分卷目录（仅当前层、无排序），逐分卷调用 `encryptVolume`；载体按环形顺序取用，`outputIndex` 全局递增；本卷任一图编码失败会删除该卷已写出的图片。
- `decrypt`：逐图调用 `decryptImage`，按 `groupId` 聚合分片；分片重叠/重复、头字段非法、卷名非法、容量不足、CRC 不符都判失败；所有片到齐才写分卷，循环结束后对未完整组打印 `missing shards`。
- 文件 I/O：读取检查 `gcount()`，写入检查 `write`/`close`；内存用 `std::vector` 并捕获 `std::bad_alloc`；容器头与位操作只用 `memcpy` 与具名 `static_cast`。
- 外部脚本：`zencrypt.bat` 先构建到 `done.building`，成功后才替换 `done`；`zdecrypt.bat` 从 `incoming` 读取，清空 `tmp`，7z 以 `-aou` 解压到 `zdecrypt`（不覆盖同名文件）。脚本失败返回 1 并 `pause`；密码由 7z 运行时提示，不存储。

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

- 风格：Allman 大括号、4 空格缩进；函数与局部变量 camelCase，结构体 PascalCase，编译期常量 `k` 前缀；不新增注释。
- 错误处理：`bool` 返回值 + `printf`；仅捕获 `std::bad_alloc`；不调用 `GetLastError`/`errno`。工程启用 `/EHsc`（ExceptionHandling Sync）。
- 所有权：`std::vector<uint8_t>` 持有像素，`std::vector<char>` 持有分卷，`Microsoft::WRL::ComPtr` 持有 WIC 对象；不要新增裸 `new`/`delete`、`reinterpret_cast`、`const_cast`。
- WIC 调用一律检查 `FAILED()`；解码失败直接返回 false，不做降级或静默转换。
- 容器格式冻结：`StegoHeader` 字段顺序/类型、108 字节宽度、magic/version、LSB 位序（字节 LSB first，通道 R→G→B）、FNV-1a 与 CRC32 参数都不要改；改动会破坏已发出的图片。
- 路径安全：卷名来自不可信的图片输入，必须经过 `isValidFileName`；禁止分隔符、`..` 和 Windows 非法字符。
- 命名：每个分卷从 `getFileStem` 取载体 stem；无扩展名载体直接失败。
- 编码：`.cpp`、`.sln`、`.vcxproj.filters` 为 UTF-8 BOM；`.vcxproj` 为无 BOM 的 UTF-8；`.bat` 为纯 ASCII；`README.md`/`AGENTS.md` 为 UTF-8。编辑时保留原编码。
- 密码：脚本不存密码；由 7z 运行时提示。不要在脚本或命令行写死密码。

## Important Files

|Path|Role|
|---|---|
|`FuckFileMonitor/FuckFileMonitor.cpp`|全部逻辑：路径/目录枚举、WIC PNG 解码编码、LSB 位读写、FNV-1a/CRC32、`encryptVolume`、`decryptImage`、`main`。|
|`FuckFileMonitor.sln`|四个配置 `Debug/Release × x86/x64`；`x86` 映射到 `Win32`。|
|`FuckFileMonitor/FuckFileMonitor.vcxproj`|v141、SDK 10.0.26100.0、Unicode、Console、四配置静态 CRT、`/EHsc`，链接 `windowscodecs.lib;ole32.lib;uuid.lib`；输出 `bin\...`。|
|`build.bat`|`msbuild` Release x64，并把 exe 复制到 `sample/`。|
|`sample/zencrypt.bat`|7z 加密分卷 + `encrypt`；构建到 `done.building`，成功后替换 `done`；密码提示。|
|`sample/zdecrypt.bat`|从 `incoming` 调 `decrypt` 还原分卷，再 7z `-aou` 解压到 `zdecrypt`；密码提示。|
|`tests/roundtrip.ps1`|LSB 往返、分片边界、缺失/重复分片、非法输入、损坏头部/CRC、多卷与乱序、输出名冲突、7z 签名扫描、图片尺寸用例。|
|`README.md`|中文使用说明与目录约定。|
|`.gitignore`|忽略构建输出、`*.user` 与 `sample/done`、`sample/incoming`、`sample/tmp`、`sample/zdecrypt`。|
|`sample/7z.exe`、`sample/7z.dll`|7-Zip 26.06；许可证见 `sample/7-Zip-License.txt`。|

## Runtime/Tooling Preferences

- 仅 Windows + MSVC；控制台子系统；构建已用 VS 18 的 MSBuild + v141 + SDK 10.0.26100.0 验证。
- 构建用 `msbuild`；无包管理器、无 CI。
- 运行期外部依赖：同目录的 `7z.exe` 与 `7z.dll`（仓库自带 26.06），密码交互输入。
- WIC 通过 COM 使用：`CoInitializeEx(COINIT_APARTMENTTHREADED)` + `CoCreateInstance(CLSID_WICImagingFactory)`；`ComInitializer` 负责 `CoUninitialize`。
- 测试用 PowerShell + `System.Drawing` 生成载体；不需要额外框架。
- `sample/done`、`sample/tmp`、`sample/incoming`、`sample/zdecrypt` 是运行数据，已被忽略；`sample/zencrypt` 的 `demo.txt` 是受控示例。

## Testing & QA

- `tests/roundtrip.ps1` 覆盖：150KB 分卷生成 2 张 512×512 PNG 且往返一致、1 字节分卷、缺失分片返回 1、重复分片返回 1、1 字节输入返回 1、非法分卷名 `..evil.bin` 返回 1 且无输出、无扩展名载体返回 1、8×8 载体容量不足返回 1、输出 PNG 不含 `37 7A BC AF 27 1C` 7z 签名、输出 PNG 可被 `Image.FromFile` 打开且尺寸不变、GDI+ 无损重存后仍可解密、翻转头部 magic 位返回 1 且无输出、翻转载荷位导致 CRC 失败返回 1 且无输出、两个分卷一次加密/解密、分片乱序仍能重组、11 个载体下输出名冲突返回 1 且无输出。
- 手工端到端：先 `build.bat`；运行 `sample\zencrypt.bat`（输入密码）；把 `done` 中的图片放进 `sample\incoming`；运行 `sample\zdecrypt.bat`（输入密码）；检查 `zdecrypt` 下的结果与 `zencrypt` 输入一致。7z 会保留输入目录结构。载体必须提供足够像素，否则加密失败或生成大量图片。
- 旧版“PNG 尾部追加分卷”的容器不再兼容：`decrypt` 以 `not a stego image` 返回 1，且不写任何文件。
- 脚本失败返回 1 并 `pause`；验证时同时看退出码和目录产物，不要只看窗口是否关闭。
- `sample/FuckFileMonitor.exe` 由 `build.bat` 刷新；改源码后先重新构建，避免测试旧二进制。
- 分卷名由脚本固定为 `tmp.7z.NNN`；容器保存的是分卷文件名。
