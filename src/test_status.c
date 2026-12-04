#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

/* 验证状态标签 DrawText 修正：渲染 CONTROL 到 9px 高的格子，打印墨迹上下缘。
 * 未注入：ink y=13..18（贴底；再低 1px 就被裁）
 * 注入后：ink y=11..17（上移 2px，上下各留 2px）
 */
static const char GAME_FACE[] = { 0xB7,0x73,0xB2,0xD3,0xA9,0xFA,0xC5,0xE9,0 };

int main(void)
{
    HDC scr = GetDC(NULL), dc = CreateCompatibleDC(scr);
    HBITMAP bmp = CreateCompatibleBitmap(scr, 120, 40);
    HGDIOBJ ob = SelectObject(dc, bmp);
    HFONT hf = CreateFontA(-11, 0, 0, 0, FW_BOLD, 0, 0, 0, 0x88,
                           0, 0, 0, 0, GAME_FACE);
    HGDIOBJ of = SelectObject(dc, hf);
    RECT rc;
    int x, y, top = 999, bottom = -1;

    SelectObject(dc, GetStockObject(WHITE_BRUSH));
    PatBlt(dc, 0, 0, 120, 40, PATCOPY);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(0, 0, 0));

    rc.left = 20; rc.top = 10; rc.right = 84; rc.bottom = 19; /* 9px 格子 */
    DrawTextA(dc, "CONTROL", 7, &rc, DT_CENTER);

    for (y = 0; y < 40; y++) {
        for (x = 0; x < 120; x++) {
            if (GetPixel(dc, x, y) == RGB(0, 0, 0)) {
                if (y < top) top = y;
                if (y > bottom) bottom = y;
            }
        }
    }
    printf("ctrl ink y=%d..%d  (cell 10..19)\n", top, bottom);
    fflush(stdout);

    SelectObject(dc, of); DeleteObject(hf);
    SelectObject(dc, ob); DeleteObject(bmp);
    DeleteDC(dc); ReleaseDC(NULL, scr);
    return 0;
}
