/*
 * RemoPreLauncher.exe - x86
 *
 * 用途：以 CP950 / zh-TW 环境启动 RemoPre.exe（或任意 32 位目标）。
 * 原理：
 *   1. 以 CREATE_SUSPENDED 创建目标进程；
 *   2. 创建一个命名事件（按子进程 PID），供注入 DLL 报告 hook 完成；
 *   3. 通过 CreateRemoteThread(LoadLibraryW) 把 locale_hook.dll 注入子进程；
 *   4. 等待 hook 完成事件（最多 10 秒），再恢复主线程运行。
 *
 * 用法：
 *   RemoPreLauncher.exe [目标exe] [参数...]
 *   不带参数时启动同目录下的 RemoPre.exe（原版；补丁由 DLL 在运行时完成）。
 *   找不到原版时回退 RemoPre_Fix.exe，兼容已有目录。
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

static void PrintErr(const char *what)
{
    fprintf(stderr, "[launcher] %s failed, GetLastError=%lu\n", what, (unsigned long)GetLastError());
}

static BOOL GetSelfPath(WCHAR *buf, DWORD cch)
{
    DWORD n = GetModuleFileNameW(NULL, buf, cch);
    if (n == 0 || n >= cch) return FALSE;
    while (n > 0 && buf[n - 1] != L'\\' && buf[n - 1] != L'/') n--;
    if (n > 0) buf[n] = 0;          /* 保留尾部反斜杠，方便拼接 */
    return TRUE;
}

static BOOL JoinPath(WCHAR *out, DWORD cch, const WCHAR *dir, const WCHAR *file)
{
    if (swprintf(out, cch, L"%s%s", dir, file) < 0) return FALSE;
    return TRUE;
}

int main(int argc, char **argv)
{
    WCHAR dir[MAX_PATH], exe[MAX_PATH], dll[MAX_PATH], cmd[4096];
    WCHAR eventName[128], argsW[2048] = L"";
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    HANDLE hEvent = NULL, hThread = NULL;
    LPVOID remotePath = NULL;
    DWORD wait;
    BOOL ok = FALSE;
    int i;

    if (!GetSelfPath(dir, MAX_PATH)) { PrintErr("GetModuleFileNameW"); return 1; }

    /* 参数：把 argv[2..] 拼成 Unicode 命令行（argv[1] 是目标 exe） */
    if (argc > 2) {
        int len = 0;
        for (i = 2; i < argc; i++) {
            int need = MultiByteToWideChar(CP_ACP, 0, argv[i], -1, NULL, 0);
            if (need <= 0 || len + need + 4 > 2048) break;
            if (len > 0) { argsW[len++] = L' '; }
            MultiByteToWideChar(CP_ACP, 0, argv[i], -1, argsW + len, need);
            len += need - 1;
        }
        argsW[len] = 0;
    }

    {
        WCHAR defaultExe[MAX_PATH];
        if (argc > 1) {
            MultiByteToWideChar(CP_ACP, 0, argv[1], -1, exe, MAX_PATH);
        } else {
            /* exe 补丁已搬进 locale_hook.dll，默认用原版 RemoPre.exe；
             * 找不到才回退旧 Fix 版，保证老目录仍可直接升级启动器使用。 */
            JoinPath(defaultExe, MAX_PATH, dir, L"RemoPre.exe");
            if (GetFileAttributesW(defaultExe) == INVALID_FILE_ATTRIBUTES)
                JoinPath(defaultExe, MAX_PATH, dir, L"RemoPre_Fix.exe");
            wcsncpy(exe, defaultExe, MAX_PATH - 1);
            exe[MAX_PATH - 1] = 0;
        }
    }

    JoinPath(dll, MAX_PATH, dir, L"locale_hook.dll");
    if (GetFileAttributesW(dll) == INVALID_FILE_ATTRIBUTES) {
        fwprintf(stderr, L"[launcher] missing locale_hook.dll next to launcher\n");
        return 1;
    }
    if (GetFileAttributesW(exe) == INVALID_FILE_ATTRIBUTES) {
        fwprintf(stderr, L"[launcher] target exe not found: %s\n", exe);
        return 1;
    }

    /* 命令行第一个 token 必须加引号（路径可能含空格） */
    if (swprintf(cmd, 4096, L"\"%s\"%s%s", exe, argsW[0] ? L" " : L"", argsW) < 0) {
        PrintErr("swprintf cmdline"); return 1;
    }

    memset(&si, 0, sizeof(si)); si.cb = sizeof(si);
    memset(&pi, 0, sizeof(pi));

    if (!CreateProcessW(exe, cmd, NULL, NULL, FALSE, CREATE_SUSPENDED,
                        NULL, dir, &si, &pi)) { PrintErr("CreateProcessW"); return 1; }

    wsprintfW(eventName, L"Local\\RemoPreHookReady_%u", pi.dwProcessId);
    hEvent = CreateEventW(NULL, TRUE, FALSE, eventName);

    remotePath = VirtualAllocEx(pi.hProcess, NULL, sizeof(dll), MEM_COMMIT, PAGE_READWRITE);
    if (!remotePath) { PrintErr("VirtualAllocEx"); goto cleanup; }
    if (!WriteProcessMemory(pi.hProcess, remotePath, dll, sizeof(dll), NULL)) {
        PrintErr("WriteProcessMemory"); goto cleanup;
    }

    {
        FARPROC loadLib = GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW");
        if (!loadLib) { PrintErr("GetProcAddress(LoadLibraryW)"); goto cleanup; }
        hThread = CreateRemoteThread(pi.hProcess, NULL, 0,
                                     (LPTHREAD_START_ROUTINE)loadLib,
                                     remotePath, 0, NULL);
        if (!hThread) { PrintErr("CreateRemoteThread"); goto cleanup; }
    }

    WaitForSingleObject(hThread, INFINITE);
    {
        DWORD mod = 0;
        GetExitCodeThread(hThread, &mod);
        if (mod == 0 || mod == (DWORD)-1) {
            fprintf(stderr, "[launcher] locale_hook.dll failed to load (thread exit=%lu)\n", (unsigned long)mod);
            goto cleanup;
        }
    }

    /* 等 DLL 报告 IAT 改写完成；超时也放行，避免卡死 */
    wait = WaitForSingleObject(hEvent, 10000);
    if (wait == WAIT_TIMEOUT)
        fprintf(stderr, "[launcher] warning: hook ready timeout (10s), proceeding anyway\n");

    ResumeThread(pi.hThread);
    ok = TRUE;

    /* 默认等游戏退出，方便拿退出码 */
    WaitForSingleObject(pi.hProcess, INFINITE);
    {
        DWORD code = 0;
        GetExitCodeProcess(pi.hProcess, &code);
        fprintf(stderr, "[launcher] game exited with code %lu\n", (unsigned long)code);
    }

cleanup:
    if (hThread) CloseHandle(hThread);
    if (hEvent) CloseHandle(hEvent);
    if (remotePath && pi.hProcess) VirtualFreeEx(pi.hProcess, remotePath, 0, MEM_RELEASE);
    if (pi.hThread) CloseHandle(pi.hThread);
    if (pi.hProcess) CloseHandle(pi.hProcess);
    if (!ok && pi.hProcess) TerminateProcess(pi.hProcess, 1);
    return ok ? 0 : 1;
}
