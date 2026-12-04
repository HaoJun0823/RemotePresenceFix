#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
从原版 RemoPre.exe 生成"启动窗口化"补丁版。

原理：启动窗口 sub_464870 用 0x13 (DDSCL_EXCLUSIVE|FULLSCREEN) 调用
IDirectDraw::SetCooperativeLevel，并把该值写入全局标志 0x4F0F74。
把它改成 0x08 (DDSCL_NORMAL) 后：
  1. 协作级别变为窗口模式；
  2. 全局标志 bit3 置位，所有 SetDisplayMode 分支自动跳过。

只改 2 个字节，文件大小不变。
"""

import hashlib
import os
import shutil
import sys

SOURCE_EXE = r"I:\LocalGames\Remote Presence\RemoPre.exe"
OUTPUT_EXE = r"G:\Projects\RemotePresenceFix\dist\RemoPre.exe"

# (文件偏移, 原字节序列, 新字节序列, 说明)
PATCHES = [
    (0x64960, b"\x13", b"\x08", "mov dword_4F0F74, 13h -> 08h (全局标志)"),
    (0x64968, b"\x13", b"\x08", "push 13h -> push 08h (DDSCL_NORMAL)"),
    # 日志发现的一条漏网日文字符串：VA 0x4D8EEC「全体マップ」(Shift-JIS, 9 bytes)
    # 同区域其余 UI 都是 Big5，唯独这条按 CP950 解不出 -> 显示为 ???
    # 改成繁体「全體地圖」(Big5, 8 bytes)，余下 1 字节补 00。
    (0xD8EEC, bytes.fromhex("91 53 91 CC 83 7D 83 62 83 76"),
              bytes.fromhex("A5 FE C5 E9 A6 61 B9 CF 00"),
              "全体マップ(SJIS) -> 全體地圖(Big5)"),
]


def md5_of(path):
    h = hashlib.md5()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def main():
    if not os.path.isfile(SOURCE_EXE):
        print("找不到原版 exe:", SOURCE_EXE)
        return 1

    os.makedirs(os.path.dirname(OUTPUT_EXE), exist_ok=True)
    shutil.copy2(SOURCE_EXE, OUTPUT_EXE)

    with open(OUTPUT_EXE, "rb") as f:
        data = bytearray(f.read())

    for offset, expected, new_value, description in PATCHES:
        actual = bytes(data[offset:offset + len(expected)])
        if actual != expected:
            print("字节校验失败: 偏移 0x%X 期望 %s 实际 %s" %
                  (offset, expected.hex(" "), actual.hex(" ")))
            print("可能已经打过补丁，或者 exe 版本不同。")
            return 1
        data[offset:offset + len(new_value)] = new_value
        print("0x%06X: %s -> %s  %s" %
              (offset, expected.hex(" "), new_value.hex(" "), description))

    with open(OUTPUT_EXE, "wb") as f:
        f.write(data)

    print("原版 MD5:", md5_of(SOURCE_EXE))
    print("补丁 MD5:", md5_of(OUTPUT_EXE))
    print("输出:", OUTPUT_EXE)
    return 0


if __name__ == "__main__":
    sys.exit(main())
