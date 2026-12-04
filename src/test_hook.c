/* 验证注入是否生效：打印当前进程看到的 ACP / LCID / Big5 字符串转换结果。
 * 用法：RemoPreLauncher.exe test_hook.exe
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

int main(void)
{
    char out[256];
    WCHAR wide[256];
    /* 「新細明體」Big5 字节 B7 73 B2 D3 A9 FA C5 E9 */
    unsigned char big5[] = { 0xB7,0x73,0xB2,0xD3,0xA9,0xFA,0xC5,0xE9,0 };

    printf("ACP=%u\n", GetACP());
    printf("SystemLCID=0x%04X UserLCID=0x%04X\n",
           (unsigned)GetSystemDefaultLCID(), (unsigned)GetUserDefaultLCID());

    memset(wide, 0, sizeof(wide));
    MultiByteToWideChar(CP_ACP, 0, (char *)big5, -1, wide, 256);
    printf("CP_ACP decode U+%04X U+%04X U+%04X U+%04X\n",
           (unsigned)wide[0], (unsigned)wide[1], (unsigned)wide[2], (unsigned)wide[3]);

    memset(out, 0, sizeof(out));
    WideCharToMultiByte(CP_ACP, 0, wide, -1, out, sizeof(out), NULL, NULL);
    printf("round-trip bytes = %02X %02X %02X %02X %02X %02X %02X %02X\n",
           (unsigned char)out[0], (unsigned char)out[1], (unsigned char)out[2],
           (unsigned char)out[3], (unsigned char)out[4], (unsigned char)out[5],
           (unsigned char)out[6], (unsigned char)out[7]);

    fflush(stdout);
    return 0;
}
