@echo off
rem 在 BSP 目录下运行本脚本（cmd / ConEmu）
setlocal enabledelayedexpansion
echo ============================================
echo [1] 环境变量（当前窗口）
if "%RTT_EXEC_PATH%"=="" (
    echo     RTT_EXEC_PATH 未设置
) else (
    echo     RTT_EXEC_PATH=%RTT_EXEC_PATH%
)
echo.
echo [2] 目录与编译器是否存在
if exist "%RTT_EXEC_PATH%\arm-none-eabi-gcc.exe" (
    echo     OK: 找到 arm-none-eabi-gcc.exe
    "%RTT_EXEC_PATH%\arm-none-eabi-gcc.exe" --version | findstr /i "gcc"
) else (
    echo     BAD: "%RTT_EXEC_PATH%\arm-none-eabi-gcc.exe" 不存在
    echo     常见原因：指到了工具链根目录而不是 bin 目录；或 setx 后没有重开窗口
    echo     注意：4.1.1 的 tools/building.py 发现该路径不存在时，会删除 RTT_EXEC_PATH
    echo           并静默回退到 rtconfig.py 里的默认值，表现为“设了没生效”
)
echo.
echo [3] rtconfig.py 解析后的值（真正传给编译器的 EXEC_PATH）
python -c "import rtconfig;print('     EXEC_PATH =',rtconfig.EXEC_PATH)" 2>nul || echo     python 不在 PATH，无法解析
echo.
echo [4] scons 实际使用的编译器（先清理再 dry-run）
scons -c >nul 2>&1
set "FIRST="
for /f "delims=" %%L in ('scons --verbose -n 2^>nul ^| findstr /i /c:"arm-none-eabi-gcc -o"') do if not defined FIRST set "FIRST=%%L"
if defined FIRST (echo     !FIRST:~0,120!...) else (echo     没有编译动作，或 scons 不在 PATH 中)
echo.
echo 提示：第 [3] 行与第 [4] 行应指向同一个 bin 目录；若 [4] 显示 not found，说明 PATH/EXEC_PATH 不一致。
endlocal
