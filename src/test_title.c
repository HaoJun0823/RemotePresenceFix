/* 验证 SetWindowTextA / CreateWindowExA 标题栏 hook：
 * 用 Big5 字节建一个窗口，再用 GetWindowTextW 读回码点。
 * 用法：RemoPreLauncher.exe test_title.exe
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

int main(void)
{
    /* 「新細明體」Big5 字节，当作标题栏文字用 */
    char title[] = { 0xB7,0x73,0xB2,0xD3,0xA9,0xFA,0xC5,0xE9,0 };
    WCHAR wide[64] = {0};
    HWND h;
    int i;

    /* CreateWindowExA 路径：标题在注册时传入 */
    h = CreateWindowExA(0, "STATIC", title, WS_OVERLAPPEDWINDOW,
                        0, 0, 100, 100, NULL, NULL, GetModuleHandle(NULL), NULL);
    GetWindowTextW(h, wide, 64);
    printf("CreateWindowExA -> U+");
    for (i = 0; i < 4 && wide[i]; i++) printf("%s%04X", i ? " " : "", (unsigned)wide[i]);
    printf("\n");
    DestroyWindow(h);

    /* SetWindowTextA 路径 */
    memset(wide, 0, sizeof(wide));
    h = CreateWindowExA(0, "STATIC", "plain", WS_OVERLAPPEDWINDOW,
                        0, 0, 100, 100, NULL, NULL, GetModuleHandle(NULL), NULL);
    SetWindowTextA(h, title);
    GetWindowTextW(h, wide, 64);
    printf("SetWindowTextA  -> U+");
    for (i = 0; i < 4 && wide[i]; i++) printf("%s%04X", i ? " " : "", (unsigned)wide[i]);
    printf("\n");
    DestroyWindow(h);
    fflush(stdout);
    return 0;
}
