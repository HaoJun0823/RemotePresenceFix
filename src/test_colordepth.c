/*
 * test_colordepth.c - 诊断 0x4F0F70 在无注入/注入两种情况下的可访问性。
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

int main(void)
{
    volatile DWORD *p = (volatile DWORD *)0x4F0F70;
    MEMORY_BASIC_INFORMATION mbi;
    SIZE_T n;
    DWORD old;
    BOOL ok;

    n = VirtualQuery((void *)0x4F0F70, &mbi, sizeof(mbi));
    printf("VirtualQuery: n=%u Base=%p Alloc=%p State=%x Prot=%x Type=%x\n",
           (unsigned)n, mbi.BaseAddress, mbi.AllocationBase,
           mbi.State, mbi.Protect, mbi.Type);

    /* 尝试直接提交 */
    void *mem = VirtualAlloc((void *)0x4F0F70, 4096,
                             MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    printf("VirtualAlloc(0x4F0F70) = %p err=%u\n", mem, mem ? 0 : GetLastError());
    if (!mem) return 2;

    /* 尝试写 */
    __try {
        *p = 32;
        printf("write ok, value=%u\n", (unsigned)*p);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        printf("write FAILED exception=%x\n", GetExceptionCode());
        return 3;
    }

    /* 等守护线程 clamp */
    {
        int i;
        for (i = 0; i < 20; ++i) {
            if (*p == 8) break;
            Sleep(100);
        }
    }
    printf("after: *0x4F0F70 = %u  %s\n", (unsigned)*p,
           *p == 8 ? "[OK clamp to 8]" : "[NOT clamped]");
    return *p == 8 ? 0 : 1;
}
