/* 验证 GetMenuStringA hook：菜单是 Unicode，A 版本应返回 Big5 字节。
 * 用法：RemoPreLauncher.exe test_menu.exe
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    /* MENUITEMTEMPLATE unicode: 「檔案(&F)」，id=1, 末尾 0,0 */
    BYTE tmpl[] = {
        0x00,0x00, 0x00,0x00,             /* MENUHEADER: version=0, offset=0 */
        0x00,0x00, 0x01,0x00,             /* MENUITEMTEMPLATE: option=0, id=1 */
        0x94,0x6a, 0x48,0x68, 0x28,0x00, 0x26,0x00, 0x46,0x00, 0x29,0x00, /* 檔案(&F) */
        0x00,0x00,                        /* terminator */
        0x00,0x00                         /* extra */
    };
    HMENU m = LoadMenuIndirectA((MENUITEMTEMPLATEHEADER *)tmpl);
    char buf[256] = {0};
    WCHAR wbuf[256] = {0};
    int n, i;

    printf("LoadMenuIndirectA -> %p\n", (void *)m);
    GetMenuStringA(m, 0, buf, 256, MF_BYPOSITION);
    printf("GetMenuStringA bytes:");
    for (i = 0; buf[i]; i++) printf(" %02X", (unsigned char)buf[i]);
    printf("\n");
    printf("as big5: ");
    for (i = 0; buf[i] && i < 8; i += 2) {
        char s[3] = {buf[i], buf[i+1], 0};
        printf("%s", s);
    }
    printf("\n");

    GetMenuStringW(m, 0, wbuf, 256, MF_BYPOSITION);
    printf("GetMenuStringW U+");
    for (i = 0; i < 4 && wbuf[i]; i++) printf("%s%04X", i?" ":"", (unsigned)wbuf[i]);
    printf("\n");
    fflush(stdout);
    DestroyMenu(m);
    return 0;
}
