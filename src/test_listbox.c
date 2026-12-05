#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

/* 验证 LB_ADDSTRING 的 Big5 项文本修正：
 * 创建一个原生 ListBox，用 SendMessageA 添加 Big5 的「第1小隊」，
 * 再用 LB_GETTEXTW 读回并打印码点。
 *   未注入：控件按系统 ACP(936) 解读 -> U+6750(材) U+0031 U+9489(釘)...
 *   注入后：走 SendMessageW -> U+7B2C(第) U+0031 U+5C0F(小) U+968A(隊)
 */
static void hexbytes(LPCSTR s)
{
    for (; *s; s++) printf("%02X ", (unsigned char)*s);
}

int main(void)
{
    HWND hList;
    char big5_item[] = { 0xB2,0xC4,0x31,0xA4,0x70,0xB6,0xA4,0 }; /* 第1小隊 */
    LRESULT idx;
    WCHAR buf[64];
    LRESULT got;
    int i;

    hList = CreateWindowExA(0, "ListBox", "ListBox fix test",
                            WS_OVERLAPPEDWINDOW | WS_VISIBLE | LBS_STANDARD,
                            10, 10, 300, 120,
                            NULL, NULL, GetModuleHandle(NULL), NULL);
    if (!hList) { printf("CreateWindowExA failed\n"); return 1; }

    printf("raw Big5 bytes: "); hexbytes(big5_item); printf("\n");

    idx = SendMessageA(hList, LB_ADDSTRING, 0, (LPARAM)big5_item);
    printf("LB_ADDSTRING index=%ld\n", (long)idx);

    got = SendMessageW(hList, LB_GETTEXT, 0, (LPARAM)buf);
    printf("LB_GETTEXT(W) ret=%ld text=", (long)got);
    if (got >= 0) {
        buf[63] = 0;
        for (i = 0; buf[i] && i < 12; i++)
            printf("U+%04X ", (unsigned)buf[i]);
    }
    printf("\n");
    fflush(stdout);

    DestroyWindow(hList);
    return 0;
}
