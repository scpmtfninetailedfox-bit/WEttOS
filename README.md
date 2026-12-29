# WEttOS

Open-source 32-bit bare-metal x86 operating system built with AI just for fun.

## Features

- Multiboot v1 entry (`boot.asm` + `linker.ld`)
- 80x25 VGA text-mode terminal with themes (`dark`, `blue`, `green`) and colors
- PS/2 keyboard polling shell (`help`, `info`, `whoami`, `clear`, `desktop`, `time`, `settings`, `settheme`, `clock`, `reboot`, `games`, `dice`, `guess`, `echo`, `logo`, `repeat`, `setcolor`, `resetcolor`, `acpi`)
- Basic ACPI RSDP / RSDT / FACP discovery
- Scrollback buffer (`Page Up` / `Page Down`)
- `print_kofetch` is present in `kernel.c`, currently disabled in the command dispatcher

## Build and Run (WSL + QEMU)

nasm -f elf32 boot.asm -o boot.o
gcc -m32 -ffreestanding -O2 -Wall -Wextra -c kernel.c -o kernel.o
ld -m elf_i386 -T linker.ld boot.o kernel.o -o os.bin
qemu-system-i386 -kernel os.bin -m 32M -rtc base=localtime -no-reboot

