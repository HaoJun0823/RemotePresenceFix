#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
把 CD 抓轨的 TRACK_xx.wav 转成游戏可直接读取的 BGMWAV\\BGMxx.DAT。

原理：sub_415B80 启动时扫描 dword_4F0F58（= 游戏根 + "SND\\"）下的
BGM / BGMWAV 子目录；只要 SND\\BGMWAV 存在，就不会去找光盘。
sub_4373E0 用 mmio + DirectSound 播放 SND\\BGMWAV\\BGM%02d.DAT，
文件格式就是标准 PCM WAV，改扩展名即可。

注意：目录必须放在 SND\\ 下（不是游戏根目录）！
路径前缀来自 sub_465D80：dword_4F0F58 = dword_4F0F64(游戏根) + aSnd("SND\\")。
"""

import os
import shutil
import sys

TRACKS_DIR = r"G:\Downloads\机甲女战士音乐修补版 ver2\extracted\TRACKS"
GAME_DIR = r"I:\LocalGames\Remote Presence"
BGMWAV_DIR = os.path.join(GAME_DIR, "SND", "BGMWAV")

FIRST_TRACK = 2   # 抓轨从 TRACK_02 开始（TRACK_01 是数据轨）
LAST_TRACK = 14


def main():
    if not os.path.isdir(TRACKS_DIR):
        print("找不到抓轨目录:", TRACKS_DIR)
        return 1

    os.makedirs(BGMWAV_DIR, exist_ok=True)

    total_bytes = 0
    for track_number in range(FIRST_TRACK, LAST_TRACK + 1):
        source_file = os.path.join(TRACKS_DIR, "TRACK_%02d.wav" % track_number)
        target_file = os.path.join(BGMWAV_DIR, "BGM%02d.DAT" % track_number)

        if not os.path.isfile(source_file):
            print("跳过（源不存在）:", source_file)
            continue

        shutil.copy2(source_file, target_file)
        file_size = os.path.getsize(target_file)
        total_bytes += file_size
        print("已写入 %-12s %8.1f MiB" % (os.path.basename(target_file), file_size / 1048576))

    print("合计 %.1f MiB -> %s" % (total_bytes / 1048576, BGMWAV_DIR))
    return 0


if __name__ == "__main__":
    sys.exit(main())
