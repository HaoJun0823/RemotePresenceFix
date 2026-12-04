#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

int main(void)
{
    HDC dc = GetDC(NULL);
    HFONT hf = CreateFontA(-12,0,0,0,FW_NORMAL,0,0,0,0x88,0,0,0,1,"MS Gothic");
    HGDIOBJ old = SelectObject(dc, hf);
    TEXTMETRICA tm;
    GetTextMetricsA(dc, &tm);
    printf("CreateFontA(-12) -> tmHeight=%d  (期望 10 = 已修正; 12 = 未修正)\n", tm.tmHeight);
    fflush(stdout);
    SelectObject(dc, old);
    DeleteObject(hf);
    ReleaseDC(NULL, dc);
    return tm.tmHeight == 10 ? 0 : 1;
}
