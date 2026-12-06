# AESL0213N-8250-V1.1 墨水屏价签固件（SSD1680 适配版）

面向 **主板丝印 `AESL0213N-8250-V1.1`**（TLSR8250F512ET32，2.13 英寸 122×250 三色电子墨水屏）的完整逆向资料、已验证硬件参数、SWS 烧录脚本、蓝牙刷图网页与裸机 / BLE 固件源码。

> 本仓库基于 [hungtcs/aesl0213c-tlsr8250](https://github.com/hungtcs/aesl0213c-tlsr8250) 二次开发。
> 上游按 `AESL0213C`（`ZK_TESR21S_V2.1`，HINK-E0213A170 / UC8151）适配；
> 本板的实际屏是 **SSD1680**，命令集和 BUSY 极性与 UC8151 完全不同，因此固件不能直接沿用——本仓库的改动就是把 05 刷图固件迁移到 SSD1680。

---

## 1. 硬件规格（本板实测）

![AESL0213N-8250-V1.1 主板正面](docs/board-AESL0213N-8250-V1.1.jpg)

> 主板丝印 `AESL0213N-8250-V1.1`（另有批次号 `H291263A` / `20211126`），FPC 座 `CON150` 接 2.13" 三色屏。
> 背面调试焊盘为 `GND` / `RXD` / `TXD` / `SWS` / `3V3`，SWS 烧录接线见第 4 节。

| 项目 | 参数 |
| :--- | :--- |
| **主板型号** | `AESL0213N-8250-V1.1`（阿里云计算 / 浙江胜百 ESL 价签） |
| **主控** | Telink `TLSR8250F512ET32`（TC32，48 KB SRAM，512 KB 内置 Flash） |
| **屏幕** | 2.13 英寸 `122 × 250` 三色（黑 / 白 / 第三色），显存 128 × 250（16 字节/行） |
| **屏幕控制器** | **SSD1680**（⚠️ 不是 UC8151，见第 3 节） |
| **驱动协议** | 4-wire SPI，`BUSY` **高电平 = 忙** |
| **背面调试焊盘** | `GND` / `RXD` / `TXD` / `SWS` / `3V3` |
| **原厂固件** | 阿里云 AESL 协议，512 KB 备份见 `backup_20261205.bin` |

### 1.1 GPIO 引脚（从原厂固件反汇编 + 实机点屏验证）

| 功能 | 引脚 | 说明 |
| :--- | :--- | :--- |
| **EPD_PWR** | **PB1** | 高电平有效：`1` = 给墨水屏通电 |
| **EPD_CS** | **PD2** | SPI 片选（低有效） |
| **EPD_DC** | **PD3** | `0` = 命令，`1` = 数据 |
| **EPD_RST** | **PA1** | 硬件复位（低有效） |
| **EPD_CLK** | **PD7** | SPI 时钟 |
| **EPD_MOSI** | **PB7** | SPI 数据（MSB First） |
| **EPD_BUSY** | **PA0** | **高 = 忙，低 = 空闲**（SSD1680 与 UC8151 相反） |
| **LED 红** | **PB4** | 低电平点亮 |
| **LED 绿** | **PB5** | 低电平点亮 |
| **UART_TX / RX** | **PC2 / PC3** | 背面 `TXD` / `RXD`，115200 8N1 |
| **SWS** | **PA7** | 单线烧录口，勿复用 |

---

## 2. 固件清单

| 固件 | 说明 |
| :--- | :--- |
| **`firmware/ble_epd_ssd1680.bin`** | **本板主力固件**：SSD1680 三色屏 BLE 5.0 刷图 + 低电保护 + Telink OTA |
| `firmware/ssd1680_test.bin` | 裸机三色条纹自检（固定延时，不依赖 BLE），用于验证屏幕/排线/供电 |
| `firmware/ble_epd.bin` / `ble_epd_busyfix.bin` | 上游 UC8151 版刷图固件，**本板不适用**（仅留档） |
| `firmware/epd_diag.bin` / `epd_bars.bin` / `uc8151_test.bin` | UC8151 诊断固件，**本板不适用**（仅留档） |
| `firmware/ble_uart_bridge.bin` / `findmy_tag_template.bin` | BLE 串口透传 / FindMy 追踪器（与屏幕无关，可用） |
| `backup_20261205.bin` | 本板原厂 512 KB 全片备份（可随时还原） |

---

## 3. 与上游（UC8151 版）的主要改动

上游 `examples/05_ble_epd/src/epd.c` 是 UC8151 驱动，发过去屏完全不亮（命令集不匹配）。本仓库把它整体迁移到 SSD1680：

| 阶段 | 上游（UC8151） | 本仓库（SSD1680） |
| :--- | :--- | :--- |
| 复位 | RST 低/高各 20 ms | RST 低/高各 30 ms + `0x12` + 500 ms |
| 初始化 | `0x4D 0x55`、`0xA9 0x25`、`0xF3 0x0A` | `0x2F`、`0x01 F9 00 00`、`0x11 01`、`0x44 00 0F`、`0x45 F9 00 00 00`、`0x3C 05`、`0x21 00 80`、`0x18 80` + 500 ms |
| 写显存 | `0x10`（BW）/ `0x13`（RED） | `0x24`（BW）/ `0x26`（RED） |
| 刷屏 | `0x04` → 等 BUSY → `0x12` | `0x22 F7` → `0x20` |
| 休眠 | `0x02` → `0x07 A5` | `0x10 01` |
| BUSY 极性 | **低 = 忙** | **高 = 忙** |
| Y 方向 | 正序 0..249 | **倒序 249..0**（`0x11=01` + `0x45 F9..00` + `0x4F F9 00`） |
| X 方向 | 面板右→左，代码在 122 px 内镜像 | 同样镜像（面板 X 反向，只在 122 px 内翻转，不能翻 128 位） |
| SPI 时序 | 无延时、整段 CS 连续写 | 每半时钟 `sleep_us(1)`、**每字节切 CS** |
| 地址计数器 | 不需要 | 每个平面写前重载 `0x4E/0x4F` |

BLE 协议、GATT 服务、网页、OTA、低功耗、低电保护**全部保持上游原样**，网页端无需任何修改。

### 3.1 四个关键坑（改动的原因）

1. **`0x45` 必须和 `0x11` 配套**
   `0x11 = 0x01` 表示 Y 递减，所以窗口要写成 `0x45 F9 00 00 00`（起点 249 → 终点 0）。
   写成 `0x45 00 00 F9 00` 时数据全落到窗口外，控制器刷出上电随机值——表现为**黑白红雪花屏**。

2. **SPI 速度**
   裸机测试每半时钟约 2 µs；BLE 固件跑 48 MHz，GPIO 翻转只有几十纳秒，SSD1680 会静默丢位。必须 `sleep_us(1)`。

3. **逐字节切 CS**
   v6 测试固件每个字节都拉低/拉高 CS；连续写 4000 字节在 SSD1680 上不可靠。

4. **镜像范围是 122 而不是 128**
   面板可见 122 像素，RAM 每行 128 位。对整行 128 位翻转会整体偏移 6 像素，必须在 `0..121` 内翻转再打包。

---

## 4. SWS 烧录

只需 1 颗 **1 kΩ** 电阻（`RXD`/`TXD` 都不接）：

| USB-TTL（推荐 CH343） | 价签板 |
| :--- | :--- |
| `TX` | 1 kΩ 一端 |
| `RX` | 1 kΩ 另一端 + `SWS` |
| `GND` | `GND` |
| `RTS`（推荐）或 `3.3V` | `3V3` |

```powershell
# Windows
python scripts/TLSR825xComFlasher.py -p COM3 -t 5000 -r wf 0 firmware/ble_epd_ssd1680.bin

# Linux / macOS
bash scripts/flash.sh firmware/ble_epd_ssd1680.bin /dev/ttyUSB0
```

> 烧录只写 `0x00000~0x1EFFF` 的固件区，**不会擦除 `0x76000` 的出厂 MAC**，刷完蓝牙名不变。
> 还原原厂固件：`python scripts/TLSR825xComFlasher.py -p COM3 -t 5000 -r wf 0 backup_20261205.bin`

刷完**拔掉 SWS 线、断电重新上电**。

---

## 5. 网页蓝牙传图

1. 安装依赖并启动本地网页：

   ```bash
   pnpm --dir webapp install
   pnpm --dir webapp dev
   ```

2. 用支持 Web Bluetooth 的浏览器打开 `http://localhost:5173/`（iOS 用 Safari + beacio 插件，Android/桌面用 Chrome/Edge）。
3. 点「连接蓝牙」，选择 `InkCard_XXXX`，选模板或上传图片，点「推送到墨水屏」。
4. 三色屏一次全刷约 15~20 秒，刷新期间绿灯常亮，完成后推送 `0x84` 通知。

> 固件空闲时**不显示任何内容**（切断屏电源进入 16K Deep Retention），只有收到完整 8000 字节图像 + `COMMIT` 才会刷一次。连上蓝牙后屏不动是正常的。

---

## 6. 注意事项

1. **刷机前先备份**：`scripts/backup.sh` 或
   `python scripts/TLSR825xComFlasher.py -p COM3 -t 5000 -r rf 0 524288 backup.bin`
2. **不要刷 UC8151 固件**：`ble_epd.bin`、`epd_bars.bin`、`epd_diag.bin`、`uc8151_test.bin` 在 SSD1680 屏上完全无反应（不是坏了，是命令集不对）。
3. **供电**：三色屏升压瞬时电流大，请用 ≥ 2.6 V 电池或稳定 3.3 V 电源，不要用 USB-TTL 的 3.3 V 直接带屏。
4. **BUSY 是「高 = 忙」**，改代码时别按 UC8151 的「低 = 忙」写。
5. **`0x2F` 只发命令、不带参数**（原厂 v6 序列如此），多发一个字节会让后续命令错位。
6. **镜像**：若图像左右反，检查 `epd_stream_plane()` 的 122 px 镜像；若上下反，调 `0x11` 与 `0x45`/`0x4F` 的方向。
7. **低电页自检**：连上后向 `0xFE02` 写一个字节 `0x05`，会刷内置「LOW BATTERY」页，不依赖 BLE 图像数据，是验证驱动的快速手段。
8. 刷写固件后若蓝牙名变成 `InkCard_FFFF`，说明 `0x76000` MAC 被擦除，需要回刷原厂备份恢复。

---

## 7. 编译

需要 `tc32-elf-gcc`（Telink TC32 工具链）：

- 官方：[Telink IoT Studio](https://www.telink-semi.com)（内置 Windows/Linux `tc32-elf-gcc`）
- 开源镜像：[atc1441/ATC_TLSR_Paper](https://github.com/atc1441/ATC_TLSR_Paper) 的 `Firmware/tc32_linux` / `tc32_windows`
- 本仓库不包含 145 MB 的 `toolchain/`，请自行放到 `toolchain/tc32/` 或加入 `PATH`

```bash
make -C examples/05_ble_epd clean
make -C examples/05_ble_epd -j4
# 产物：examples/05_ble_epd/build/ble_epd.bin（已自动追加 Telink FW CRC）
```

---

## 8. 目录结构

- `docs/`：主板实拍、接线参考、[开发避坑笔记](docs/troubleshooting.md)、协议文档（BLE OTA / SWS 烧录）
- `examples/05_ble_epd/`：**主力刷图固件**（SSD1680 适配版）
- `examples/09_ssd1680_test/`：SSD1680 裸机自检
- `examples/`：其余裸机与 BLE 示例（01 UART、02 EPD 条纹、03 BLE-UART、04 FindMy、06/07/08 UC8151 诊断）
- `firmware/`：预编译固件
- `scripts/`：SWS 烧录 / 备份 / 还原脚本
- `webapp/`：InkCard 网页（模板、BLE 推送、OTA、SWS 网页烧录器）

---

## 9. 变更记录

- **2026-12**：新增 `AESL0213N-8250-V1.1` + SSD1680 适配
  - `examples/05_ble_epd/src/epd.c` 驱动从 UC8151 迁移到 SSD1680
  - 修正 `0x45` 窗口方向（`F9 00 00 00`）
  - SPI 增加 `sleep_us(1)`、改逐字节切 CS
  - BUSY 极性改为高有效，新增 20 s 兜底刷新
  - 122 px 内水平镜像
  - 新增 `firmware/ble_epd_ssd1680.bin`、`firmware/ssd1680_test.bin`

---

## 10. 致谢

- 上游项目：[hungtcs/aesl0213c-tlsr8250](https://github.com/hungtcs/aesl0213c-tlsr8250)（硬件逆向、SWS 烧录、网页、BLE SDK 移植）
- `firmware/ATC_BLE_OEPL.bin` 与 OEPL 协议：[atc1441/ATC_TLSR_Paper](https://github.com/atc1441/ATC_TLSR_Paper)、[OpenEPaperLink](https://openepaperlink.de)
- SWS 烧录脚本：[pvvx/TlsrComSwireWriter](https://github.com/pvvx/TlsrComSwireWriter)
- 裸机头文件与链接脚本：[pvvx/TlsrComProg825x](https://github.com/pvvx/TlsrComProg825x)
- Telink B85m BLE SDK：泰凌微电子

本项目代码遵循上游 `LICENSE`（MIT）。
