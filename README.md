# Pico Clock Green Firmware

Custom C++17 firmware for the **Waveshare Pico-Clock-Green** (Raspberry Pi Pico / RP2040).

See [doc/pico_clock_green_architecture.md](doc/pico_clock_green_architecture.md) for the full architecture and milestone plan.

## Prerequisites

- CMake (>= 3.13)
- ARM GCC toolchain (`arm-none-eabi-gcc`, `arm-none-eabi-g++`)
- Raspberry Pi Pico SDK (`PICO_SDK_PATH`)

## Build

```bash
cmake -B build -DPICO_SDK_PATH=/home/kgorelov/git/pico/pico-sdk
cmake --build build -j
```

The build produces `build/pico_clock_green.uf2` (along with `.elf`, `.bin`, `.hex`).

## Flash & Debug (USB Serial)

1. Hold **BOOTSEL** on the Raspberry Pi Pico while plugging in USB (it mounts as `RPI-RP2`).
2. Copy `build/pico_clock_green.uf2` onto the `RPI-RP2` mass-storage drive (or use `picotool load -x build/pico_clock_green.uf2`).
3. Open the USB CDC serial port (e.g., `/dev/ttyACM0` at `115200` baud) to view the boot/version banner and periodic heartbeat:
   ```bash
   tio /dev/ttyACM0
   ```
   (or `minicom -D /dev/ttyACM0 -b 115200` / `screen /dev/ttyACM0 115200`).
