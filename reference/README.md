# 版本样本库（逆向对比用）

本目录保存三个可执行文件的原始样本，用于后续对照逆向。**请勿运行其中的样本**；实际游玩请使用 `dist/RemotePresence_Fixed.zip`。

| 文件 | 版本 | 来源 | 大小 | MD5 |
|---|---|---|---|---|
| `RemoPre_JP_SJIS.exe` | 日版（老版本，文字为「制圧」） | `G:\Downloads\RemoPre.exe` | 1,191,936 | `838797bba001a4d1fde2708964c398b9` |
| `RemoPre_ZH-TW_Big5.exe` | 繁中原始版（未打补丁） | `I:\LocalGames\Remote Presence\RemoPre.exe` | 1,163,264 | `49c1aa2e42b1f59f8b1aaaea79f08abe` |
| `RemoPre_Fixed.exe` | 我们的修复版（已打窗口化 + 日文标题补丁） | `I:\LocalGames\Remote Presence\RemoPre_Fix.exe` | 1,163,264 | `bafa8161fa1d31dffcc494c3423fe85f` |

辅助组件（fix 版运行所需，与 `dist/` 中内容一致）：`RemoPreLauncher.exe`、`locale_hook.dll`、`fontfix.ini`。

## 版本指纹

- 日版：Shift-JIS 编码，全文搜到 `制圧`（`90 A7 88 B3`）**58 处**，无 Big5「新細明體」。
- 繁中版：Big5 编码，`鎮壓`（`C2 ED C0 A3`）**30 处**，`新細明體`（`B7 73 B2 D3 A9 FA C5 E9`）1 处。
- 繁中版与 fix 版大小相同，差异仅为 `tools/make_patch.py` 改写的几个字节。

## 待修复问题与线索：最后一关「鎮壓」灰色

用户报告：最后一关在指定平台区域内，繁中版/fix 版的「鎮壓」指令是灰色不可用；日版同位置「制圧」可点击并通关。

繁中版（`RemoPre_ZH-TW_Big5.exe`）已定位到的判定链：

1. `sub_406060`（菜单构建）为第 13 项追加指令，文字来自任务对象虚表 `+104`，
   颜色来自任务对象虚表 `+56`：
   ```c
   color = (*(int (__thiscall **)(int, int))(*(_DWORD *)v46 + 56))(v46, v47) != 0
           ? 0xFFFFFF : 8421504;   // 0x8421504 = 灰色
   ```
2. 任务对象由 `sub_487010` 按 mission 类型创建；当 type/subtype 为 5/1 时走 `sub_4860A0`，
   虚表为 `off_4CBE18`。该虚表 `+56` 指向 `sub_486330`。
3. `sub_486330` 关键汇编：
   ```asm
   mov  eax, [esp+arg_0]
   mov  edx, [eax+0Bh]          ; 单位数据指针
   cmp  byte ptr [edx+0CEh], 1  ; 单位标志
   jnz  short loc_48634B        ; !=1 -> 继续做区域判定
   xor  eax, eax                ; ==1 -> 直接返回 FALSE（菜单置灰）
   retn 4
   loc_48634B:
   rc = { left:190, top:6, right:237, bottom:25 }
   pt = { unit.x (+8), unit.y (+0Ah) }
   call PtInRect                ; 在目标平台区域内才返回 TRUE
   ```
   当前实现中，玩家可控单位的 `+0CEh` 标志正是 `1`（`sub_406060` 多处用
   `byte[unit+0CEh] == 1` 作为「可操作/己方」条件），因此该分支会把「鎮壓」**无条件置灰**，
   后面 `PtInRect` 的区域判定永远走不到。

下一步建议：用 IDA 打开日版样本，找到对应函数（可从 `制圧` 字符串引用或同样的
`PtInRect` + 矩形常量入手），对比 `cmp byte ptr [reg+0CEh], 1` 的条件/跳转方向是否与繁中版不同。
若日版为 `!=1` 才返回 FALSE，则把繁中版该处 2 字节跳转方向改反即可修复；
也可在注入 DLL 里对 `sub_486330` 做 Hook，直接按区域判定返回结果。

## 说明

这些是商业游戏程序，仅用于个人逆向学习与修复研究，不作为分发用途。
