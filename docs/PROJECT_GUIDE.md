# EK-RA6M3 Xmodem 獨立傳輸測試指南

[繁體中文 README](../README.md) · [English README](../README.en.md)

EK-RA6M3 的 Xmodem 獨立傳輸測試範例，提供 PING、ECHO 與計數器。

PC／MCU Host Bridge／RA6M3 Device 為三個角色。此工程執行 Device 端功能。
資料介面與 Log 使用不同接線。

## 快速目錄

- [接線與供電](#接線與供電)
- [Boot mode 與版載 J-Link](#Boot-mode-與版載-J-Link)
- [e² studio 建置與輸出](#e²-studio-建置與輸出)
- [Tool 操作](#Tool-操作)
- [封包格式](#封包格式)
- [機制與原始碼](#機制與原始碼)

## 接線與供電

| 用途 | MCU 訊號 | EVB 接點 |
| --- | --- | --- |
| Device data TX | SCI8 / P105 | PMOD2 J25-2 |
| Device data RX | SCI8 / P104 | PMOD2 J25-3 |
| Log TX | SCI7 / P613 | J23-2 |
| Log RX | SCI7 / P614 | J23-1 |
| LED1 | P403，active-high | 板載藍色 LED，E27 保持連通 |
| 共地 | GND | 例如 PMOD2 J25-5 |

- UART TX 交叉接至對端 RX，所有裝置共地。
- 本板 I/O 使用相容的 3.3 V 訊號。Host 電壓不相容時，使用合適的位準轉換。
- PMOD／mikroBUS／shield 保持與上述訊號相容，避免額外模組共用相同腳位。
- IIC2 板上 R11／R41 提供 1.5 kΩ 上拉至 3.3 V。
- Device 的 SCI8 通道號不是 Tool 的 Bridge port 編號。Bridge port 依 Host 實際接線選擇。
- Tool 共用文件的 Device Log／UART0 Log 用語，在本範例對應獨立 SCI7。

## Boot mode 與版載 J-Link

- J10 DEBUG USB：版載 SEGGER J-Link，介面選 SWD。
- J8：1–2。J9：開路。J29：四組短路帽保持接上。
- J16：開路，從使用者 Flash 啟動。
- J16 短路後重置會選擇 MCU ROM SCI／USB loader。
- P201／MD 保留給硬體啟動模式，不設定為 GPIO 輸出。
- J15 預設 1–2，用於 USB FS 電源路徑。
- 本範例 Log 從 J23 另接 USB-UART。J-Link 連線與 Log 分開。

## e² studio 建置與輸出

1. 以 **Existing Projects into Workspace** 匯入目前工程。
2. 確認 FSP 6.7.0、R7FA6M3AH3CFC、EK-RA6M3 與 LLVM22.1.0。
3. 開啟 `configuration.xml` 檢視 Stack、Pins 與 Clock。
4. 修改 FSP 設定後，明確執行 **Generate Project Content**。
5. 執行 **Project → Build Project**。

建置會檢查既有設定並產生目前角色的映像。正常建置保留可編輯 FSP 設定。
`build.bat` 為可選的自動化入口。IDE 建置是主要操作方式。

- `Debug/Sample_Project_RA6M3_Xmodem_Transfer.elf`：e² studio／J-Link 使用。
- `Debug/Sample_Project_RA6M3_Xmodem_Transfer.hex`：目前角色的 programmer 映像。
- `Debug/Sample_Project_RA6M3_Xmodem_Transfer.srec` 與 `.map`：相同建置的映像／連結資料。

預設時鐘為 24 MHz 晶體、PLL240 MHz、CPU/PCLKA/PCLKD120 MHz、PCLKB/FCLK60 MHz。
GPT0 每 1 ms 進入 `tmr_1ms_IRQ()`，每 500 ms／1000 ms 設定旗標。
`loop()` 在短臨界區取走旗標，再執行 LED／Log。

## Tool 操作

Tool 需具備 A3V1／RA6M3 映像識別支援。Host Link 仍使用已支援的 MCU Host Bridge。
Device 介面的預設值為 115200 baud，8-N-1。

1. 在 e² studio 匯入此工程，確認 FSP 6.7.0，執行 **Project → Build Project**。
2. 以版載 J-Link／SWD 下載 `Debug/Sample_Project_RA6M3_Xmodem_Transfer.elf`，結束除錯後重置。
3. 完成資料線與獨立 Log 接線，開啟 Tool 並執行 **Open + Probe Host**。
4. 選擇 **Xmodem Transfer → Discover Test Target → Transfer Test**。

XMODEM-CRC128 串流由 command `0x24` 啟動，寫入診斷 RAM sink 並核對 CRC32。

Transfer 使用自己的 programmer HEX／ELF。測試不需要 App BIN，且未連結 Flash erase／program 服務。

Boot 預設靜默。App／Transfer 每秒輸出 ALIVE，並於啟動時列出 Log 接腳。
Log 或 LED 失敗各自保留錯誤狀態。
初始化失敗不會顯示 ISP ready。

未知結果先保留 Tool Log 與 JSON／HTML report，再以唯讀 Discover／metadata readback 確認狀態。
未確認的 END／EOT 不會授權自動重寫。

## 封包格式

- Framed control：`IS`、version、type、LE16 sequence、command、status、LE16 length、payload、LE32 CRC32。
- header 為 10 bytes，payload 上限 96 bytes，完整 frame 上限 110 bytes。
- CRC32/ISO-HDLC 涵蓋 header 與 payload。
- metadata 為 256 bytes，使用四個 64-byte 片段 staging／readback。
- 共用 INFO：`01`。App ENTER：`02`。App／Boot READ_METADATA：`08`。
- Boot 更新 command：METADATA `03`、START `04`、WRITE `05`、END `06`、ABORT `07`。
- PING `20`、ECHO `21` 與診斷計數器由 App／Transfer 提供。
- command `0x24` 進入診斷 CRC128 串流。
- Boot 以 START 進入更新串流，SOH block 為 128 bytes。
- block 使用 CRC16/XMODEM，最後一個傳輸 block 以 `0x1A` 補齊。
- 更新資料使用 SOH／EOT 串流，framed WRITE／END 適用於 UART ISP／I2C ISP。
- EOT 完成後才回 ACK，App／Transfer 的串流 sink 僅核對資料 CRC32。

## A3V1 映像配置

| 區域 | 位址或大小 |
| --- | --- |
| Boot | `0x00000000`–`0x0000FFFF`，64 KiB |
| App 更新區 | `0x00010000`–`0x001F7FFF`，1952 KiB |
| 保留最後區塊 | `0x001F8000`–`0x001FFFFF`，32 KiB |
| Entry prefix | App + `0x000`，SP／Thumb reset |
| Metadata | App + `0x100`，256 bytes |
| A3V1 descriptor | App + `0x200`，32 bytes |
| 完整向量表 | App + `0x400`，112 entries |
| 可執行碼起點 | App + `0x600` |
| CRC32 | BIN 最後 4 bytes，little-endian |
| RAM 交接保留 | `0x2007FFE0`–`0x2007FFFF`，32 bytes |

standalone Transfer 僅使用自己的 programmer 映像。

## 傳輸與前景排程

```mermaid
flowchart TD
    subgraph IRQ[Interrupt context]
      A[SCI8 RX] --> B[Bounded RAM RX ring]
      T[GPT0 every 1 ms] --> U[Count and set timer flags]
    end
    subgraph MAIN[Foreground loop]
      B --> C[Validate complete frame and CRC]
      C --> D[PING, ECHO and counters]
      D --> E[Complete binary reply]
      U -.-> F[Consume flags; LED and diagnostic Log]
    end
```

- ISR 僅收資料、更新有界狀態或設定 timer 旗標。
- 封包驗證、回覆、LED 與文字輸出在前景處理。
- 資料介面使用 SCI8 RAM ring。
- PING／ECHO 與串流測試使用診斷資料，不安裝 App。

## 機制與原始碼

| 原始碼 | 責任 |
| --- | --- |
| `src/custom_func.c/.h` | `hardware_init()`、`loop()`、timer 旗標、LED 與 `SendChar()` |
| `src/misc_config.c/.h` | 旗標與 buffer 操作、dump helpers |
| `src/retarget.c/.h`、`retarget_full.inc` | 完整 `tiny_printf()` 格式器與獨立 Log |
| `src/hal/device/` | FSP board adapter、資料通道 |
| `src/hal/isp/` | frame、role command、CRC128 與前景 orchestration |
| `src/hal/image/` | metadata、A3V1 layout 與 installed-image gate |

配對 Boot 工程的 `src/hal/flash/` 另管理 HP Flash API 與 128-byte page writer。
App／Transfer 不注入 erase／program callback。
每個工程保有自己的 source、FSP configuration 與建置工具。

配對工程：`Sample_Project_RA6M3_ISP_Boot_loader_Xmodem`、`Sample_Project_RA6M3_ISP_Boot_loader_Xmodem_app`。
相同介面的 standalone 工程：`Sample_Project_RA6M3_Xmodem_Transfer`。

## 參考資料

- [EK-RA6M3 v1 使用手冊](https://www.renesas.com/en/document/mat/ek-ra6m3-v1-users-manual)
- [Renesas FSP](https://github.com/renesas/fsp)，此工程選用 6.7.0。
- [Tool 操作指南](https://released.github.io/slide_simple_renesas_isp_tool/)

實板驗證需涵蓋 standalone 執行、資料傳輸、default／大尺寸 App 更新與重啟。
建置及記憶體模型不代表電氣條件與實際 Flash／開機時序已驗證。

## XMODEM 流程

- EK-RA6M3 v1 使用 SCI8 傳送 XMODEM-CRC128 資料，SCI7 獨立輸出 Log。
- Standalone Transfer 以 command `0x24` 與 RAM sink 執行 PING／ECHO／counters 及 CRC128 串流。不需要 App BIN，也不擦寫 Flash。
- 配對 Boot／App 支援正式 App，以及 64、128、256、512、1024、1952 KiB 更新映像。
- 完成條件包含 END／EOT 回覆、完整映像 CRC、APP_READY 與全部 256-byte installed metadata。
- `RA6M3_BOOT_LOG_ENABLE` 控制 Boot 文字，預設為 `0`。目前耗時表使用關閉 Boot Log 的設定，逐頁 Log 開啟的量測另外保留。
- Host counter assessment 維持 `UNAVAILABLE`。Bridge UART counters 與 Device lifetime snapshot 保留各自的計數範圍。
- [更新耗時與來源報告](https://released.github.io/slide_boot_loader_for_RA6/experiments.html#ra6m3-xmodem-update-measurements)。
- 來源碼：[Transfer](https://github.com/released/Sample_Project_RA6M3_Xmodem_Transfer)／[Boot](https://github.com/released/Sample_Project_RA6M3_ISP_Boot_loader_Xmodem)／[App](https://github.com/released/Sample_Project_RA6M3_ISP_Boot_loader_Xmodem_app)。
