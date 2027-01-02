@echo off
set KERNEL=%1
if "%KERNEL%"=="" set KERNEL=rtthread.elf

if not exist rtconfig.h (
    echo rtconfig.h not found, run scons first
    exit /b 1
)

findstr /C:"define BSP_QEMU_MPS2_AN385" rtconfig.h >nul 2>&1
if %errorlevel%==0 (
    qemu-system-arm -semihosting -M mps2-an385 -cpu cortex-m3 -nographic -kernel "%KERNEL%"
    exit /b %errorlevel%
)
findstr /C:"define BSP_QEMU_MPS2_AN386" rtconfig.h >nul 2>&1
if %errorlevel%==0 (
    qemu-system-arm -semihosting -M mps2-an386 -cpu cortex-m4 -nographic -kernel "%KERNEL%"
    exit /b %errorlevel%
)
findstr /C:"define BSP_QEMU_MPS2_AN500" rtconfig.h >nul 2>&1
if %errorlevel%==0 (
    qemu-system-arm -semihosting -M mps2-an500 -cpu cortex-m7 -nographic -kernel "%KERNEL%"
    exit /b %errorlevel%
)
findstr /C:"define BSP_QEMU_MPS2_AN505" rtconfig.h >nul 2>&1
if %errorlevel%==0 (
    qemu-system-arm -semihosting -M mps2-an505 -cpu cortex-m33 -nographic -kernel "%KERNEL%"
    exit /b %errorlevel%
)
findstr /C:"define BSP_QEMU_MPS2_AN521" rtconfig.h >nul 2>&1
if %errorlevel%==0 (
    qemu-system-arm -semihosting -M mps2-an521 -nographic -kernel "%KERNEL%"
    exit /b %errorlevel%
)
findstr /C:"define BSP_QEMU_MPS3_AN536" rtconfig.h >nul 2>&1
if %errorlevel%==0 (
    qemu-system-arm -semihosting -M mps3-an536 -nographic -kernel "%KERNEL%"
    exit /b %errorlevel%
)
findstr /C:"define BSP_QEMU_MPS3_AN547_M85" rtconfig.h >nul 2>&1
if %errorlevel%==0 (
    qemu-system-arm -semihosting -M mps3-an547 -cpu cortex-m55 -nographic -kernel "%KERNEL%"
    exit /b %errorlevel%
)
findstr /C:"define BSP_QEMU_MPS3_AN555" rtconfig.h >nul 2>&1
if %errorlevel%==0 (
    qemu-system-arm -semihosting -M mps3-an555 -nographic -kernel "%KERNEL%"
    exit /b %errorlevel%
)
qemu-system-arm -semihosting -M mps3-an547 -cpu cortex-m55 -nographic -kernel "%KERNEL%"
