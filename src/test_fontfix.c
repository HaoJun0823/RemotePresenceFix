#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

/* 用游戏真正的字体名（Big5 字节「新細明體」），不能用 "MS Gothic"——
 * 不同 face 的 tmHeight 映射完全不同，早期自测就是因此误判。 */
static const char GAME_FACE[] = { 0xB7,0x73,0xB2,0xD3,0xA9,0xFA,0xC5,0xE9,0 };

static void probe(int h)
{
    HDC dc = GetDC(NULL);
    HFONT hf = CreateFontA(h, 0, 0, 0, FW_BOLD, 0, 0, 0, 0x88,
                           0, 0, 0, 0, GAME_FACE);
    HGDIOBJ old = SelectObject(dc, hf);
    TEXTMETRICA tm;
    GetTextMetricsA(dc, &tm);
    printf("CreateFontA(%3d, bold, 0x88, game face) -> tmHeight=%2d tmAscent=%2d\n",
           h, tm.tmHeight, tm.tmAscent);
    fflush(stdout);
    SelectObject(dc, old);
    DeleteObject(hf);
    ReleaseDC(NULL, dc);
}

int main(void)
{
    printf("--- 期望（注入后）：-12 -> tmHeight 12/ascent 10；-11 -> tmHeight 12/ascent 10 ---\n");
    printf("--- 未注入原版：   -12 -> tmHeight 15/ascent 12；-11 -> tmHeight 13/ascent 11 ---\n");
    probe(-12);
    probe(-11);
    return 0;
}
