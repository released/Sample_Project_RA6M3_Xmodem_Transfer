# Sample_Project_RA6M3_Xmodem_Transfer

[繁體中文](README.md) | [English](README.en.md)

Standalone Xmodem transfer example for EK-RA6M3, with PING, ECHO and counters.

- Board/MCU: EK-RA6M3 v1 / R7FA6M3AH3CFC.
- IDE/SDK: e² studio, FSP 6.7.0, LLVM Embedded Toolchain for Arm 22.1.0.
- Default data link: 115200 baud, 8-N-1.
- The PC communicates through an MCU Host Bridge. SCI7 carries separate diagnostic text.
- The 1 ms GPT0 ISR counts and sets flags. `loop()` consumes flags for LED/Log work.

## Build and operation

1. Import this project in e² studio, select FSP 6.7.0 and use **Project → Build Project**.
2. Download `Debug/Sample_Project_RA6M3_Xmodem_Transfer.elf` through the onboard J-Link/SWD, leave the debugger and reset.
3. Connect the data interface and separate diagnostic Log. Use **Open + Probe Host** in the Tool.
4. Select **Xmodem Transfer → Discover Test Target → Transfer Test**.

Command `0x24` starts the XMODEM-CRC128 stream, writes to the diagnostic RAM sink and checks CRC32.

The standalone programmer HEX/ELF is the input. Transfer tests require no App BIN and link no Flash erase/program services.

## Detailed guide

The detailed guide is in Traditional Chinese: [Markdown](docs/PROJECT_GUIDE.md), [offline HTML](docs/PROJECT_GUIDE.html), [PDF](docs/PROJECT_GUIDE.pdf).

- [Wiring and power](docs/PROJECT_GUIDE.html#接線與供電)
- [Boot mode and onboard J-Link](docs/PROJECT_GUIDE.html#Boot-mode-與版載-J-Link)
- [Mechanisms and source](docs/PROJECT_GUIDE.html#機制與原始碼)

Paired projects: `Sample_Project_RA6M3_ISP_Boot_loader_Xmodem` and `Sample_Project_RA6M3_ISP_Boot_loader_Xmodem_app`. Standalone example: `Sample_Project_RA6M3_Xmodem_Transfer`.

Keep J16 open for normal Flash execution. J10 DEBUG USB provides onboard J-Link/SWD programming.
SCI7 Log uses a separate 3.3-V-compatible USB-UART adapter on J23; it is independent of the debug connection.

## UART terminal and ALIVE

- SCI7 Log uses 115200 baud, 8-N-1, independently of the ISP data interface.
- MCU Log TX: P613/J23-2. MCU Log RX: P614/J23-1. USB-UART and EVB share a ground and use 3.3 V compatible signals.
- Terminal commands `Z`, `z`, `X` and `x` request a normal MCU software reset, without Enter.
- Foreground `UARTx_Process()` owns these keys. An active ISP stream, incomplete packet or outstanding reply defers reset until idle.
- The reset message completes before reset. This does not send Tool Enter Boot or set an ENTER cookie.
- Each ALIVE line increments an independent `uint32_t g_u32_counter` by 1: `count=1, 2, 3...`. Startup initializes it to 0.
- `get_tick()` remains the 1 ms timer and timeout source. Boot has no terminal command handler.

## Packet trace

- Custom Transfer and App use the same framed RX/TX trace format as RL78/RH850: sequence, command, length and complete payload.
- Payload bytes use uppercase hexadecimal, 8 bytes per CRLF row. A final row with fewer than 8 bytes also ends with CRLF. Empty payloads use `data=[]`.
- The foreground handles formatting through the complete `tiny_printf()` formatter. Interrupt callbacks only queue data.
- A bounded 4-record queue keeps protocol handling active when Log output cannot keep up. Overflow is reported as `TRACE ISP LOG_DROP=0xNNNN`.
- I2C TX is logged after physical reply completion. An abandoned reply is not logged as delivered.
- ALIVE waits for a packet trace to finish, preserving the pending timer event.
- Xmodem framed commands use the UART trace label. CRC128 streaming remains serviced without logging every raw block.
- `RA6M3_LOG_ENABLE` in `src/isp_project_config.h` controls diagnostic trace and periodic Log. Boot excludes packet trace.

## Role and startup flow

- Role: Transfer.
- [RA6M3 / Xmodem Boot/App flow and platform differences](https://released.github.io/slide_boot_loader_for_RA6/architecture.html#boot-flow-ra6m3-xmodem).
- Transfer uses its own programmer HEX and has no Flash-update path.
- Boot and App must retain matching image and IRQ contracts.
- [Board-evidence scope, timings and result limits](https://released.github.io/slide_boot_loader_for_RA6/experiments.html#ra6m3-xmodem-update-measurements).

## XMODEM workflow

- EK-RA6M3 v1 uses SCI8 for XMODEM-CRC128 data and independent SCI7 for Log.
- Standalone Transfer uses command `0x24` with a RAM sink for PING/ECHO/counters and CRC128 streaming. It requires no App BIN and writes no Flash.
- The paired Boot/App supports the formal App and 64, 128, 256, 512, 1024 and 1952 KiB update images.
- Completion requires END/EOT acknowledgement, full-image CRC, APP_READY and all 256 installed metadata bytes.
- `RA6M3_BOOT_LOG_ENABLE` controls Boot text and defaults to `0`. Current measurements use Boot Log disabled. Measurements with per-page Log enabled remain separately identified.
- Host counter assessment remains `UNAVAILABLE`; Bridge UART counters and Device lifetime snapshots retain their separate scope.
- [Update timings and source reports](https://released.github.io/slide_boot_loader_for_RA6/experiments.html#ra6m3-xmodem-update-measurements).
- Source repositories: [Transfer](https://github.com/released/Sample_Project_RA6M3_Xmodem_Transfer) / [Boot](https://github.com/released/Sample_Project_RA6M3_ISP_Boot_loader_Xmodem) / [App](https://github.com/released/Sample_Project_RA6M3_ISP_Boot_loader_Xmodem_app).
