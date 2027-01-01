#!/bin/sh
# 在 BSP 目录下运行：sh check_env.sh
echo "============================================"
echo "[1] 环境变量（当前 shell）"
echo "    RTT_EXEC_PATH=${RTT_EXEC_PATH:-<未设置>}"

echo
echo "[2] 目录与编译器是否存在"
if [ -x "${RTT_EXEC_PATH}/arm-none-eabi-gcc" ]; then
    echo "    OK: $RTT_EXEC_PATH/arm-none-eabi-gcc"
    "${RTT_EXEC_PATH}/arm-none-eabi-gcc" --version | head -1
else
    echo "    BAD: ${RTT_EXEC_PATH}/arm-none-eabi-gcc 不存在"
    echo "    注意：4.1.1 的 tools/building.py 在路径不存在时会删除 RTT_EXEC_PATH 并回退默认值"
fi

echo
echo "[3] rtconfig.py 解析后的值"
python3 -c "import rtconfig; print('    EXEC_PATH =', rtconfig.EXEC_PATH)" 2>/dev/null \
  || python -c "import rtconfig; print('    EXEC_PATH =', rtconfig.EXEC_PATH)" 2>/dev/null \
  || echo "    python 不可用"

echo
echo "[4] scons 实际使用的编译器（dry-run）"
scons -c >/dev/null 2>&1
scons --verbose -n 2>/dev/null | grep -m1 "arm-none-eabi-gcc -o" | cut -c1-150 || echo "    未捕获到命令行（确认 scons 在 PATH 中）"
