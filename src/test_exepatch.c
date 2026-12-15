/* 验证 DLL 的 exe 运行时补丁：
 * 以 CREATE_SUSPENDED 启动 RemoPre.exe（原版），注入 locale_hook.dll，
 * 等 ready 后读回 4 个目标 VA 的实际字节，与预期对照。
 *
 * 用法：test_exepatch.exe [游戏目录]   （默认：当前目录）
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

struct Check {
    DWORD va;
    const char *label;
    BYTE expectWin;   /* windowed=1 时的期望值 */
    BYTE expectFull;  /* windowed=0 时的期望值 */
};

static const struct Check g_checks[] = {
    { 0x464960, "dword_4F0F74 flag",      0x08, 0x13 },
    { 0x464968, "SetCooperativeLevel",    0x08, 0x13 },
    { 0x486341, "sub_486330 jnz->jmp",    0xEB, 0xEB },
};

int main(int argc, char **argv)
{
    WCHAR dir[MAX_PATH], exe[MAX_PATH], dll[MAX_PATH], cmd[512];
    WCHAR eventName[128];
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    HANDLE hEvent, hThread;
    LPVOID remotePath;
    DWORD i, wait, win;
    int fail = 0;

    GetCurrentDirectoryW(MAX_PATH, dir);
    if (argc > 1) {
        MultiByteToWideChar(CP_ACP, 0, argv[1], -1, dir, MAX_PATH);
    }
    swprintf(exe, MAX_PATH, L"%s\\RemoPre.exe", dir);
    swprintf(dll, MAX_PATH, L"%s\\locale_hook.dll", dir);
    swprintf(cmd, 512, L"\"%s\"", exe);

    memset(&si, 0, sizeof(si)); si.cb = sizeof(si);
    memset(&pi, 0, sizeof(pi));
    if (!CreateProcessW(exe, cmd, NULL, NULL, FALSE, CREATE_SUSPENDED,
                        NULL, dir, &si, &pi)) {
        printf("CreateProcess failed %lu\n", GetLastError());
        return 1;
    }

    wsprintfW(eventName, L"Local\\RemoPreHookReady_%u", pi.dwProcessId);
    hEvent = CreateEventW(NULL, TRUE, FALSE, eventName);
    remotePath = VirtualAllocEx(pi.hProcess, NULL, sizeof(dll), MEM_COMMIT, PAGE_READWRITE);
    WriteProcessMemory(pi.hProcess, remotePath, dll, sizeof(dll), NULL);
    hThread = CreateRemoteThread(pi.hProcess, NULL, 0,
        (LPTHREAD_START_ROUTINE)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW"),
        remotePath, 0, NULL);
    WaitForSingleObject(hThread, INFINITE);
    wait = WaitForSingleObject(hEvent, 10000);
    printf("hook ready: %s\n", wait == WAIT_OBJECT_0 ? "OK" : "TIMEOUT");

    /* 读回内存。注意此时主线程仍挂起，exe 已被 loader 映射到 0x400000。 */
    win = 1;   /* 与 fontfix.ini 的 windowed 对应；测试时确保 ini 设好 */
    printf("windowed expected mode = %u (check fontfix.ini!)\n", win);
    for (i = 0; i < sizeof(g_checks)/sizeof(g_checks[0]); i++) {
        BYTE actual = 0;
        SIZE_T rd = 0;
        DWORD expect = win ? g_checks[i].expectWin : g_checks[i].expectFull;
        BOOL ok = ReadProcessMemory(pi.hProcess, (LPCVOID)g_checks[i].va,
                                    &actual, 1, &rd);
        printf("VA 0x%06X %-24s expect=%02X actual=%02X %s %s\n",
               g_checks[i].va, g_checks[i].label, expect, actual,
               ok ? "" : "(RPM failed)",
               (ok && actual == expect) ? "[OK]" : "[FAIL]");
        if (!ok || actual != expect) fail = 1;
    }

    /* 字符串补丁读 9 字节 */
    {
        static const BYTE want[] = {0xA5,0xFE,0xC5,0xE9,0xA6,0x61,0xB9,0xCF,0x00};
        BYTE got[9] = {0}; SIZE_T rd = 0;
        BOOL ok = ReadProcessMemory(pi.hProcess, (LPCVOID)0x4D8EEC, got, 9, &rd);
        int same = (ok && memcmp(got, want, 9) == 0);
        printf("VA 0x4D8EEC Big5 title          expect=A5FEC5E9A661B9CF00 actual=");
        for (i = 0; i < 9; i++) printf("%02X", got[i]);
        printf(" %s %s\n", ok ? "" : "(RPM failed)", same ? "[OK]" : "[FAIL]");
        if (!same) fail = 1;
    }

    TerminateProcess(pi.hProcess, 0);
    CloseHandle(hEvent);
    CloseHandle(hThread);
    VirtualFreeEx(pi.hProcess, remotePath, 0, MEM_RELEASE);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    printf("RESULT: %s\n", fail ? "FAIL" : "ALL OK");
    return fail ? 1 : 0;
}
