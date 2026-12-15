# 用 MSVC x86 编译 locale_hook.dll / RemoPreLauncher.exe / test_hook.exe
# 运行方式：PowerShell -ExecutionPolicy Bypass -File tools\build_launcher.ps1

Remove-Item Env:https_proxy,Env:http_proxy -ErrorAction SilentlyContinue

$vs = 'C:\Program Files\Microsoft Visual Studio\18\Community'
Import-Module "$vs\Common7\Tools\Microsoft.VisualStudio.DevShell.dll"
Enter-VsDevShell -VsInstallPath $vs -DevCmdArguments '-arch=x86'

# DevShell 在本机不会自动补 Windows SDK 路径（reg.exe 被沙箱拦截时尤其如此），手工补上
$sdk = 'C:\Program Files (x86)\Windows Kits\10'
$ver = '10.0.26100.0'
$env:INCLUDE = "$env:INCLUDE;$sdk\Include\$ver\um;$sdk\Include\$ver\shared;$sdk\Include\$ver\ucrt;$sdk\Include\$ver\winrt"
$env:LIB     = "$env:LIB;$sdk\Lib\$ver\um\x86;$sdk\Lib\$ver\ucrt\x86"

$root = Split-Path -Parent $PSScriptRoot
$src  = Join-Path $root 'src'
$out  = Join-Path $root 'dist'
New-Item -ItemType Directory -Force -Path $out | Out-Null

Push-Location $out
try {
    cl.exe /nologo /O2 /MT /LD "$src\locale_hook.c" /Fe:locale_hook.dll /Fo:locale_hook.obj /link kernel32.lib user32.lib gdi32.lib
    cl.exe /nologo /O2 /MT     "$src\launcher.c"    /Fe:RemoPreLauncher.exe /Fo:launcher.obj /link kernel32.lib user32.lib
    cl.exe /nologo /O2 /MT     "$src\test_hook.c"   /Fe:test_hook.exe /Fo:test_hook.obj /link kernel32.lib user32.lib
    cl.exe /nologo /O2 /MT /utf-8 "$src\test_fontfix.c" /Fe:test_fontfix.exe /Fo:test_fontfix.obj /link kernel32.lib user32.lib gdi32.lib
    cl.exe /nologo /O2 /MT /utf-8 "$src\test_status.c"  /Fe:test_status.exe  /Fo:test_status.obj  /link kernel32.lib user32.lib gdi32.lib
    cl.exe /nologo /O2 /MT /utf-8 "$src\test_listbox.c" /Fe:test_listbox.exe /Fo:test_listbox.obj /link kernel32.lib user32.lib gdi32.lib
    cl.exe /nologo /O2 /MT /utf-8 "$src\test_colordepth.c" /Fe:test_colordepth.exe /Fo:test_colordepth.obj /link kernel32.lib user32.lib gdi32.lib
    cl.exe /nologo /O2 /MT /utf-8 "$src\test_exepatch.c" /Fe:test_exepatch.exe /Fo:test_exepatch.obj /link kernel32.lib user32.lib gdi32.lib
} finally {
    Pop-Location
}

Get-ChildItem $out | Where-Object { $_.Name -match 'locale_hook|RemoPreLauncher|test_hook' } |
    Select-Object Name,Length | Format-Table -AutoSize
