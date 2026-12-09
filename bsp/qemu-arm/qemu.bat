@echo off
set KERNEL=%1
if "%KERNEL%"=="" set KERNEL=rtthread.elf
findstr /C:"define BSP_QEMU_MPS2_AN505" rtconfig.h >nul 2>&1
if %errorlevel%==0 (
    qemu-system-arm -M mps2-an505 -cpu cortex-m33 -nographic -kernel "%KERNEL%"
    exit /b %errorlevel%
)
qemu-system-arm -M mps3-an547 -cpu cortex-m55 -nographic -kernel "%KERNEL%"
