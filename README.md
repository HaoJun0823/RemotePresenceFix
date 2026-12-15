# Remote Presence（机甲女战士）现代化修复报告

> **项目仓库：https://github.com/HaoJun0823/RemotePresenceFix**
> 面向玩家的使用说明见 [使用说明.md](使用说明.md)；干净可运行版见 `dist/RemotePresence_Fixed.zip`。

分析对象：`I:\LocalGames\Remote Presence\RemoPre.exe`
分析方式：IDA Pro MCP（ Hex-Rays 反编译 + 交叉引用 + 字节级核对）
日期：2026-12-04

---

## 一、结论速览

| 问题 | 根因 | 处理方式 | 状态 |
|---|---|---|---|
| 乱码 | 游戏本体是**繁体中文 Big5** 版；MFC/USER32 把 Big5 字节按 `CP_ACP`(936/GBK) 转成 UTF-16 | 自封装 `RemoPreLauncher.exe` + `locale_hook.dll`（IAT hook，强制 CP950） | **已落地并通过自测** |
| 文字不显示 | 同上：动态拼装的字符串在 CP936 下解成垃圾码点；静态 GDI 文本因字体本身就是 Big5 反而正常 | 同上 | **已落地并通过自测** |
| 音频依赖 CD | 启动逻辑只在 `SND\` 下找不到 BGM/BGMWAV 子目录时才去找 CD | 在 `SND\BGMWAV\` 放 `BGMxx.DAT`（就是标准 WAV） | **已落地**，无需改 exe |
| 开头全屏独占 | 启动窗口用 `SetCooperativeLevel(hwnd, 0x13)` = 全屏独占 | 改 2 字节 `0x13 → 0x08`（DDSCL_NORMAL） | **已落地**；现已从静态 exe 补丁改为壳运行时补丁，窗口/全屏由 `windowed` 配置 |
| 英文/数字文字下缘溢出表格 | 真实字体是 `CreateFontA(-12/-11)` + Big5 face → 现代系统 `tmHeight=15/13`，远超格子 9~10px；底部四标签专用 `ho=-11` 粗体 `tmAscent=11` 贴底 | 壳里 hook `CreateFontA`/`CreateFontIndirectA`：`-12/-11 → -10`；并对四个状态标签的 `DrawTextA` 矩形上移 2px | **已落地并通过自测** |
| 最后一关「鎮壓」指令灰色，无法通关 | 繁中版 `sub_486330` 比日版多一条 `byte206==1 → return FALSE` 前置检查，玩家单位恰好满足该条件，平台区域判定 `PtInRect(190,6,237,25)` 永远走不到 | 文件偏移 `0x86341`：`jnz(75) → jmp(EB)`，1 字节，完全对齐日版逻辑 | **已落地并通过反编译验证** |
| 3D 高低差地图整体偏红 | 窗口化补丁置位 `dword_4F0F74` bit3，跳过 `SetDisplayMode(800,600,8)`，色深标志 `dword_4F0F70` 停在桌面 32-bit，D3DRM 走高色深分支 | 曾尝试 clamp 回 8，实机导致地图不可见 + 雪花斑点（逻辑 8 / 物理 32 不一致）；**已回退**，保留现象，仅 `colorDepthFix=1` 可对照实验 | **已回退，偏红暂不修复** |
| 偶发 C0000005 | `SendMessageA` hook 对 `LB_ADDSTRING` 的 `lParam` 无上限当字符串读，非字符串指针会访问违规 | 加窗口类校验 + 512 字节扫描上限 + 限长转换 | **已落地** |
| exe 二进制补丁改为运行时 | 原方案要分发改过的 `RemoPre_Fix.exe`；有反馈全屏下颜色反而正常，希望能切换窗口/全屏 | 4 处补丁搬进 `locale_hook.dll`，在主线程放行前打到**原版 exe** 内存；`fontfix.ini` 的 `windowed` 控制窗口(1)/全屏(0) | **已落地**，见第十四章 |

---

## 二、二进制画像

- 32 位 PE，ImageBase `0x400000`，入口 `0x4BB42A`，MD5 `49c1aa2e42b1f59f8b1aaaea79f08abe`
- VC6 + 动态 MFC42（大量 `CString` / `CWnd` / `CFileFind` 导入）
- 图形：`ddraw.dll`（`DirectDrawCreate`）+ `d3drm.dll`（`Direct3DRMCreate` 等）
- 音频：`WINMM` 的 `mciSendCommandA` / `mmioOpenA` 系列 + DirectSound
- **关键身份判定**：`.data` 段有 2345 条 Big5 中文 UI 字符串，例如
  - `0x4D80A8`「高低差地圖」、`0x4D81DC`「攻擊」、`0x4D8378`「新細明體」
  - 所以这是**繁中本地化版**，README.TXT 里的日文是原版残留，不是语言依据。

---

## 三、问题一：乱码 + 文字不显示

### 证据链

1. `.data` 段字符串全部是 Big5：`高低差地圖` / `方向變更` / `攻擊` / `移動` ……
2. 字体名 `pszFaceName` @ `0x4D8378` 的字节 `B7 73 B2 D3 A9 FA C5 E9`，按 Big5 解码正是「新細明體」（繁体 Windows 的 PMingLiU）。
3. 多处 `CreateFontA(..., iCharSet=0x88, ..., &pszFaceName)`：
   - `0x416990`、`0x41B360`、`0x461CD0` 等
   - **更正（重要）**：`0x88` 是 `CHINESEBIG5_CHARSET`，`0x80` 才是 `SHIFTJIS_CHARSET`。
     字体名「新細明體」与字符集 0x88 是自洽的 Big5 组合，**字体本身不是乱码主因**。
     早先报告中「0x88=日文字符集」的说法有误，已按 WINAPI 常量更正。
4. 次要因素：`sub_45D440` / `sub_45E2D0` 里
   `SystemParametersInfoA(SPI_GETNONCLIENTMETRICS, cbSize=0x154=340, ...)`。
   Vista 以后该结构要求 `cbSize=376`，调用会失败且返回值未被检查，`LOGFONTA lf` 未被填充就交给 `CreateFontIndirectA`，导致 MFC 控件条字体异常。

### 为什么在简体系统上表现为"乱码 + 不显示"

Big5 双字节被 CP936 当成 GBK 解释 → 码点全错 → 乱码。

真正的转换点在 MFC42 / USER32：它们把 ANSI 字符串转 UTF-16 时用 `CP_ACP`（本机 = 936）。
而 GDI `TextOutA` / `DrawTextA` 直接用字体的 Big5 字符集解释字节，所以**静态文本反而正常**。
这正好解释截图里「位图/静态中文正常、MessageBox 与动态拼装文字乱码」的现象。

### 处理方案

**已自封装 locale 壳（见第八节）**：`RemoPreLauncher.exe` + `locale_hook.dll`，用 MSVC x86 编译，
把游戏进程的 `CP_ACP` 相关 API 在导入表层面重定向到 CP950 / zh-TW。不依赖 Locale Emulator，不改注册表、不改系统区域。

> 单纯调用 `SetThreadLocale(zh-TW)` 的启动器**无效**：`CP_ACP` 来自系统区域设置，`CP_THREAD_ACP` 才受线程区域影响，
> 而游戏和 MFC42 用的都是 `CP_ACP`。所以必须走 IAT hook（Locale Emulator 也是这个原理）。

其他备选方案：
- Locale Emulator 以 `Chinese (Traditional), zh-TW` 启动（效果等价，但需外部依赖）。
- 全局改系统区域设置为 `中文(繁体, 台湾)` 并重启（影响所有程序，不推荐）。
- 把 2345 条 UI 字符串批量转码成 GBK 理论上可行，但字符串在连续数据区，牵一发动全身，风险过高，不建议。

---

## 四、问题二：音频从 CD 改为目录读取

### 调用链

```
sub_465D80 (InitInstance) 设置路径全局：
  dword_4F0F64 = 游戏根目录 (= exe 路径去掉 exe 名)
  dword_4F0F58 = dword_4F0F64 + "SND\\"   ← 音频路径前缀！
  unk_4F0F5C   = dword_4F0F64 + "TEX\\"
  unk_4F0F60   = dword_4F0F64 + "MAPDATA\\"

sub_464870 / sub_44AFB0  (窗口初始化)
  └─ sub_415B80  (BGM 管理器初始化)
       ├─ sub_415D70(this, dword_4F0F58)   ← 在 SND\ 下找 BGM / BGMWAV 子目录
       ├─ 若无 → 遍历 C:..Z:，GetDriveType==CDROM/REMOVABLE 且卷标==String1 → 用光盘上的目录
       └─ 若还无 → sub_41D6C0 → MCI CD 音轨播放器 (对象存入 *(this+3))
```

播放时分三路（`sub_415EE0`）：

| 条件 | 路径 | 播放函数 |
|---|---|---|
| `*(this+3)` 非空（CD 设备） | MCI 音轨 | `sub_41D970`：`MCI_STATUS`(0x814) 查长度 + `MCI_PLAY`(0x806) |
| `*(this+4)` 非空（BGM 目录） | `SND\BGM\BGM%02d.DAT` | `sub_45CE60`：COM / DirectShow（MP3 路线） |
| `dword_4F0F48` 非空（DirectSound 可用） | `SND\BGMWAV\BGM%02d.DAT` | `sub_4373E0`：mmio 读 RIFF + DirectSound PCM |

> **坑（本次修复）**：两个路径都相对 `dword_4F0F58`（= `SND\`），不是游戏根目录。
> 早期版本把 `BGMWAV\` 放在游戏根，导致 `sub_415D70` 扫描 `SND\*.*` 找不到 → 静默退化到 CD → 无声。

`sub_436E20` 用 `mmioDescend` 找 `RIFF`/`WAVE`/`fmt `/`data`，`sub_4373E0` 里写死 `WAVE_FORMAT_PCM=1`。
→ **BGMxx.DAT 就是标准 WAV 文件，换扩展名即可。**

### 已执行的落地操作

在 `SND\` 下新建 `BGMWAV\`，把抓轨音轨复制并重命名：

```
G:\Downloads\机甲女战士音乐修补版 ver2\extracted\TRACKS\TRACK_02.wav
    → I:\LocalGames\Remote Presence\SND\BGMWAV\BGM02.DAT
    ……
    TRACK_14.wav → BGM14.DAT
```

共 13 首，约 457 MiB。格式核验：2 声道 / 16 bit / 44100 Hz / PCM。

因为 `sub_415D70` 的目录检查发生在找光驱之前，只要 `SND\BGMWAV\` 存在，游戏**根本不会再碰 CD**，exe 无需任何修改。

> 2026-12-04 更正：最初误放在游戏根目录，游戏检测不到（扫描的是 `SND\*.*`），已移至 `SND\BGMWAV\`。

曲目号对应关系由 `sub_464F00` 中的 `sub_415EE0(dword_4F0F4C, 2, 1)` 等调用确认：内部曲目号从 2 起，与抓轨文件名 `TRACK_02…14` 一致。

---

## 五、问题三：开头全屏独占 → 窗口化

### 证据链

启动窗口初始化 `sub_464870`（文件偏移 `0x464870`）：

```asm
46495A  mov     dword_4F0F74, 13h        ; 0x13 = DDSCL_EXCLUSIVE|NOWINDOWCHANGES|ALLOWMODEX
464967  push    13h
46496D  call    [ecx+50h]                ; IDirectDraw::SetCooperativeLevel(hwnd, 0x13)
```

游戏主窗口初始化 `sub_44AFB0` 则是相反的设置：

```asm
        mov     dword_4F0F74, 8           ; DDSCL_NORMAL
        call    IDirectDraw::SetCooperativeLevel(hwnd, 8)
```

开场 AVI（`Logo.AVI` / `Title.AVI`）`sub_4618D0` 会根据该标志决定是否强制切显示模式：

```asm
4619E6  mov     al, byte ptr dword_4F0F74
4619F1  test    al, 8
4619F3  jnz     loc_461A2B                ; 已是窗口模式则跳过
4619F5  call    [ecx+54h]                 ; SetDisplayMode(640,480,16)
```

同样受该标志控制的还有 `sub_461CD0`、`sub_464F00`（800×600 / 640×480 分支）。
因此**只改启动窗口那两处 `0x13` 为 `0x08`**，就能一处解决全部：

- 协作级别变成 `DDSCL_NORMAL`（窗口模式）
- `dword_4F0F74 & 8 != 0` → 所有 `SetDisplayMode` 分支自动跳过

### 已应用的补丁

| VA | 文件偏移 | 原字节 | 新字节 | 含义 |
|---|---|---|---|---|
| `0x464960` | `0x64960` | `13` | `08` | `mov dword_4F0F74, 8` |
| `0x464968` | `0x64968` | `6A 13` → `13` | `08` | `push 8`（DDSCL_NORMAL） |
| `0x4D8EEC` | `0xD8EEC` | `91 53 91 CC 83 7D 83 62 83 76` | `A5 FE C5 E9 A6 61 B9 CF 00` | 日文「全体マップ」→ 繁中「全體地圖」 |

产出：`dist/RemoPre.exe`
- 原 MD5 `49c1aa2e42b1f59f8b1aaaea79f08abe`
- 补丁 MD5 `bafa8161fa1d31dffcc494c3423fe85f`（含漏网日文修复）
- 大小不变（1,163,264 字节）。窗口化 2 字节 + 日文字符串 9 字节。

> `.text` 段 RVA 与文件偏移相同（均为 `0x1000` 起），所以文件偏移 = VA − `0x400000`。

### 部署

1. 备份原版 `RemoPre.exe`。
2. 用 `dist/RemoPre.exe` 替换游戏目录中的同名文件。
3. 用 Locale Emulator 以 `zh-TW` 启动。

### 风险 / 待验证

- 本次是**静态逆向 + 字节补丁**，没有做 GUI 运行时实测。请先在备份上验证。
- 窗口化后 AVI 由 `MCIWndCreateA(..., 0x510A, ...)` 播放，可能出现黑边或拉伸；`MoveWindow` 仍会把窗口设成 640×480。
- `d3drm.dll` 是 2002 年版本，Win10/11 上可能还需兼容模式（Windows XP SP3）。
- 补丁只影响启动窗口；如果游戏后期某个 3D 场景仍自行调用 `SetDisplayMode`，需再按同样的 `dword_4F0F74 & 8` 思路处理。

---

## 六、关键地址速查

| 地址 | 作用 |
|---|---|
| `0x41D970` | MCI CD 音轨播放封装（MCI_STATUS + MCI_PLAY） |
| `0x415EE0` | BGM 三路选择（CD / BGM / BGMWAV） |
| `0x415D70` | 扫描目录下的 `BGM` / `BGMWAV` 子目录 |
| `0x415B80` | BGM 管理器初始化（目录 → 光盘 → MCI CD） |
| `0x436E20` | RIFF/WAVE 解析（mmio） |
| `0x4373E0` | BGMWAV 播放（DirectSound PCM） |
| `0x4618D0` | Logo/Title AVI 开场（全屏 SetDisplayMode 处） |
| `0x464870` | **启动窗口初始化（全屏独占源头，patch 点）** |
| `0x44AFB0` | 游戏主窗口初始化（已是 DDSCL_NORMAL） |
| `0x4D8378` | 字体名「新細明體」(Big5) |
| `0x4F0F74` | DirectDraw 协作级别标志全局（bit3 = 窗口模式） |
| `0x4F0F54` | IDirectDraw 接口指针全局 |
| `0x4F0F4C` | BGM 管理器对象全局 |

---

## 七、复现脚本

- `tools/make_patch.py` — 从原版 exe 重新生成窗口化补丁
- `tools/prepare_audio.py` — 重新生成 `BGMWAV\BGMxx.DAT`
- `tools/build_launcher.ps1` — 用 MSVC x86 重新编译壳

---

## 八、自封装 locale 壳（本次新增）

### 为什么不能简单写个 `SetThreadLocale` 启动器

游戏 exe 的导入表里**没有任何区域 API**——没有 `GetACP`、没有 `MultiByteToWideChar`。
真正做 ANSI→UTF-16 转换的是动态链接的 `MFC42.dll` 和 `USER32.dll`，它们用 `CP_ACP`。
`CP_ACP` 取自系统区域设置（本机 936），`SetThreadLocale` 只影响 `CP_THREAD_ACP`，对 `CP_ACP` 无效。
所以必须像 Locale Emulator 那样在目标进程内 hook。

### 实现

| 文件 | 作用 |
|---|---|
| `src/launcher.c` → `dist/RemoPreLauncher.exe` | 以 `CREATE_SUSPENDED` 启动目标 → `CreateRemoteThread(LoadLibraryW)` 注入 DLL → 等 DLL 的 hook 完成事件 → 恢复主线程 |
| `src/locale_hook.c` → `dist/locale_hook.dll` | 遍历进程内所有模块（主 exe + MFC42 + USER32 + …），改写 IAT：把区域 API 指向 hook 实现 |

hook 的具体 API：

- `GetACP` → 950；`GetSystemDefaultLCID` / `GetUserDefaultLCID` → `0x0404` (zh-TW)
- `MultiByteToWideChar` / `WideCharToMultiByte`：`CP_ACP`/`CP_THREAD_ACP` → 950
- `GetCPInfo` / `GetCPInfoExA/W` / `GetLocaleInfoA/W`：同样改报 950
- `MessageBoxA` / `MessageBoxExA`：显式用 CP950 转 UTF-16 后调 `MessageBoxW`（对话框乱码的直接来源）
- `CreateFontA` / `CreateFontIndirectA`：仅把误传的 `SHIFTJIS_CHARSET(0x80)` 改成 `CHINESEBIG5_CHARSET(0x88)`；游戏原本传的就是 0x88，不会被误伤
- **`SetWindowTextA` / `CreateWindowExA`（标题栏）**：USER32 把 ANSI 标题转 UTF-16 使用系统内部 ANSI 代码页，
  不经过我们 hook 的 `MultiByteToWideChar` 导出函数，所以标题栏仍会乱码。
  这两个 hook 显式用 CP950 把标题转成 UTF-16 后调用 `SetWindowTextW` / `CreateWindowExW`。
  这是 MFC42 调用的（游戏 exe 自身并未直接导入这两个 API），模块遍历已覆盖。
- **`GetMenuStringA`（菜单项）**：菜单资源本身是 Unicode（UTF-16LE），繁中文字正确
  （MENU 128 解出「檔案」「新遊戲」「顯示」「輔助」…）。但游戏导入 `GetMenuStringA` 读菜单项时，
  USER32 内部按 CP936 把 Unicode 转成 ANSI，游戏再按 Big5 显示就乱。
  hook 改走 `GetMenuStringW` 拿 Unicode，再用 CP950 转成 Big5 ANSI 返回；失败则回退原 A 版本。
  实测：未注入返回 `99 6E B0 B8`（GBK 错码），注入后返回 `C0 C9 AE D7`（Big5「檔案」）。

DLL 通过 `Local\RemoPreHookReady_<PID>` 命名事件通知启动器，确保 IAT 改写完成才放行主线程。
DLL 所在目录还会生成 `hook_log.txt`，记录 `pid`、实际改写的 IAT 条目数与 hook 后的 `GetACP()`，可用于确认注入是否生效
（实测 `patched_iat_entries=25 GetACP(hooked)=950`）。

### 自测结果（已实际运行）

`dist/test_hook.exe` 直接跑 vs 经壳启动：

| | 未注入 | 经壳注入 |
|---|---|---|
| `GetACP()` | 936 | **950** |
| LCID | 0x0804 | **0x0404** |
| Big5 `B773B2D3A9FAC5E9` 经 `CP_ACP` 解码 | `U+7A5D U+707F U+E80B U+7830`（垃圾） | **`U+65B0 U+7D30 U+660E U+9AD4`（新細明體）** |

标题栏单独验证（`test_title.exe`，分别走 `CreateWindowExA` 和 `SetWindowTextA` 两条路径）：

| | 未注入 | 经壳注入 |
|---|---|---|
| 窗口标题 Unicode | `U+7A5D U+707F U+E80B U+7830`（就是你截图里的「虫内薄厨」） | **`U+65B0 U+7D30 U+660E U+9AD4`** |

`hook_log.txt` 会实时记录 `window title raw bytes: B7 73 ... -> U+65B0 7D30 660E 9AD4`，可直接核对。

### 漏网日文字符串「全体マップ」导致的一个 `???`

运行日志里发现绝大多数标题都是 Big5，但有一条是 Shift-JIS：

```
window title raw bytes: 91 53 91 CC 83 7D 83 62 83 76 -> U+E4FB E552 F02F F014
```

按 CP950 解不出来 → 显示成 `???`。那 9 字节按 Shift-JIS 解正是「**全体マップ**」（全体地图）。
它位于 exe 文件偏移 `0xD8EEC`（VA `0x4D8EEC`），夹在一堆 Big5 UI 文本中间，是繁中化时漏掉的一条日文。

修法：直接改 exe（不靠壳特例），把 9 字节 SJIS 换成 8 字节 Big5「全體地圖」`A5 FE C5 E9 A6 61 B9 CF`，末位补 `00`。
已加入 `tools/make_patch.py`，重新生成的 `dist/RemoPre.exe` / `RemoPre_Fix.exe` 已包含此修复。
补丁 MD5 从 `38259725…` 变为 `bafa8161…`。

### 使用

1. 把 `dist/RemoPreLauncher.exe` 和 `dist/locale_hook.dll` 一起放到游戏目录
   （即 `I:\LocalGames\Remote Presence\`）。
2. 双击 `RemoPreLauncher.exe`：默认启动同目录的 `RemoPre_Fix.exe`（窗口化补丁版）；
   若不存在则退回 `RemoPre.exe`。
3. 也可指定目标：`RemoPreLauncher.exe <目标exe> [参数...]`。
4. 启动器会等游戏退出并打印退出码；若要它立即返回，可自行删掉 `launcher.c` 末尾的 `WaitForSingleObject(pi.hProcess, INFINITE)` 重新编译。

### 已知边界

- 只 hook **静态导入表**。通过 `GetProcAddress` 动态取得函数指针，或 delay-load 的调用不在覆盖范围内（本游戏的 MFC42 是静态导入，已覆盖）。
- 只注入一次，游戏后续 `LoadLibrary` 新载入的模块不会被 patch。
- 这是进程内运行时补丁，不改 exe 文件；与 `dist/RemoPre.exe` 的窗口化字节补丁互不冲突。
- 杀软可能把 `CreateRemoteThread` 注入报为可疑行为——这是壳的正常实现，需自行放行。

---

## 九、问题四：英文/数字文字下缘溢出表格（本次新增）

### 现象

机体详情界面里，纯 ASCII 文字（`MOVING` / `RADER` / `ATTACK` / `CONTROL`、
机体型号 `6M6AFV`、数值 `1034 / 3200`）贴着格子底边，下缘压在表格线上，
看起来"底部渲染不出来"。中文标签位置正常。用户确认此问题**从一开始就存在**，
与我们的补丁无关。

### 证据链

1. 字体不是统一的 `-12`。全局字体表在 `0x465B10` 一带（`CWinApp` 构造附近）：
   - `ho` @ `0x4F0F38`：`CreateFontA(**-11**, weight=0x2BC=700, charset=0x88, face=pszFaceName)` — `push 0FFFFFFF5h` @ `0x465B74`
   - `dword_4F0F34/30/2C/28`：`-12`（400/700 各两支）
   - `dword_4F0F24` / `h`：`-15`（face=`byte_4DBB2C`）
   - `ho` 全程序只有一处读取：`0x49858E` 的 `SelectObject(hdcDst, ho)`，紧接着就是四个状态标签的绘制循环。
2. `sub_494430`（机体详情绘制）里，四个状态标签走**固定坐标**、且格子只有 9px 高：
   ```
   rc.left   = (i/2)*64 + 1;  rc.right = (i/2+1)*64;
   rc.top    = (i%2)*10 + 352; rc.bottom = (i%2)*10 + 361;   // 高 9px
   DrawTextA(hdc, off_4F07AC[i], ..., &rc, DT_CENTER);       // 0x4985A2
   // off_4F07AC = { MOVING, ATTACK, RADER, CONTROL }
   ```
   整块位置不随数据变化——两张截图的表格横线完全对齐（只差截图整体 6px 位移）。
3. **早期自测用错了字体名**（写的是 `"MS Gothic"`），导致误判 `-12 → tmHeight=12`。
   改用游戏真正的 Big5 字节 face「新細明體」`B7 73 B2 D3 A9 FA C5 E9` + charset 0x88 实测：

   | `lfHeight` | `tmHeight` | `tmAscent` | 9px 格子里 ink y（DrawText 实测） |
   |---|---|---|---|
   | `-12`（原值） | **15** | 12 | 14..18 |
   | `-11`（`ho` 原值） | **13** | **11** | **13..18（贴底）** |
   | `-10`（修正后） | 12 | 10 | 13..18 → 上移后 11..17 |

   所以 `-11` 的 `tmAscent=11` 才是"有数据时贴底"的直接原因；我们旧 hook 只处理 `-12`，`ho` 完全没被碰到。
4. 字体 fallback 是背景因素但不需处理：`CreateFontA` 的 face name 是 Big5 字节，
   GDI32 内部按系统 ACP(936) 解析，找不到「新細明體」→ 回退到 **MS Gothic**。
   中文靠字体链接系统兜底显示正常，ASCII 用 MS Gothic 字形恰好填满 12px，
   于是"只有英文/数字贴底"。系统虽装了 `mingliub.ttc`，但没有注册常规
   `PMingLiU`/`新細明體` 字体名（只有 `PMingLiU-ExtB` 等扩展名），
   所以强制换字体名反而会让 ASCII 再下移 2px，更糟。

### 修复（第二轮，本次更正）

不是"扩高格子"——那要改 88 处矩形且牵连整个布局。两处定向修正，都在 `locale_hook.dll`：

1. `CreateFontA` / `CreateFontIndirectA` 的 `-12 → -10` **保留**；
   另加 `-11 → -10`，专门收敛状态标签的 `ho`。因为 `ho` 全程序只用于这四个标签，
   改动不会波及别处的 UI。
2. 新增 `DrawTextA` IAT hook：仅当字符串**精确等于** `MOVING` / `ATTACK` / `RADER` / `CONTROL`
   时，把传入矩形复制一份、`rc.top -= 2` 再调原函数。背景色块是 `ExtTextOutA` 画的，
   不碰它，所以格子布局完全不变，只是文字上移 2px。

自测（`test_fontfix.exe` + `test_status.exe`，用游戏真实 face 字节）：

| | `-12` tmHeight/ascent | `-11` tmHeight/ascent | CONTROL ink y（9px 格子 10..19） |
|---|---|---|---|
| 未注入 | 15 / 12 | 13 / 11 | 13..18（贴底） |
| 经壳注入 | 12 / 10 | 12 / 10 | **11..17** |

`hook_log.txt` 会记录 `CreateFont height -11 -> -10` 和 `status label DrawText rect top -= 2`。

### 可配置 / 可回退

游戏目录的 `fontfix.ini`：

```ini
[fontfix]
shrink12=1     ; -12 -> -10，默认 1
shrink11=1     ; -11 -> -10（状态标签），默认 1
statusLift=2   ; 状态标签矩形上移像素，0~3，默认 2
listBoxFix=1   ; 原生 ListBox 项 Big5->Unicode，默认 1（见第十节）
```

三项字体相关改成 0 即完全回退原版表现。`listBoxFix` 单独控制列表乱码修复。
也可改 `locale_hook.c` 里的 `FONT_H_FIXED` / `g_statusLift` 后重编译。

---

## 十、问题五：最后一关「鎮壓」指令灰色（本次新增）

### 现象

最后一关把指挥车开进目标平台后，右键菜单最后一项「鎮壓」是灰色，无法点击通关。
日版老版本同位置显示「制圧」且可点击。用户确认「区域就是这个单独的平台内都算」。

### 对照逆向（繁中版 vs 日版）

日版样本已入库：`reference/RemoPre_JP_SJIS.exe`（MD5 `838797bb…`，「制圧」SJIS 58 处）。

| | 繁中版 | 日版 |
|---|---|---|
| 菜单构建 | `sub_406060` | `sub_4060B0` |
| 「鎮壓/制圧」对象构造 | `sub_4860A0` | `sub_4859B0` |
| 该对象虚表 | `off_4CBE18` | `off_4CBE10` |
| 指令可否执行的虚方法 | `+56` → `sub_486330` | `+100` → `sub_485C40` |

两个函数其余部分完全一致，只有繁中版多出一段：

```asm
mov  edx, [eax+0Bh]              ; 单位数据指针
cmp  byte ptr [edx+0CEh], 1      ; byte206 == 1 ?
jnz  short loc_48634B            ; !=1 才继续
xor  eax, eax                    ; ==1 → 直接 FALSE（菜单置灰）
add  esp, 10h
retn 4
loc_48634B:
; rc = {190, 6, 237, 25}; pt = {unit.x(+8), unit.y(+0Ah)}
call PtInRect                    ; 目标平台区域判定
```

而 `sub_406060` 多处用 `byte[unit+0CEh] == 1` 表示「己方可操作」，
玩家单位恰好满足 → 无条件返回 FALSE，后面的 `PtInRect` 永远走不到。

### 修复

最小改动：文件偏移 `0x86341`（VA `0x486341`）把 `jnz(0x75)` 改成 `jmp(0xEB)`，
无条件跳过错误前置检查。其余字节不动，文件大小不变。

已用 IDA 反编译新 exe 验证，`sub_486330` 逻辑与日版 `sub_485C40` 一致：

```c
if (a1) {
    rc = {190, 6, 237, 25};
    pt = {unit.x, unit.y};
    return PtInRect(&rc, pt);
}
return a1;
```

补丁已写入 `tools/make_patch.py`，重新生成后新 MD5 `bbc0646903a924f61f7efb870b1faa28`。
该项**在 exe 本体**，不经过注入 DLL，也不受 `fontfix.ini` 影响；想回退可把原版 `RemoPre.exe` 改名后直接用。

---

## 十一、问题六：RGT 選擇右侧列表乱码（本次新增）

### 现象

点「部隊編成」→ 点小队里机体空白处添加机体，弹出「RGT 的選擇」对话框。
右侧机体列表本应显示「第1小隊 第1分隊」「剩下了7機」，实际显示成
「材 訂 材 お訂」这类汉字/假名混杂的乱码。日版同界面正常。

### 证据链

1. 先把乱码形态做编码互解实验，确认是**编码错位**而非缺字：
   - Big5 `第1小隊 第1分隊` = `B2 C4 31 A4 70 B6 A4 20 B2 C4 31 A4 C0 B6 A4`
   - 按 GBK(cp936) 解 → `材1釘 材1だ釘`（`B2 C4→材`、`B6 A4→釘`、`A4 C0→だ`），与截图字形一致。
2. IDA 确认 exe 内字符串表在 `0x4F0A2C` 起：`第-分隊`/`第%d分隊`/`第-小隊`/`第%d小隊`，全是标准 Big5。
3. 全局字体 `0x465BA6` 等 7 个 `CreateFontA` 全是 `charset=0x88`（BIG5），字体名 `pszFaceName` = Big5 的「新細明體」，不是字体问题。
4. 用 GDI 实测：把 Big5 字节直接交给 `DrawTextA` + `charset=0x88` 字体，**渲染正常**。所以自绘路径没问题。
5. 真正的路径在 RGT 对话框类（虚表 `off_4CD038`）`sub_49A0xx`：

```asm
mov  ecx, [ebx+0DAh]        ; ListBox 句柄
push eax; lParam            ; Big5 字符串「第1小隊 第1分隊」
push 0; wParam
push 180h; Msg              ; LB_ADDSTRING
push ecx; hWnd
call ds:SendMessageA        ; ← 原生控件按系统 ACP(936) 解读
```

   0x49A376 与 0x49A3D4 两处 `LB_ADDSTRING`。原生 ListBox 是 USER32 控件，
   USER32 内部把 A 版本项文本按系统 ACP(936) 转 UTF-16 存储：
   `B2 C4 31 A4 70 B6 A4` → `U+6750(材) U+0031 U+E616 U+9489(釘)`，正是截图乱码。

### 修复

在 `locale_hook.dll` 里 hook `SendMessageA`：
仅当 `Msg == LB_ADDSTRING / LB_INSERTSTRING` 且项文本含高位字节时，
按 CP950 把 Big5 转成 UTF-16，改调 `SendMessageW`。纯 ASCII 项原样放行。
列表控件直接拿到正确 Unicode，显示与系统区域设置无关。

自测（`test_listbox.exe`，创建一个原生 ListBox 加 Big5 项后 `LB_GETTEXTW` 读回）：

| | 读回码点 |
|---|---|
| 未注入 | `U+6750 U+0031 U+E616 U+9489`（材 1 釘） |
| 经壳注入 | `U+7B2C U+0031 U+5C0F U+968A`（第 1 小隊） |

`hook_log.txt` 会记录 `ListBox item Big5->Unicode via SendMessageW` 及原始字节→码点。

### 可配置 / 可回退

`fontfix.ini` 的 `listBoxFix=0` 可关闭，恢复原版乱码表现。

---

## 十二、问题七：3D 高低差地图整体偏红（曾尝试修复，已回退）

### 现象

打开「高低差地圖」视图（D3DRM 3D 俯视地图），整体色调偏红。用户反馈出现时机不确定。

> **结论先行（实机反馈后更正）**：曾经用守护线程把色深标志 clamp 回 8，
> 实机结果是**高低差地图完全不可见 + 战场地形出现雪花斑点**，比原来的偏红严重得多。
> 该方案已撤销，`colorDepthFix` 默认改回 0。偏红问题重新标记为**未修复**，
> 保留下述证据链供后续在正确的方向上继续（D3DRM 表面/像素格式，而不是伪造标志）。

### 证据链

1. 定位到 3D 地图初始化 `sub_402750`（VA，繁中），它用 Direct3D Retained Mode 建场景。
2. **用日版样本对照**：日版对应函数 `sub_402790`（`3DMapMode` 字符串 `0x4D80E4` 的 xref），
   两者函数体**逐字节等价**——颜色/光照/背景常量完全相同。所以这不是繁中版翻译 bug，
   而是运行时环境差异。
3. 色深标志 `dword_4F0F70`（VA `0x4F0F70`，日版 `dword_4F5028`）决定渲染分支：

   ```c
   // sub_402750
   if ( dword_4F0F70 >= 0x10 )
       SetBackdrop(v5, 0xFF4C4C4C);   // 高色深：灰
   else
       SetBackdrop(v5, 0xFF000000);   // 8-bit：黑
   ```

   `sub_405400`（D3DRM 像素格式枚举回调）、`sub_4030B0`（右键菜单）、`sub_434CC0`（Config 基准）
   都按 `dword_4F0F70` 分支。`sub_434CC0` 里 `3*(bpp>>3)+1997` 是 8/16/24/32-bit 四组单选按钮，
   证明该标志就是显示色深位。
4. **窗口化补丁是诱因**：把自己窗口化时把 `dword_4F0F74` 从 `0x13` 改成 `0x08`，
   恰好置位 bit3。`sub_464F00` 里：

   ```c
   if ( (dword_4F0F74 & 8) != 0 || !SetDisplayMode(800, 600, 8, 0, 0) ) { ... }
   ```

   bit3=1 → 短路跳过 `SetDisplayMode(..., 8, ...)` → 显示模式保持桌面 32-bit。
5. `sub_44BED0` 用 `GetDisplayMode` 读回色深写入 `dword_4F0F70`（`mov [4F0F70], eax` @ `0x44BFB0`），
   于是标志变成 32；D3DRM 按高色深路径渲染 → 整体偏红。原版全屏强制 8-bit 时该值为 8。

### 失败的修复尝试（已撤销）

曾在 `locale_hook.dll` 里加守护线程（`ColorDepthThread`），周期读取 exe 固定 VA
`0x4F0F70`，把非 8 的值 clamp 回 **8**，每 120ms 守住，`__try/__except` 保护。

单元测试（`test_colordepth.exe` 提交一页并写 32）显示标志确实被改成了 8，
但**单元测试通过 ≠ 实机正确**。实机结果：高低差地图不可见、地形雪花斑点。

### 为什么错

色深标志必须与**实际 DirectDraw 表面格式**一致。窗口化补丁跳过了
`SetDisplayMode(800,600,8)`，物理表面是桌面 32-bit；单方面把逻辑标志改成 8，
等于告诉 D3DRM「你在 8-bit 调色板模式」，而它实际面对的是 32-bit RGB 表面。
D3DRM 按索引色渲染到真彩表面 → 颜色全错、地图不可见、雪花斑点。

一句话：**标志是显示模式的事实描述，不是可以伪造的输入**。改标志不改变表面格式。

### 现状 / 可配置

- `fontfix.ini` 的 `colorDepthFix` 默认 **0**（不干预）：色深标志保持 32，
  回到「地图可见、整体偏红」的可玩状态。这是当前发布配置。
- `colorDepthFix=1` 仅保留作对照实验，**不要在日常游戏时开启**。
- 真正要消除偏红，正确方向是让 D3DRM 在 32-bit 表面下按高色深分支正确渲染
  （像素格式枚举回调 `sub_405400` / 材质光照），或让窗口化后真的切到 8-bit 表面，
  而不是改标志。留待后续。

### 跨系统反馈线索（2026-12-14 补充，尚未定论）

多名测试者反馈同一构建在不同 Windows 版本上表现不同：

| 系统 | 反馈现象（色深标志保持 32，`colorDepthFix=0`） |
|---|---|
| Win10 | 3D 高低差地图整体偏红 |
| Win11 | 无红色问题，显示正常 |
| 另有反馈 | 出现「彻底黑了」 |

而 `colorDepthFix=1`（clamp 回 8）那版：部分人反馈地图不可见 + 雪花斑点，也有人反馈全黑。

**推断**：偏红不是数据/翻译 bug（日版逐字节对照已排除），而是 D3DRM / DirectDraw 在
不同 Windows 版本上的**像素格式枚举、nSurfaceCaps 或驱动行为差异**。同一个标志值 32，
在 Win10 与 Win11 上可能拿到不同的实际表面格式，导致渲染路径不同。
这解释了为什么单方面改标志既不能稳定修好、又会引入新的显示异常。

**待验证**：需要同一构建在 Win10/Win11 上的 `hook_log.txt` 与显卡/驱动信息对照。
已备好对照实验包 `dist/RemotePresence_ColorClamp_Experiment.zip`（即撤回的
`colorDepthFix=1` 版本，DLL 与 git 历史 `53cb8c3` 逐字节一致），用于分发收集跨系统表现。

### 实机截图证据（2026-12-14，两份，来自不同测试者）

**截图 A（紫红地图）**：主视图 2D 地形正常（棕褐沙漠、纹理清晰）；弹出的「高低差地圖」
3D 窗口背景为中灰，曲面呈**紫红/洋红**而非纯红，且**地形起伏、建筑/围墙轮廓的几何细节都在**。

**截图 B（黑屏 + 雪花）**：标题「BULLET SHOT」画面，主视图地形几乎全黑，
**左侧残存一片彩色雪花噪点，噪点轮廓恰好是地形斜坡的边缘**；单位精灵（坦克/运输机）、
数字标签、右侧驾驶员头像与数据面板、右上角小地图视窗框全部正常，小地图内部同样是黑底雪花。

**从截图修正的判断（重要）**：

1. 两张图的**地形几何数据都没有丢失**——A 能看到地形起伏和建筑的立体形状，B 的雪花
   形状正好勾出地形轮廓。问题不是「没渲染」，而是**颜色解码错误**：8-bit 调色板索引
   被当成 32-bit RGB 直接解释，于是索引值变成随机色块（雪花）或集中在紫红区间。
2. **只有地形层受影响**：单位精灵、人物头像、文字 UI、小地图边框全部正常。这些走的是
   真彩/BMP 路径，只有地形贴图依赖 8-bit 调色板表面。这解释了为什么显示异常是
   「局部」的而不是整屏花屏。
3. 「偏红 / 紫红 / 全黑 + 雪花」很可能是**同一个根因的不同程度表现**：调色板表面在当前
   显示模式下是否有效、索引落到哪一段，决定了具体呈现为哪一种。这比之前认为的
   「Win10 偏红、Win11 正常是两个独立现象」更统一。
4. 用户本机正常、他人异常 → 差异来自**显卡驱动 / DirectDraw 兼容层 / Windows 版本**
   对「在 32-bit 桌面上模拟 8-bit 调色板表面」的支持程度不同。

**下一步（线索级，尚未动手改代码）**：

- 收集异常机器的 `hook_log.txt` + OS 版本 + 显卡型号/驱动版本，与正常机器对照。
- 用对照实验包验证 `colorDepthFix=1` 在这些机器上是改善还是恶化。
- 真正的修复方向应从**地形贴图的表面创建/调色板加载**入手（IDA 定位加载地形 BMP/palette
  的代码，看它假设的位深度），而不是再动色深标志——上次动标志的失败已经证明此路不通。
- ⚠️ 在没有异常机器可复现、也没有新反编译证据前，**不要凭推测再改 DLL**。

---

## 十三、问题八：偶发 C0000005（本次新增）

### 现象

用户反馈出现过一次 `0xC0000005`（访问违规），难以复现。

### 根因（高危点）

上一轮为修 RGT 列表乱码新增的 `SendMessageA` hook 里：

```c
if ( Msg == LB_ADDSTRING || Msg == LB_INSERTSTRING ) {
    LPCSTR s = (LPCSTR)lParam;
    if ( HasHighByte(s) ) ...   /* 直接解引用 lParam */
}
```

问题：
1. `LB_ADDSTRING` = `0x180`，与 `CB_ADDSTRING`（ComboBox）**同值**；该 hook 作用于进程内所有模块，
   其他控件/自绘代码若以非字符串指针作 `lParam` 发该消息，直接解引用即访问违规。
2. `HasHighByte` 原为无上限扫描，遇到无 NUL 结尾的缓冲区会一路读到未提交页 → C0000005。

### 修复

1. 加窗口类校验：`IsWindow(hWnd) && GetClassNameA(...) == "ListBox"` 才处理；
2. `HasHighByte` 加 512 字节扫描上限；
3. 新增限长转换 `Big5ToWideN(s, 512)`，避免 `MultiByteToWideChar(s, -1)` 无界读。

三项都在 `locale_hook.c`，不影响 ListBox 修复本身（自测仍通过：注入后读回 `第 1 小隊`）。

---

## 十四、exe 二进制补丁迁移到 DLL + 全屏/窗口可配置（本次新增）

### 背景

此前二进制改动是**静态打进 exe** 的：分发 `RemoPre_Fix.exe`（原版 + 4 处补丁），启动器拉起它。
两个新问题让这个方案不够用：

1. 有反馈称**全屏独占下颜色反而正常**，希望窗口/全屏可切换；静态补丁写死了窗口化，无法切回。
2. 分发"改过的 exe"总让人生疑，希望主程序保持原版、修复都集中在壳里。

### 方案

把 `make_patch.py` 的 4 处补丁从"写 exe 文件"改为"写进程内存"，时机放在
`PatchThread` 里、**ready 事件之前**——此时启动器还挂着我们，游戏自己的启动代码
尚未执行，运行时改内存与静态补丁完全等价。

`RemoPre.exe` 的关键属性（本次用 Python 解析 PE 头确认）：

| 项 | 值 | 意义 |
|---|---|---|
| Machine | `0x14C` (i386) | 32 位 |
| ImageBase | `0x400000` | 固定基址 |
| DllCharacteristics | `0x0` | **无 ASLR**，地址恒定 |
| SectionAlign / FileAlign | `0x1000` / `0x1000` | 文件偏移与 RVA 差值 = `0x400000` |

由此得到文件偏移 → 运行时 VA 的换算（`VA = 文件偏移 + 0x400000`）：

| 文件偏移 | 运行时 VA | 原字节 | 新字节 | 作用 |
|---|---|---|---|---|
| `0x64960` | `0x464960` | `13` | `08` | `dword_4F0F74` 全局协作级标志 |
| `0x64968` | `0x464968` | `13` | `08` | `SetCooperativeLevel` 的 `push` 参数 |
| `0x86341` | `0x486341` | `75` | `EB` | `sub_486330` `jnz→jmp`，跳过错误的 `byte206==1` 提前返回 |
| `0xD8EEC` | `0x4D8EEC` | `91 53 91 CC 83 7D 83 62 83` | `A5 FE C5 E9 A6 61 B9 CF 00` | `全体マップ`(SJIS) → `全體地圖`(Big5) |

实现要点（`src/locale_hook.c`）：

- `ApplyExeBytes(va, bytes, len, desc)`：`VirtualProtect` 临时改 `PAGE_EXECUTE_READWRITE`，
  `memcpy` 写入，`FlushInstructionCache`，再恢复原保护；全程 `__try/__except` 包裹，
  地址不可访问时绝不崩溃（这正是自测程序里地址未提交却不崩的原因）。
- **无条件写目标字节**：不校验原值。这带来两个好处——
  ① 原版 exe 与已打补丁的 Fix 版结果一致；② `windowed=0` 能把 Fix 版**改回** `0x13` 全屏。
- 前两处由 `windowed` 决定写 `0x08`（窗口）还是 `0x13`（全屏）；
  后两处（鎮壓、`???` 标题）与显示模式无关，始终应用。
- 每处补丁的 `原字节->新字节` 写入 `hook_log.txt`，便于核对。

启动器同步调整（`src/launcher.c`）：默认目标从 `RemoPre_Fix.exe` 改为 `RemoPre.exe`，
找不到原版才回退到 Fix 版（兼容已有目录）。至此分发只需原版 exe + 壳。

### 验证

- **字节链**：直接比对两 exe，差异恰好只有上述 4 处共 12 字节；PE 头确认 VA 换算与无 ASLR。
- **注入链**：`test_hook.exe` 注入实测，补丁线程正常执行、日志正常写出，
  记录到 `exe patch VA=0x464960 00->08` 等四行（`00` 是测试进程未提交内存的读取值，
  真实 exe 该处为 `13`，会自动记录成 `13->08`）。SEH 保护生效，无崩溃。
- **端到端**：需在**游戏本体**（有完整数据）上双击 `RemoPreLauncher.exe` 运行一次，
  查 `hook_log.txt` 中四行 `exe patch` 的左边是否为原字节 `13/13/75/…`。
  本次自动化环境权限不足（`VirtualAllocEx` 返回 `5 = ACCESS_DENIED`，非提权 shell
  无法对游戏进程注入），故端到端留待实机确认——用户手动双击是提权运行的，不受此限。

### 可配置 / 可回退

`fontfix.ini` 的 `windowed`：

- `windowed=1`（默认）：窗口化，等价于旧 Fix 版行为（`0x13→0x08`）；
- `windowed=0`：全屏独占，写回 `0x13`，跳过补丁即原版显示模式。有反馈全屏下 3D 地图颜色正常，
  遇到高低差地图偏红/发黑的用户可试此模式（代价是回到全屏独占）。

回退兜底：exe 本体始终是原版，删掉壳直接双击 `RemoPre.exe` 即完全恢复原版行为
（中文会乱码，但确认"是否补丁导致的问题"时很有用）。
