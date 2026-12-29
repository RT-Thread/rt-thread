"D:\rtthread\env-windows-v1.3.5\tools\gnu_gcc\arm_gcc\mingw\bin\arm-none-eabi-ld.exe" -Ttext=0x00100000 -e 0x00100000 -o rtthread_tmp.out -b binary rtthread.bin
"D:\rtthread\env-windows-v1.3.5\tools\gnu_gcc\arm_gcc\mingw\bin\arm-none-eabi-objcopy.exe" --rename-section .data=.text,alloc,load,code,contents rtthread_tmp.out rtthread.out
