# -*- coding: utf-8 -*-
"""
打包一份"干净"的可直接运行游戏 zip。

- 来源：I:\\LocalGames\\Remote Presence（修复后的实际游戏目录）
- 输出：dist\\RemotePresence_Fixed.zip
- zip 内顶层目录统一为 "Remote Presence/"，解压即用
- 排除：IDA 数据库、运行日志、个人存档、自动生成的临时目录
- 包含：全部游戏资源 + 修复 exe + 注入壳 + BGMWAV(13 首) + 使用说明
"""
import os
import sys
import zipfile

GAME_DIR = r"I:\LocalGames\Remote Presence"
ROOT     = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT      = os.path.join(ROOT, "dist", "RemotePresence_Fixed.zip")
USAGE    = os.path.join(ROOT, "使用说明.md")
ARC_ROOT = "Remote Presence"

# 完全排除的文件（按文件名）
EXCLUDE_FILES = {
    "hook_log.txt",
    "RemoPre.exe.i64",
    "RemoPre.exe.idb",
    # 补丁已全部搬进 locale_hook.dll，分发只需原版 exe + 壳。
    # Fix 版仅本地留作兼容回退，不进分发包，避免误双击绕过壳。
    "RemoPre_Fix.exe",
}
# 完全排除的顶层目录
EXCLUDE_DIRS = {"SAVE"}
# 排除的后缀
EXCLUDE_EXT = (".i64", ".idb", ".id0", ".id1", ".id2", ".nam", ".til",
               ".obj", ".log", ".tmp")


def should_skip(relpath):
    parts = relpath.split(os.sep)
    if parts and parts[0] in EXCLUDE_DIRS:
        return True
    name = parts[-1]
    if name in EXCLUDE_FILES:
        return True
    if name.lower().endswith(EXCLUDE_EXT):
        return True
    return False


def main():
    if not os.path.isdir(GAME_DIR):
        print("找不到游戏目录:", GAME_DIR)
        return 1
    os.makedirs(os.path.dirname(OUT), exist_ok=True)

    total_files = 0
    total_bytes = 0
    # ZIP_DEFLATED 对 WAV 收益有限但资源文件可压，用默认级别即可
    with zipfile.ZipFile(OUT, "w", zipfile.ZIP_DEFLATED, compresslevel=6,
                         allowZip64=True) as zf:
        for dirpath, dirnames, filenames in os.walk(GAME_DIR):
            dirnames.sort()
            filenames.sort()
            # 就地裁剪要遍历的子目录
            dirnames[:] = [d for d in dirnames
                           if not should_skip(os.path.relpath(
                               os.path.join(dirpath, d), GAME_DIR))]
            for fn in filenames:
                full = os.path.join(dirpath, fn)
                rel = os.path.relpath(full, GAME_DIR)
                if should_skip(rel):
                    continue
                arcname = ARC_ROOT + "/" + rel.replace(os.sep, "/")
                zf.write(full, arcname)
                total_files += 1
                total_bytes += os.path.getsize(full)
                if total_files % 25 == 0:
                    print("已加入 %d 个文件 ..." % total_files)

        # 空 SAVE 目录：游戏需要它存在，但不打包个人存档
        zf.writestr(ARC_ROOT + "/SAVE/", b"")

        # 使用说明
        if os.path.isfile(USAGE):
            zf.write(USAGE, ARC_ROOT + "/使用说明.md")

    print("\n完成:", OUT)
    print("文件数:", total_files)
    print("原始大小: %.1f MiB" % (total_bytes / 1024 / 1024))
    print("zip 大小: %.1f MiB" % (os.path.getsize(OUT) / 1024 / 1024))
    return 0


if __name__ == "__main__":
    sys.exit(main())
