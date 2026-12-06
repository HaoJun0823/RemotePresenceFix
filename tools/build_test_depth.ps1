# 只编译 test_colordepth.exe（快速迭代）
Remove-Item Env:https_proxy,Env:http_proxy -ErrorAction SilentlyContinue
$vs = 'C:\Program Files\Microsoft Visual Studio\18\Community'
Import-Module "$vs\Common7\Tools\Microsoft.VisualStudio.DevShell.dll"
Enter-VsDevShell -VsInstallPath $vs -DevCmdArguments '-arch=x86'
$sdk = 'C:\Program Files (x86)\Windows Kits\10'
$ver = '10.0.26100.0'
$env:INCLUDE = "$env:INCLUDE;$sdk\Include\$ver\um;$sdk\Include\$ver\shared;$sdk\Include\$ver\ucrt;$sdk\Include\$ver\winrt"
$env:LIB     = "$env:LIB;$sdk\Lib\$ver\um\x86;$sdk\Lib\$ver\ucrt\x86"
$root = Split-Path -Parent $PSScriptRoot
Push-Location (Join-Path $root 'dist')
try {
    cl.exe /nologo /O2 /MT /utf-8 "$root\src\test_colordepth.c" /Fe:test_colordepth.exe /Fo:test_colordepth.obj /link kernel32.lib user32.lib
} finally { Pop-Location }
