/*
 * locale_hook.dll - x86 only
 *
 * 给 RemoPre.exe 注入用：通过改写进程内各模块的导入表(IAT)，
 * 把 ANSI 代码页相关的 API 重定向到 CP950 (Big5)，
 * 并把错误指定的 SHIFTJIS_CHARSET(0x80) 字体改成 CHINESEBIG5_CHARSET(0x88)。
 *
 * 注意：0x88 其实是 CHINESEBIG5_CHARSET，不是 SHIFTJIS_CHARSET。
 *       游戏数据本身是 Big5，字体名「新細明體」也是 Big5，
 *       真正错位的是 MFC / USER32 在 ANSI->UTF16 转换时使用的 CP_ACP(=936)。
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <string.h>
#include <stdio.h>

#define TARGET_CP       950
#define TARGET_LCID     0x0404          /* zh-TW */
#define BIG5_CHARSET    0x88            /* CHINESEBIG5_CHARSET */
#define SJIS_CHARSET    0x80            /* SHIFTJIS_CHARSET */

static HMODULE g_hDll = NULL;
static HANDLE  g_hReady = NULL;

/* ---- 原始函数指针（从系统 DLL 直接取，不走被改写的 IAT） ---- */
typedef UINT   (WINAPI *FN_GETACP)(void);
typedef LCID   (WINAPI *FN_GETLCID)(void);
typedef LANGID (WINAPI *FN_GETLANGID)(void);
typedef int    (WINAPI *FN_MB2WC)(UINT, DWORD, LPCSTR, int, LPWSTR, int);
typedef int    (WINAPI *FN_WC2MB)(UINT, DWORD, LPCWSTR, int, LPSTR, int, LPCSTR, BOOL *);
typedef BOOL   (WINAPI *FN_GETCPINFO)(UINT, LPCPINFO);
typedef BOOL   (WINAPI *FN_GETCPINFOEXA)(UINT, DWORD, LPCPINFOEXA);
typedef BOOL   (WINAPI *FN_GETCPINFOEXW)(UINT, DWORD, LPCPINFOEXW);
typedef int    (WINAPI *FN_GETLOCALEINFOA)(LCID, LCTYPE, LPSTR, int);
typedef int    (WINAPI *FN_GETLOCALEINFOW)(LCID, LCTYPE, LPWSTR, int);
typedef HFONT  (WINAPI *FN_CREATEFONTA)(int, int, int, int, int, DWORD, DWORD,
                                        DWORD, DWORD, DWORD, DWORD, DWORD,
                                        DWORD, LPCSTR);
typedef HFONT  (WINAPI *FN_CREATEFONTINDIRECTA)(const LOGFONTA *);
typedef int    (WINAPI *FN_MESSAGEBOXA)(HWND, LPCSTR, LPCSTR, UINT);
typedef int    (WINAPI *FN_MESSAGEBOXEXA)(HWND, LPCSTR, LPCSTR, UINT, WORD);
typedef int    (WINAPI *FN_MESSAGEBOXW)(HWND, LPCWSTR, LPCWSTR, UINT);
typedef BOOL   (WINAPI *FN_SETWINDOWTEXTA)(HWND, LPCSTR);
typedef BOOL   (WINAPI *FN_SETWINDOWTEXTW)(HWND, LPCWSTR);
typedef HWND   (WINAPI *FN_CREATEWINDOWEXA)(DWORD, LPCSTR, LPCSTR, DWORD,
                                            int, int, int, int, HWND, HMENU,
                                            HINSTANCE, LPVOID);
typedef HWND   (WINAPI *FN_CREATEWINDOWEXW)(DWORD, LPCWSTR, LPCWSTR, DWORD,
                                            int, int, int, int, HWND, HMENU,
                                            HINSTANCE, LPVOID);
typedef int    (WINAPI *FN_GETMENUSTRINGA)(HMENU, UINT, LPSTR, int, UINT);
typedef int    (WINAPI *FN_GETMENUSTRINGW)(HMENU, UINT, LPWSTR, int, UINT);
typedef int    (WINAPI *FN_DRAWTEXTA)(HDC, LPCSTR, int, LPRECT, UINT);
typedef LRESULT (WINAPI *FN_SENDMESSAGEA)(HWND, UINT, WPARAM, LPARAM);
typedef LRESULT (WINAPI *FN_SENDMESSAGEW)(HWND, UINT, WPARAM, LPARAM);

static FN_MB2WC             realMB2WC;
static FN_WC2MB             realWC2MB;
static FN_GETCPINFO         realGetCPInfo;
static FN_GETCPINFOEXA      realGetCPInfoExA;
static FN_GETCPINFOEXW      realGetCPInfoExW;
static FN_GETLOCALEINFOA    realGetLocaleInfoA;
static FN_GETLOCALEINFOW    realGetLocaleInfoW;
static FN_CREATEFONTA       realCreateFontA;
static FN_CREATEFONTINDIRECTA realCreateFontIndirectA;
static FN_MESSAGEBOXW       realMessageBoxW;
static FN_SETWINDOWTEXTW    realSetWindowTextW;
static FN_CREATEWINDOWEXW   realCreateWindowExW;
static FN_GETMENUSTRINGW    realGetMenuStringW;
static FN_GETMENUSTRINGA    realGetMenuStringA;
static FN_DRAWTEXTA         realDrawTextA;
static FN_SENDMESSAGEA      realSendMessageA;
static FN_SENDMESSAGEW      realSendMessageW;

/* ---- hook 实现 ---- */
static UINT WINAPI hookGetACP(void) { return TARGET_CP; }

static LCID WINAPI hookGetSystemDefaultLCID(void) { return TARGET_LCID; }
static LCID WINAPI hookGetUserDefaultLCID(void) { return TARGET_LCID; }
static LANGID WINAPI hookGetSystemDefaultLangID(void) { return (LANGID)TARGET_LCID; }
static LANGID WINAPI hookGetUserDefaultLangID(void) { return (LANGID)TARGET_LCID; }

static int WINAPI hookMB2WC(UINT cp, DWORD flags, LPCSTR in, int cb, LPWSTR out, int cch)
{
    if (cp == CP_ACP || cp == CP_THREAD_ACP) cp = TARGET_CP;
    return realMB2WC(cp, flags, in, cb, out, cch);
}

static int WINAPI hookWC2MB(UINT cp, DWORD flags, LPCWSTR in, int cch,
                            LPSTR out, int cb, LPCSTR def, BOOL *used)
{
    if (cp == CP_ACP || cp == CP_THREAD_ACP) cp = TARGET_CP;
    return realWC2MB(cp, flags, in, cch, out, cb, def, used);
}

static BOOL WINAPI hookGetCPInfo(UINT cp, LPCPINFO info)
{
    if (cp == CP_ACP || cp == CP_THREAD_ACP) cp = TARGET_CP;
    return realGetCPInfo(cp, info);
}

static BOOL WINAPI hookGetCPInfoExA(UINT cp, DWORD flags, LPCPINFOEXA info)
{
    if (cp == CP_ACP || cp == CP_THREAD_ACP) cp = TARGET_CP;
    return realGetCPInfoExA(cp, flags, info);
}

static BOOL WINAPI hookGetCPInfoExW(UINT cp, DWORD flags, LPCPINFOEXW info)
{
    if (cp == CP_ACP || cp == CP_THREAD_ACP) cp = TARGET_CP;
    return realGetCPInfoExW(cp, flags, info);
}

static int WINAPI hookGetLocaleInfoA(LCID lcid, LCTYPE type, LPSTR buf, int cch)
{
    if (lcid == LOCALE_SYSTEM_DEFAULT || lcid == LOCALE_USER_DEFAULT) lcid = TARGET_LCID;
    if (type == LOCALE_IDEFAULTANSICODEPAGE) {
        if (buf && cch >= 4) { strcpy(buf, "950"); return 4; }
    }
    return realGetLocaleInfoA(lcid, type, buf, cch);
}

static int WINAPI hookGetLocaleInfoW(LCID lcid, LCTYPE type, LPWSTR buf, int cch)
{
    if (lcid == LOCALE_SYSTEM_DEFAULT || lcid == LOCALE_USER_DEFAULT) lcid = TARGET_LCID;
    if (type == LOCALE_IDEFAULTANSICODEPAGE) {
        if (buf && cch >= 4) { wcscpy(buf, L"950"); return 4; }
    }
    return realGetLocaleInfoW(lcid, type, buf, cch);
}

/* ---- 字体高度修正 ----
 * 游戏按 -12 (tmHeight=12) 设计，但格子矩形只有 10px 高（IDA: 88 次 DrawTextA
 * 中 67 次 rc 高 10px）。原版日文 Windows 上 -12 映射到 12px 点阵字体，墨迹
 * 只有 9~10px，正好装进格子。现代系统映射到 12px TrueType，墨迹占满 12px，
 * 底部溢出 2px 压到格子线上 -> 「文字下缘溢出表格」。
 * 把 -12 收敛到 -10 (tmHeight=10)，让文字重新完整落进 10px 格子。
 * 只动 -12，其他字号(-18/-20 大标题等)保持原样。
 *
 * 可通过同目录 fontfix.ini 调整/关闭：
 *   [fontfix]
 *   shrink12=1     ; 1=把 -12 改 -10 (默认)，0=关闭
 */
#define FONT_H_GAME    (-12)
#define FONT_H_GAME2   (-11)   /* 四个状态标签专用字体 ho：IDA 0x465B74 push -11 */
#define FONT_H_FIXED   (-10)

static int g_shrink12 = 1;   /* 默认开启 */
static int g_shrink11 = 1;   /* -11 -> -10，专治状态标签贴底 */
static int g_statusLift = 2; /* DrawText 矩形上移 px，0=关闭；2 时 9px 格上下各留 2px */
static int g_fontFixCount = 0;
static int g_statusDrawLogged = 0;
static int g_listboxFix = 1;        /* fontfix.ini: listBoxFix，原生列表控件 Big5->Unicode */
static int g_listboxFixLogged = 0;

/* 高低差 3D 地图颜色修正（已证实有害，默认关闭）：
 * 窗口化补丁把 dword_4F0F74 从 13h 改成 08h，使 SetDisplayMode(800,600,8)
 * 被跳过，物理显示表面停留在桌面 32-bit；sub_44BED0 用 GetDisplayMode 读回
 * 32 写进游戏内部色深标志 dword_4F0F70 (VA 0x4F0F70)。
 *
 * 曾经尝试把该标志 clamp 回 8，结果是【逻辑标志=8 / 物理表面=32-bit】的
 * 不一致：D3DRM 按 8-bit 调色板索引去渲染 32-bit 表面，实机表现为
 * 高低差地图完全不可见 + 战场地形出现雪花斑点，比原来的整体偏红更糟。
 * 结论：色深标志必须与实际显示模式一致，单方面改标志是错误方向。
 *
 * 现在默认 0（不干预），让色深标志保持 32，回到"地图可见但偏红"的状态。
 * 保留 1 这个开关仅供后续对照实验；真正要消除偏红，需要在 32-bit 路径上
 * 处理 D3DRM 的像素格式/材质/光照，而不是伪造 8-bit 标志。 */
static int g_colorDepthFix = 0;

/* ---- exe 运行时补丁：把 make_patch.py 原先写死在 RemoPre_Fix.exe 里的
 * 4 处改动搬进 DLL，这样分发时 exe 可以用原版，窗口/全屏也能配置。
 *
 * RemoPre.exe 无 ASLR（DllCharacteristics=0），ImageBase=0x400000，
 * .text/.data 的「文件偏移 + 0x400000」就是运行时 VA：
 *   文件 0x64960 -> VA 0x464960  (全局标志 dword_4F0F74)
 *   文件 0x64968 -> VA 0x464968  (SetCooperativeLevel 参数)
 *   文件 0x86341 -> VA 0x486341  (最后一关鎮壓 bug)
 *   文件 0xD8EEC -> VA 0x4D8EEC  (??? 标题 Shift-JIS -> Big5)
 *
 * 补丁在 PatchThread 里、ready 事件之前执行；此时启动器还挂着我们，
 * 游戏自己的启动代码尚未跑到这些指令，所以运行时改内存等价于静态补丁。
 *
 * 无条件写目标字节（幂等）：无论 exe 是原版还是已打补丁的 Fix 版，
 * 结果都一致；windowed=0 甚至能把 Fix 版改回全屏。 */
static int g_windowed = 1;   /* fontfix.ini: windowed，默认 1=窗口化(与旧 Fix 版一致) */
static char g_exePatchLog[1024] = "";

/* 实时记录一次字体高度修正到 hook_log.txt */
static void LogFontFix(int oldH, int newH)
{
    WCHAR path[MAX_PATH], *slash;
    HANDLE fh;
    DWORD written;
    char line[96];
    int n;
    if (!GetModuleFileNameW(g_hDll, path, MAX_PATH)) return;
    slash = wcsrchr(path, L'\\');
    if (!slash) return;
    wcscpy(slash + 1, L"hook_log.txt");
    fh = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL,
                     OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (fh == INVALID_HANDLE_VALUE) return;
    SetFilePointer(fh, 0, NULL, FILE_END);
    n = wsprintfA(line, "CreateFont height %d -> %d (fit 10px cell)\r\n", oldH, newH);
    WriteFile(fh, line, n, &written, NULL);
    CloseHandle(fh);
}

/* 状态标签的 DrawText 修正只记录一次，供 hook_log.txt 验证 */
static void LogStatusDraw(void)
{
    WCHAR path[MAX_PATH], *slash;
    HANDLE fh;
    DWORD written;
    char line[96];
    int n;
    if (g_statusDrawLogged) return;
    g_statusDrawLogged = 1;
    if (!GetModuleFileNameW(g_hDll, path, MAX_PATH)) return;
    slash = wcsrchr(path, L'\\');
    if (!slash) return;
    wcscpy(slash + 1, L"hook_log.txt");
    fh = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL,
                     OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (fh == INVALID_HANDLE_VALUE) return;
    SetFilePointer(fh, 0, NULL, FILE_END);
    n = wsprintfA(line, "status label DrawText rect top -= %d\r\n", g_statusLift);
    WriteFile(fh, line, n, &written, NULL);
    CloseHandle(fh);
}

static int FIX_HEIGHT(int h)
{
    int fixed = 0;
    if (g_shrink12 && h == FONT_H_GAME) fixed = 1;
    if (g_shrink11 && h == FONT_H_GAME2) fixed = 1;
    if (fixed) {
        if (g_fontFixCount < 12)   /* 避免刷屏，只记前 12 次 */
            LogFontFix(h, FONT_H_FIXED);
        g_fontFixCount++;
        return FONT_H_FIXED;
    }
    return h;
}

static void LoadFontFixConfig(void)
{
    WCHAR path[MAX_PATH], *slash;
    if (!GetModuleFileNameW(g_hDll, path, MAX_PATH)) return;
    slash = wcsrchr(path, L'\\');
    if (!slash) return;
    wcscpy(slash + 1, L"fontfix.ini");
    g_shrink12   = GetPrivateProfileIntW(L"fontfix", L"shrink12",   1, path);
    g_shrink11   = GetPrivateProfileIntW(L"fontfix", L"shrink11",   1, path);
    g_statusLift = GetPrivateProfileIntW(L"fontfix", L"statusLift", 2, path);
    if (g_statusLift < 0) g_statusLift = 0;
    if (g_statusLift > 3) g_statusLift = 3;
    g_listboxFix = GetPrivateProfileIntW(L"fontfix", L"listBoxFix", 1, path);
    g_colorDepthFix = GetPrivateProfileIntW(L"fontfix", L"colorDepthFix", 0, path);
    g_windowed = GetPrivateProfileIntW(L"fontfix", L"windowed", 1, path) ? 1 : 0;
}

static HFONT WINAPI hookCreateFontA(int h, int w, int esc, int orient, int weight,
                                    DWORD italic, DWORD underline, DWORD strike,
                                    DWORD charset, DWORD outp, DWORD clip,
                                    DWORD qual, DWORD pitch, LPCSTR face)
{
    if (charset == SJIS_CHARSET) charset = BIG5_CHARSET;
    h = FIX_HEIGHT(h);
    return realCreateFontA(h, w, esc, orient, weight, italic, underline, strike,
                           charset, outp, clip, qual, pitch, face);
}

static HFONT WINAPI hookCreateFontIndirectA(const LOGFONTA *lf)
{
    LOGFONTA tmp;
    if (!lf) return realCreateFontIndirectA(lf);
    tmp = *lf;
    if (tmp.lfCharSet == SJIS_CHARSET) tmp.lfCharSet = BIG5_CHARSET;
    tmp.lfHeight = FIX_HEIGHT(tmp.lfHeight);
    return realCreateFontIndirectA(&tmp);
}

/* MessageBoxA: USER32 按 CP_ACP 把 ANSI 转 UTF16，在简体系统上必然乱码。
 * 这里直接用 CP950 转成 UTF16 再调 MessageBoxW。 */
static int WINAPI hookMessageBoxA(HWND hWnd, LPCSTR text, LPCSTR caption, UINT type)
{
    LPWSTR wt = NULL, wc = NULL;
    int n, ret;

    n = realMB2WC(TARGET_CP, 0, text, -1, NULL, 0);
    if (n > 0) {
        wt = (LPWSTR)LocalAlloc(LMEM_FIXED, (size_t)n * sizeof(WCHAR));
        if (wt) realMB2WC(TARGET_CP, 0, text, -1, wt, n);
    }
    n = realMB2WC(TARGET_CP, 0, caption, -1, NULL, 0);
    if (n > 0) {
        wc = (LPWSTR)LocalAlloc(LMEM_FIXED, (size_t)n * sizeof(WCHAR));
        if (wc) realMB2WC(TARGET_CP, 0, caption, -1, wc, n);
    }
    ret = realMessageBoxW(hWnd, wt, wc, type);
    if (wt) LocalFree(wt);
    if (wc) LocalFree(wc);
    return ret;
}

static int WINAPI hookMessageBoxExA(HWND hWnd, LPCSTR text, LPCSTR caption,
                                    UINT type, WORD lang)
{
    return hookMessageBoxA(hWnd, text, caption, type);
}

/* 标题栏：USER32 内部用系统 ANSI 代码页把 ANSI 标题转成 UTF-16 存起来，
 * 不经过我们 hook 的 MultiByteToWideChar 导出，所以必须拦 A 版本调用点。
 * 这里显式按 CP950 转换后调用 W 版本。 */
static LPWSTR Big5ToWideN(LPCSTR s, int maxBytes)
{
    int n;
    LPWSTR w;
    if (!s) return NULL;
    /* 显式给出字节数上限，避免 -1 在字符串无 NUL 时无限读 */
    n = realMB2WC(TARGET_CP, 0, s, maxBytes, NULL, 0);
    if (n <= 0) return NULL;
    w = (LPWSTR)LocalAlloc(LMEM_FIXED, (size_t)n * sizeof(WCHAR));
    if (!w) return NULL;
    if (realMB2WC(TARGET_CP, 0, s, maxBytes, w, n) <= 0) { LocalFree(w); return NULL; }
    return w;
}

static LPWSTR Big5ToWide(LPCSTR s)
{
    return Big5ToWideN(s, -1);
}

/* 原生 ListBox 的乱码修复：
 *
 * RGT 選擇对话框（sub_49A0xx，虚表 off_4CD038）用
 *   SendMessageA(hList, LB_ADDSTRING, 0, (LPCSTR)Big5字符串)
 * 添加列表项（IDA 0x49A376 / 0x49A3D4）。ListBox 是系统控件，
 * USER32 内部按系统 ACP(936) 把 ANSI 项转成 UTF-16 存储，
 * 于是 Big5 的「第1小隊」(B2 C4 31 A4 70 B6 A4) 被按 GBK 解读成
 * 「材1釘」之类，显示为乱码。
 *
 * 这里在 A 版本入口把项文本按 CP950 转成 UTF-16，改调 SendMessageW，
 * 让列表控件直接拿到正确的 Unicode 项。只处理 LB_ADDSTRING /
 * LB_INSERTSTRING 且文本含高位字节（Big5 汉字）的情况，纯 ASCII 项原样放行。
 */
/* C0000005 防护：最多扫 512 字节。若 lParam 实际不是字符串指针，
 * 无上限的 strlen 式扫描会一路读到未提交页触发访问违规。 */
#define LB_STR_SCAN_MAX  512

static int HasHighByte(LPCSTR s)
{
    int i;
    if (!s) return 0;
    for (i = 0; i < LB_STR_SCAN_MAX; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == 0) return 0;
        if (c >= 0x80) return 1;
    }
    return 0;   /* 超过上限仍无 NUL：视为非字符串，放行原路径 */
}

static void LogListBoxFix(LPCSTR s, LPWSTR w)
{
    char line[256];
    int n = 0, i;
    WCHAR path[MAX_PATH], *slash;
    HANDLE fh;
    DWORD written;

    if (!g_listboxFixLogged) {
        n += wsprintfA(line + n, "ListBox item Big5->Unicode via SendMessageW\r\n");
        g_listboxFixLogged = 1;
        if (s && w) {
            n += wsprintfA(line + n, "  raw:");
            for (i = 0; s[i] && i < 14; i++)
                n += wsprintfA(line + n, " %02X", (unsigned char)s[i]);
            n += wsprintfA(line + n, " -> U+");
            for (i = 0; w[i] && i < 8; i++)
                n += wsprintfA(line + n, "%s%04X", i ? " " : "", (unsigned)w[i]);
            n += wsprintfA(line + n, "\r\n");
        }
        if (GetModuleFileNameW(g_hDll, path, MAX_PATH)) {
            slash = wcsrchr(path, L'\\');
            if (slash) {
                wcscpy(slash + 1, L"hook_log.txt");
                fh = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL,
                                 OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
                if (fh != INVALID_HANDLE_VALUE) {
                    SetFilePointer(fh, 0, NULL, FILE_END);
                    WriteFile(fh, line, n, &written, NULL);
                    CloseHandle(fh);
                }
            }
        }
    }
}

static LRESULT WINAPI hookSendMessageA(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    if (g_listboxFix && realSendMessageW &&
        (Msg == LB_ADDSTRING || Msg == LB_INSERTSTRING) && lParam) {
        /* C0000005 防护：
         * LB_ADDSTRING(0x180) 与 CB_ADDSTRING 同值，且本 hook 作用于
         * 进程内所有模块的 IAT。若某处 SendMessageA(hwnd, 0x180, ...)
         * 的 lParam 不是字符串指针（整数句柄/结构指针），直接解引用会
         * 触发访问违规。先确认目标窗口确实是标准 ListBox 再读内存。 */
        char cls[16];
        if (IsWindow(hWnd) &&
            GetClassNameA(hWnd, cls, sizeof(cls)) > 0 &&
            lstrcmpiA(cls, "ListBox") == 0) {
            LPCSTR s = (LPCSTR)lParam;
            if (HasHighByte(s)) {
                LPWSTR w = Big5ToWideN(s, LB_STR_SCAN_MAX);
                if (w) {
                    LRESULT r;
                    LogListBoxFix(s, w);
                    r = realSendMessageW(hWnd, Msg, wParam, (LPARAM)w);
                    LocalFree(w);
                    return r;
                }
            }
        }
    }
    return realSendMessageA ? realSendMessageA(hWnd, Msg, wParam, lParam) : 0;
}

/* 记录标题栏转换过程，写到 hook_log.txt 供验证 */
static char g_titleLog[2048] = "";
static void LogTitle(LPCSTR s, LPWSTR w)
{
    char line[256];
    int n = 0, i, cap;
    if (!s) return;

    cap = (int)strlen(g_titleLog);
    if (cap >= (int)sizeof(g_titleLog) - 260) return;

    n += wsprintfA(line + n, "window title raw bytes:");
    for (i = 0; s[i] && i < 12; i++)
        n += wsprintfA(line + n, " %02X", (unsigned char)s[i]);
    n += wsprintfA(line + n, " -> U+");
    if (w) {
        for (i = 0; i < 4 && w[i]; i++)
            n += wsprintfA(line + n, "%s%04X", i ? " " : "", (unsigned)w[i]);
    }
    n += wsprintfA(line + n, "\r\n");
    lstrcatA(g_titleLog, line);

    /* 实时追加到日志文件，避免 WriteLog 早于标题设置导致漏记 */
    {
        WCHAR path[MAX_PATH], *slash;
        HANDLE h;
        DWORD written;
        if (GetModuleFileNameW(g_hDll, path, MAX_PATH)) {
            slash = wcsrchr(path, L'\\');
            if (slash) {
                wcscpy(slash + 1, L"hook_log.txt");
                h = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL,
                                OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
                if (h != INVALID_HANDLE_VALUE) {
                    SetFilePointer(h, 0, NULL, FILE_END);
                    WriteFile(h, line, n, &written, NULL);
                    CloseHandle(h);
                }
            }
        }
    }
}

static BOOL WINAPI hookSetWindowTextA(HWND hWnd, LPCSTR text)
{
    LPWSTR w = Big5ToWide(text);
    LogTitle(text, w);
    BOOL ret = realSetWindowTextW(hWnd, w);
    if (w) LocalFree(w);
    return ret;
}

/* 菜单资源本身是 Unicode（繁中文字正确）。但 MFC 用 GetMenuStringA 读菜单项时，
 * USER32 会把 Unicode 按系统 ANSI 代码页(936)转成 ANSI，于是再显示就乱。
 * 改走 W 版本拿 Unicode，再按 CP950 转成 ANSI 返回，符合游戏对 Big5 的预期。 */
static int WINAPI hookGetMenuStringA(HMENU hMenu, UINT uIDItem, LPSTR lpString,
                                     int nMaxCount, UINT uFlag)
{
    if (!lpString || nMaxCount <= 0 || !realGetMenuStringW)
        return realGetMenuStringA(hMenu, uIDItem, lpString, nMaxCount, uFlag);

    {
        LPWSTR wide = (LPWSTR)LocalAlloc(LMEM_FIXED, (size_t)nMaxCount * sizeof(WCHAR));
        if (wide) {
            int wlen = realGetMenuStringW(hMenu, uIDItem, wide, nMaxCount, uFlag);
            if (wlen > 0) {
                BOOL used = FALSE;
                int n = realWC2MB(TARGET_CP, 0, wide, wlen,
                                  lpString, nMaxCount, NULL, &used);
                LocalFree(wide);
                if (n > 0) return n;
            }
            LocalFree(wide);
        }
    }
    /* 失败则回退原始 A 版本，绝不破坏菜单 */
    return realGetMenuStringA(hMenu, uIDItem, lpString, nMaxCount, uFlag);
}

static HWND WINAPI hookCreateWindowExA(DWORD exStyle, LPCSTR className, LPCSTR windowName,
                                       DWORD style, int x, int y, int cw, int ch,
                                       HWND parent, HMENU menu, HINSTANCE inst, LPVOID param)
{
    LPWSTR wc = NULL, wn = NULL;
    HWND ret;

    /* IS_INTRESOURCE：className 可能是 MAKEINTATOM 产生的整数指针，不能当字符串读 */
    if (className && !(((DWORD_PTR)className & 0xFFFF0000) == 0))
        wc = Big5ToWide(className);
    wn = Big5ToWide(windowName);
    LogTitle(windowName, wn);

    ret = realCreateWindowExW(exStyle, wc, wn, style, x, y, cw, ch,
                              parent, menu, inst, param);
    if (wc) LocalFree(wc);
    if (wn) LocalFree(wn);
    return ret;
}

/* sub_494430 里四个状态标签用固定 9px 高矩形绘制：
 *   rc.top = 352/362, rc.bottom = 361/371
 * 字体 ho 是 CreateFontA(-11, weight=700, "新細明體")，tmAscent=11，
 * 于是文字基线落在格子底边、下缘被裁。这里只对这四个确切字符串
 * 把矩形上移 2px（可在 fontfix.ini 里用 statusLift 调整/关闭）。
 * 不改变背景色块（那是 ExtTextOutA 画的），所以布局完全不受影响。 */
static int WINAPI hookDrawTextA(HDC hdc, LPCSTR text, int cch,
                                LPRECT lprc, UINT format)
{
    RECT rc;
    int n, hit = 0;

    if (realDrawTextA && text && lprc && g_statusLift > 0) {
        n = (cch == -1) ? (int)strlen(text) : cch;
        if (n == 6 && memcmp(text, "MOVING", 6) == 0) hit = 1;
        else if (n == 6 && memcmp(text, "ATTACK", 6) == 0) hit = 1;
        else if (n == 5 && memcmp(text, "RADER", 5) == 0) hit = 1;
        else if (n == 7 && memcmp(text, "CONTROL", 7) == 0) hit = 1;

        if (hit) {
            LogStatusDraw();
            rc = *lprc;
            rc.top -= g_statusLift;
            return realDrawTextA(hdc, text, cch, &rc, format);
        }
    }
    return realDrawTextA ? realDrawTextA(hdc, text, cch, lprc, format) : 0;
}

/* ---- IAT 改写 ---- */
typedef struct {
    const char *dll;
    const char *func;
    void       *hook;
} HOOK_ENTRY;

static const HOOK_ENTRY g_hooks[] = {
    { "KERNEL32.dll", "GetACP",                 hookGetACP },
    { "KERNEL32.dll", "GetSystemDefaultLCID",   hookGetSystemDefaultLCID },
    { "KERNEL32.dll", "GetUserDefaultLCID",     hookGetUserDefaultLCID },
    { "KERNEL32.dll", "GetSystemDefaultLangID", hookGetSystemDefaultLangID },
    { "KERNEL32.dll", "GetUserDefaultLangID",   hookGetUserDefaultLangID },
    { "KERNEL32.dll", "MultiByteToWideChar",    hookMB2WC },
    { "KERNEL32.dll", "WideCharToMultiByte",    hookWC2MB },
    { "KERNEL32.dll", "GetCPInfo",              hookGetCPInfo },
    { "KERNEL32.dll", "GetCPInfoExA",           hookGetCPInfoExA },
    { "KERNEL32.dll", "GetCPInfoExW",           hookGetCPInfoExW },
    { "KERNEL32.dll", "GetLocaleInfoA",         hookGetLocaleInfoA },
    { "KERNEL32.dll", "GetLocaleInfoW",         hookGetLocaleInfoW },
    { "GDI32.dll",    "CreateFontA",            hookCreateFontA },
    { "GDI32.dll",    "CreateFontIndirectA",    hookCreateFontIndirectA },
    { "USER32.dll",   "MessageBoxA",            hookMessageBoxA },
    { "USER32.dll",   "MessageBoxExA",          hookMessageBoxExA },
    { "USER32.dll",   "SetWindowTextA",         hookSetWindowTextA },
    { "USER32.dll",   "CreateWindowExA",        hookCreateWindowExA },
    { "USER32.dll",   "GetMenuStringA",         hookGetMenuStringA },
    { "USER32.dll",   "DrawTextA",              hookDrawTextA },
    { "USER32.dll",   "SendMessageA",           hookSendMessageA },
};

static int PatchOneIAT(HMODULE mod, const HOOK_ENTRY *e)
{
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)mod;
    IMAGE_NT_HEADERS *nt;
    IMAGE_IMPORT_DESCRIPTOR *desc;
    DWORD dirSize;

    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    nt = (IMAGE_NT_HEADERS *)((BYTE *)mod + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return 0;

    dirSize = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].Size;
    if (!dirSize) return 0;
    desc = (IMAGE_IMPORT_DESCRIPTOR *)((BYTE *)mod +
        nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);

    for (; desc->Name && desc->FirstThunk; desc++) {
        const char *dllName = (const char *)((BYTE *)mod + desc->Name);
        IMAGE_THUNK_DATA *oft, *ft;
        if (_stricmp(dllName, e->dll) != 0) continue;

        oft = (IMAGE_THUNK_DATA *)((BYTE *)mod + (desc->OriginalFirstThunk ? desc->OriginalFirstThunk : desc->FirstThunk));
        ft  = (IMAGE_THUNK_DATA *)((BYTE *)mod + desc->FirstThunk);
        for (; oft->u1.Ordinal; oft++, ft++) {
            IMAGE_IMPORT_BY_NAME *ibn;
            if (IMAGE_SNAP_BY_ORDINAL(oft->u1.Ordinal)) continue;
            ibn = (IMAGE_IMPORT_BY_NAME *)((BYTE *)mod + oft->u1.AddressOfData);
            if (_stricmp((const char *)ibn->Name, e->func) != 0) continue;

            DWORD old;
            if (VirtualProtect(&ft->u1.Function, sizeof(void *), PAGE_READWRITE, &old)) {
                ft->u1.Function = (DWORD)(DWORD_PTR)e->hook;
                FlushInstructionCache(GetCurrentProcess(), &ft->u1.Function, sizeof(void *));
                VirtualProtect(&ft->u1.Function, sizeof(void *), old, &old);
                return 1;
            }
            return 0;
        }
    }
    return 0;
}

static int PatchModule(HMODULE mod)
{
    size_t i;
    int n = 0;
    if (!mod || mod == g_hDll) return 0;
    for (i = 0; i < sizeof(g_hooks) / sizeof(g_hooks[0]); i++)
        n += PatchOneIAT(mod, &g_hooks[i]);
    return n;
}

/* 追加一行 exe 补丁记录到内存缓冲，由 WriteLog 一并写出 */
static void LogExePatchLine(const char *line)
{
    size_t used = strlen(g_exePatchLog);
    size_t add = strlen(line);
    if (used + add + 1 > sizeof(g_exePatchLog)) return;
    memcpy(g_exePatchLog + used, line, add + 1);
}

static void LogExePatchBytes(DWORD va, const BYTE *before, const BYTE *after,
                             int len, const char *desc)
{
    char line[200];
    int n = 0, i;
    n += wsprintfA(line + n, "exe patch VA=0x%06X ", va);
    for (i = 0; i < len; i++) n += wsprintfA(line + n, "%02X", before[i]);
    n += wsprintfA(line + n, "->");
    for (i = 0; i < len; i++) n += wsprintfA(line + n, "%02X", after[i]);
    n += wsprintfA(line + n, "  %s\r\n", desc);
    LogExePatchLine(line);
}

/* 无条件写目标字节。用 SEH 包住，万一某处地址不可访问也不拖垮补丁线程。 */
static int ApplyExeBytes(DWORD va, const BYTE *bytes, int len, const char *desc)
{
    BYTE *p = (BYTE *)va;
    BYTE before[16];
    DWORD oldProt, tmp;
    int ok = 0;
    if (len <= 0 || len > 16) return 0;
    memset(before, 0, sizeof(before));
    __try {
        memcpy(before, p, (size_t)len);
        if (VirtualProtect(p, (size_t)len, PAGE_EXECUTE_READWRITE, &oldProt)) {
            memcpy(p, bytes, (size_t)len);
            FlushInstructionCache(GetCurrentProcess(), p, (size_t)len);
            VirtualProtect(p, (size_t)len, oldProt, &tmp);
            ok = 1;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = 0;
    }
    LogExePatchBytes(va, before, bytes, len, desc);
    return ok;
}

static void ApplyExePatches(void)
{
    static const BYTE bFull[] = { 0x13 };
    static const BYTE bWin[]  = { 0x08 };
    static const BYTE bJmp[]  = { 0xEB };
    /* 「全體地圖」Big5 8 bytes + NUL；复刻 make_patch.py 的 9 字节替换 */
    static const BYTE bBig5Map[] = { 0xA5,0xFE,0xC5,0xE9,0xA6,0x61,0xB9,0xCF,0x00 };
    char line[96];

    wsprintfA(line, "windowed=%d (1=window DDSCL_NORMAL / 0=fullscreen exclusive)\r\n",
              g_windowed ? 1 : 0);
    LogExePatchLine(line);

    /* 两处协作级别：窗口化写 0x08，全屏写回 0x13 */
    ApplyExeBytes(0x464960, g_windowed ? bWin : bFull, 1,
                  "cooperation flag dword_4F0F74");
    ApplyExeBytes(0x464968, g_windowed ? bWin : bFull, 1,
                  "SetCooperativeLevel param");

    /* 以下两处与窗口/全屏无关，始终应用 */
    ApplyExeBytes(0x486341, bJmp, 1,
                  "sub_486330 jnz->jmp skip bogus byte206 early return");
    ApplyExeBytes(0x4D8EEC, bBig5Map, (int)sizeof(bBig5Map),
                  "SJIS map title -> Big5");
}

static void WriteLog(int patched)
{
    WCHAR path[MAX_PATH], *slash;
    char text[512];
    HANDLE h;
    DWORD written, n;

    if (!GetModuleFileNameW(g_hDll, path, MAX_PATH)) return;
    slash = wcsrchr(path, L'\\');
    if (slash) wcscpy(slash + 1, L"hook_log.txt");
    h = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL,
                    CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    n = wsprintfA(text,
        "locale_hook loaded. pid=%u patched_iat_entries=%d GetACP(hooked)=%u\r\n",
        (unsigned)GetCurrentProcessId(), patched, hookGetACP());
    WriteFile(h, text, n, &written, NULL);
    if (g_titleLog[0]) WriteFile(h, g_titleLog, (DWORD)strlen(g_titleLog), &written, NULL);
    if (g_exePatchLog[0]) WriteFile(h, g_exePatchLog, (DWORD)strlen(g_exePatchLog), &written, NULL);
    CloseHandle(h);
}

/* exe 未重定位，imagebase=0x400000，dword_4F0F70 的 VA 固定。 */
#define EXE_DEPTH_VA   ((volatile DWORD *)0x4F0F70)

/* 记录一次色深观察到 hook_log.txt（只记前几次，且值变化时才记） */
static DWORD g_lastDepthSeen = 0xFFFFFFFF;
static int   g_depthLogCount = 0;
static void LogColorDepth(DWORD cur, DWORD forced)
{
    WCHAR path[MAX_PATH], *slash;
    char line[128];
    int n;
    HANDLE fh;
    DWORD written;
    if (g_depthLogCount >= 8 || cur == g_lastDepthSeen) return;
    g_lastDepthSeen = cur;
    g_depthLogCount++;
    n = wsprintfA(line, "color depth dword_4F0F70=%u forced_to=%u\r\n",
                  cur, forced ? 8u : 0u);
    if (!GetModuleFileNameW(g_hDll, path, MAX_PATH)) return;
    slash = wcsrchr(path, L'\\');
    if (!slash) return;
    wcscpy(slash + 1, L"hook_log.txt");
    fh = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL,
                     OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (fh == INVALID_HANDLE_VALUE) return;
    SetFilePointer(fh, 0, NULL, FILE_END);
    WriteFile(fh, line, n, &written, NULL);
    CloseHandle(fh);
}

/* 周期性把游戏色深标志 clamp 回 8（原设计的 8-bit 调色板模式）。
 * sub_44BED0 会在色深变化时改写它，所以必须持续守住。 */
static DWORD WINAPI ColorDepthThread(LPVOID param)
{
    (void)param;
    for (;;) {
        DWORD cur;
        __try {
            cur = *EXE_DEPTH_VA;
            LogColorDepth(cur, g_colorDepthFix);
            if (g_colorDepthFix && cur != 8)
                *EXE_DEPTH_VA = 8;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            /* 地址尚未提交（如自测程序）：不退出，下一轮重试，绝不崩溃 */
        }
        Sleep(120);
    }
    return 0;
}

static DWORD WINAPI PatchThread(LPVOID param)
{
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    MODULEENTRY32 me;
    int patched = 0;

    (void)param;
    patched += PatchModule(GetModuleHandle(NULL));   /* 主 exe */

    if (snap != INVALID_HANDLE_VALUE) {
        me.dwSize = sizeof(me);
        if (Module32First(snap, &me)) {
            do { patched += PatchModule(me.hModule); } while (Module32Next(snap, &me));
        }
        CloseHandle(snap);
    }

    /* 在游戏主线程恢复之前打 exe 运行时补丁（等价于 make_patch.py 的静态补丁） */
    ApplyExePatches();

    WriteLog(patched);
    if (g_hReady) { SetEvent(g_hReady); CloseHandle(g_hReady); g_hReady = NULL; }

    /* 启动色深守护线程（Game 主窗口起来后才会写该全局，晚了也能追上） */
    if (g_colorDepthFix)
        CreateThread(NULL, 0, ColorDepthThread, NULL, 0, NULL);
    return 0;
}

static void ResolveReals(void)
{
    HMODULE k32 = GetModuleHandleA("KERNEL32.dll");
    HMODULE gdi = GetModuleHandleA("GDI32.dll");
    HMODULE usr = GetModuleHandleA("USER32.dll");

    realMB2WC        = (FN_MB2WC)GetProcAddress(k32, "MultiByteToWideChar");
    realWC2MB        = (FN_WC2MB)GetProcAddress(k32, "WideCharToMultiByte");
    realGetCPInfo    = (FN_GETCPINFO)GetProcAddress(k32, "GetCPInfo");
    realGetCPInfoExA = (FN_GETCPINFOEXA)GetProcAddress(k32, "GetCPInfoExA");
    realGetCPInfoExW = (FN_GETCPINFOEXW)GetProcAddress(k32, "GetCPInfoExW");
    realGetLocaleInfoA = (FN_GETLOCALEINFOA)GetProcAddress(k32, "GetLocaleInfoA");
    realGetLocaleInfoW = (FN_GETLOCALEINFOW)GetProcAddress(k32, "GetLocaleInfoW");
    realCreateFontA    = (FN_CREATEFONTA)GetProcAddress(gdi, "CreateFontA");
    realCreateFontIndirectA = (FN_CREATEFONTINDIRECTA)GetProcAddress(gdi, "CreateFontIndirectA");
    realMessageBoxW    = (FN_MESSAGEBOXW)GetProcAddress(usr, "MessageBoxW");
    realSetWindowTextW = (FN_SETWINDOWTEXTW)GetProcAddress(usr, "SetWindowTextW");
    realCreateWindowExW = (FN_CREATEWINDOWEXW)GetProcAddress(usr, "CreateWindowExW");
    realGetMenuStringA  = (FN_GETMENUSTRINGA)GetProcAddress(usr, "GetMenuStringA");
    realGetMenuStringW  = (FN_GETMENUSTRINGW)GetProcAddress(usr, "GetMenuStringW");
    realDrawTextA       = (FN_DRAWTEXTA)GetProcAddress(usr, "DrawTextA");
    realSendMessageA    = (FN_SENDMESSAGEA)GetProcAddress(usr, "SendMessageA");
    realSendMessageW    = (FN_SENDMESSAGEW)GetProcAddress(usr, "SendMessageW");
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        WCHAR eventName[128];
        g_hDll = hModule;
        DisableThreadLibraryCalls(hModule);

        ResolveReals();
        LoadFontFixConfig();

        /* 启动器按 PID 命名事件；找不到也不影响功能，只是启动器会等超时 */
        wsprintfW(eventName, L"Local\\RemoPreHookReady_%u", GetCurrentProcessId());
        g_hReady = OpenEventW(EVENT_MODIFY_STATE, FALSE, eventName);
        if (!CreateThread(NULL, 0, PatchThread, NULL, 0, NULL))
            g_hReady = NULL;
    }
    return TRUE;
}
