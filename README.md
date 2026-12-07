# MouseWheelFix

面向 macOS 10.15–26（x86_64）的极简、纯内核态鼠标滚轮方向反转过滤驱动（Bundle ID: `angus.ai.mousewheelfix`）：零第三方常驻 App、零辅助功能权限、零定时器唤醒，让你在系统设置开启「自然滚动」保留原生触控板体验的同时，自动让所有外接 USB 与蓝牙 / BLE 鼠标保持传统滚轮方向。

## 核心优势（除了反转滚轮，什么都不干）

1. **零额外干预、零功耗唤醒**
   - 不篡改指针加速度、不修改按键映射、不创建任何 `IOTimerEventSource` 或后台轮询线程，空闲期间 0 唤醒，完全不影响系统休眠与 CPU Package C3–C10。
2. **不替换原生 USB / 蓝牙驱动**
   - 挂载在 `IOHIDInterface` 轻量过滤层（`MouseWheelFix` → `MouseWheelVirtualDevice`），上游继续由苹果原生 `IOUSBHostHIDDevice` / `IOBluetoothHIDDriver` / `IOHIDUserDevice` 驱动，下游继续由原生 `AppleUserHIDEventDriver` / `IOHIDEventDriver` 接管，无需单独编写蓝牙或 USB 硬件驱动。
3. **USB 与蓝牙 / BLE 鼠标自动匹配，绝不误伤触控板**
   - 启动时动态解析每只鼠标自己的 USB HID 1.11 Report Descriptor，精确定位垂直滚轮（`Wheel 0x01:0x38`）与水平滚轮（`AC Pan 0x0C:0x0238`）的 Report ID、位偏移与有符号位宽（含 `-128 → +127` 防溢出钳位），只取反滚轮字段，其余所有位原样透传。
   - 自动排除内置/外置触控板（`MT Built-In`、`HIDDefaultBehavior = Trackpad`、`I2C`/`SPI`/`ADB`）及无物理滚轮的键盘/耳机/手柄。
4. **多鼠标并发 + 多轴独立控制 + 跨版本 ABI 安全**
   - 支持同时接入多只 USB / 2.4G 接收器 / 蓝牙鼠标，各自独立实例化互不干扰；垂直与水平滚轮可按全局或 `VID:PID` 独立开关。
   - 内置跨版本 `IOHIDDevice` ABI 隔离填充与热插拔安全终止路径（已在 macOS 26.7.1 实机验证双 USB 鼠标与罗技 BLE 鼠标热插拔/重连零 Panic）。

## 配置与按设备定制

所有配置位于 `src/macos/Info.plist` 的 `IOKitPersonalities -> MouseWheelFix_HIDMouse` 下：

| 配置项 | 默认值 | 说明 |
| :--- | :--- | :--- |
| `InvertUSB` | `true` | 自动反转所有带物理滚轮的 USB / 2.4G 接收器鼠标 |
| `InvertBluetoothAll` | `true` | 自动反转所有带物理滚轮的蓝牙 / BLE 鼠标；设为 `false` 时仅对 `BluetoothDevices` 白名单生效 |
| `InvertVertical` | `true` | 反转垂直滚轮（`Generic Desktop: Wheel 0x01:0x38`） |
| `InvertHorizontal` | `true` | 反转水平滚轮（`Consumer: AC Pan 0x0C:0x0238`） |
| `BluetoothDevices` | 示例字典 | 当 `InvertBluetoothAll = false` 时，按 `"VVVV:PPPP"`（大写 16 进制 `VID:PID`）指定需要反转的特定蓝牙鼠标 |
| `DeviceOverrides` | `{}` | 按 `"VVVV:PPPP"` 针对某只 USB 或蓝牙鼠标单独覆盖 `Enabled` / `InvertVertical` / `InvertHorizontal` |

### 常用 `boot-args` 启动参数
- `-mwfoff`：临时全局禁用滚轮反转。
- `-mwfbtall`：强制开启全部蓝牙鼠标自动匹配。
- `-mwfbt=VVVV:PPPP`：临时指定某只蓝牙鼠标启用反转（例如 `-mwfbt=046D:B01A`）。
- `-mwfnovert` / `-mwfnohoriz`：临时关闭垂直或水平滚轮反转。

## 目录结构

```text
MouseWheelFix/
├── include/mwf/              # 零 IOKit 依赖的核心解析与策略头文件
├── src/core/                 # 纯 C++17 HID 描述符解析器、位级滚轮取反引擎与匹配策略
├── src/macos/                # macOS IOKit 过滤层（MouseWheelFix / MouseWheelVirtualDevice / Info.plist）
├── tests/                    # 主机端 C++17 单元测试（ASan + UBSan + -Werror）
├── scripts/build_kext.sh     # macOS 一键构建脚本
├── MouseWheelFix.xcodeproj/  # Xcode 工程文件
├── LICENSE                   # GNU General Public License v3.0
├── NOTICE                    # GPLv3 Section 7(b) 署名与开源要求
└── README.md
```

## 依赖声明、编译与安装

### 依赖声明
- **运行时依赖**：**零第三方 Kext 依赖**，仅链接 macOS 系统内建 `IOHIDFamily` 与核心 KPI（`com.apple.kpi.{bsd,iokit,libkern,mach}`），完整保留 SIP，无需修改系统分区。
- **编译期依赖**：本仓库**不内置第三方 SDK**；编译前请自行克隆 BSD-3-Clause 协议的 [`acidanthera/MacKernelSDK`](https://github.com/acidanthera/MacKernelSDK) 至项目根目录 `MacKernelSDK/`（用于补齐现代 Xcode 删减的内核 `IOHIDDevice.h` / `IOHIDInterface.h` 头文件并兼容 macOS 10.15–26）。

### 编译与测试
1. 运行主机端 C++17 自动化校验（macOS / Linux）：
   ```bash
   make clean && make test
   ```
2. 编译 `MouseWheelFix.kext`（macOS）：
   ```bash
   git clone https://github.com/acidanthera/MacKernelSDK.git MacKernelSDK
   ./scripts/build_kext.sh
   ```
   也可直接用 Xcode 打开 `MouseWheelFix.xcodeproj` 选择 `MouseWheelFix`（`x86_64`）编译。

### OpenCore 注入与验证
1. 将编译好的 `MouseWheelFix.kext` 放入 `EFI/OC/Kexts/` 并在 `config.plist -> Kernel -> Add` 中启用（`ExecutablePath = Contents/MacOS/MouseWheelFix`，`PlistPath = Contents/Info.plist`）。
2. 在 macOS **系统设置 → 触控板** 中**开启「自然滚动」**，重启即可实现「触控板自然滚动 + USB/蓝牙鼠标传统滚动」。
3. 重启后可用只读命令核验挂载状态：
   ```zsh
   kmutil showloaded --list-only 2>/dev/null | grep -i mousewheel
   ioreg -r -c MouseWheelFix -d 2 | grep -E "MouseWheelFix|Invert|HasVerticalWheel|HasHorizontalPan"
   ```

## 当前支持范围与边界
- **支持范围**：macOS 10.15 Catalina – macOS 26 Tahoe（x86_64）；所有通过标准 HID 报表上报 `Wheel (0x01:0x38)` 或 `AC Pan (0x0C:0x0238)` 的有线 USB、2.4G 接收器、传统蓝牙与 BLE 鼠标。
- **明确边界**：不干预内置/外置触控板（如 `ElanI2C` / Apple Trackpad）及 Apple Magic Mouse 的纯多点触控手势滚动。

## 开源协议与署名要求

本项目采用 **[GNU General Public License v3.0 (GPL-3.0)](https://www.google.com/search?q=LICENSE)** 协议开源，并附带 [NOTICE](https://www.google.com/search?q=NOTICE) 中的 GPLv3 Section 7(b) 署名条款：
- 任何二次分发、修改、衍生作品或集成（源码或二进制形式）均须在显著位置保留原作者 **Angus (angus666888)** 署名及本仓库链接；
- 必须完整保留根目录下的 `LICENSE`、`NOTICE` 文件与源码版权头；
- 任何衍生作品均须继续以 **GPL-3.0（或更高版本）** 完整公开对应源代码。
