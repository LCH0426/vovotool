# 国服左 Alt：指针捕获与被取消的按键

## 实测（TB710FU，Android 15，有线 RS 8）

这些事件来自同一次按键。evdev 使用设备的实时时钟，以下已换算为平板本地时间。

| 时间 | 观察 |
| --- | --- |
| 18:44:47.209 | `/dev/input/event16`：`KEY_LEFTALT` 按下，HID `0x700e2` |
| 18:44:47.218 | Activity：`KEYCODE_ALT_LEFT` DOWN，`deviceId=24`、`scan=56`、`source=0x101`、`meta=0x12`、`flags=0x08` |
| 18:44:47.258 | 第一版诊断包调用 `releasePointerCapture()`，当时游戏 `cursor=-1` |
| 18:44:47.261 | 系统 `events`：游戏窗口 `input_cancel`，`reason=device was reset` |
| 18:44:47.263 | Activity：同设备的 `ACTION_UP`，`meta=0x12`、`flags=0x28`，即 `FROM_SYSTEM` 加 `CANCELED` |
| 18:44:47.308 | 诊断版清掉了 Alt hold，调用 `requestPointerCapture()` |
| 18:44:49.986 | `/dev/input/event16`：物理 `KEY_LEFTALT` 松开 |

同轮另外三次有线按键也出现早到的取消 `UP`。第一版诊断包只记录改变 hold 状态的 `UP`，所以未记录真实 `UP` **不能**证明 Android 丢了它。这条时序也只说明第一版诊断包为何重捕获，不证明未加 hold 的发布版是谁先触发了释放。

## 同场景 A/B（现有诊断包）

从大世界、捕获开启开始。RS 8 此轮经蓝牙连接，`event12`（键盘）和 `event13`（鼠标）同属 Android 逻辑设备 26，捕获时同时含 `KEYBOARD` 与 `MOUSE_RELATIVE`；联想 `event7` 对应独立的 `KEYBOARD` 设备 8。evdev 单调时钟用于算物理按住时长，表内 Activity/系统时刻使用平板的 logcat 时钟。

| 键盘 | 物理按住 | Activity 与捕获 |
| --- | --- | --- |
| 蓝牙 RS 8 | 约 2.886 s | `22:24:54.958` DOWN（`source=0x301`）；`.994` 释放捕获；`.995` 系统记 `device was reset`；`.999` 取消 UP（`flags=0x28`）；`22:24:55.043` 重抓请求，离应用侧 DOWN 仅 85 ms |
| 联想 | 约 2.981 s | `22:25:01.559` DOWN（`source=0x101`）；`.597` 释放捕获；`22:25:04.533` 正常 UP（`flags=0x08`）；`.562` 才请求重抓 |

采样的 `dumpsys input` 没有显示可用于归因的 Alt 分发条目，连有 Activity 正常 UP 的联想样本也一样。未看到 `InputReader` 丢弃左 Alt UP 的记录；仍不能从旧包的日志断定 RS 8 普通 UP 到没到 Activity。

## Android 15 的匹配路径

- `dumpsys input` 把 RS 8 的鼠标与键盘节点合并到逻辑设备 24；联想键盘是单独的逻辑设备。
- AOSP `android-15.0.0_r36` 的 [`CursorInputMapper::reconfigure`](https://android.googlesource.com/platform/frameworks/native/+/refs/tags/android-15.0.0_r36/services/inputflinger/reader/mapper/CursorInputMapper.cpp#138) 切换 Pointer Capture 时为该逻辑设备发 `NotifyDeviceResetArgs`。[`InputDispatcher::dispatchDeviceResetLocked`](https://android.googlesource.com/platform/frameworks/native/+/refs/tags/android-15.0.0_r36/services/inputflinger/dispatcher/InputDispatcher.cpp#1695) 按设备取消事件；[`InputState::synthesizeCancelationEvents`](https://android.googlesource.com/platform/frameworks/native/+/refs/tags/android-15.0.0_r36/services/inputflinger/dispatcher/InputState.cpp#412) 给仍按住的键合成带 `CANCELED` 的 `UP`，保留原 `downTime`、设备 ID 和 meta。
- 系统取消记录与 Java 时间相差 2 ms，支持这是同逻辑设备的取消，不是键盘的物理松手。AOSP 的这条指针重配置路径不会清除 `KeyboardInputMapper` 的按下记录；`InputState::trackKey` 也明确允许没有配对 DOWN 的 `UP` 继续分发。同一窗口仍有焦点时，预计真实 `UP` 会到达；联想固件上的应用侧实测仍待补齐。

## 二版候选与验收

候选只对左 Alt 跟踪设备和 `downTime`。仅在模块刚主动释放捕获、同一设备具有鼠标/触控板能力、且 `UP` 带取消标记时，不用此事件结束 hold。250 ms 窗口只用于归因取消事件，不会按计时器结束 hold；重复的释放请求不会移动该窗口或重新接纳取消。正常松开、失焦、设备拔出以及关闭模块或自动捕获都会结束对应状态。左右 Alt 都在 Activity 入口记录，只有左 Alt 参与模块的捕获判断；所有 Alt 事件仍原样交给游戏。无需读取 evdev 或增加 root 权限。

后续实机验收仍从大世界、`cursor=-1`、`Pointer Capture: Enabled` 开始。必要时对齐 evdev 和 Activity；若只有 evdev `UP`，检查系统 `InputReader` 是否打印 `Dropping key up ... keyCode=57, scanCode=56`。

### 候选实机结果

已获授权覆盖安装候选包并重启国服一次。新进程记录到：

- 蓝牙 RS 8 左 Alt：同一 `downTime` 先收到 `flags=0x28`、`captureCancel=true`，保持 `leftAltHeld=true`；evdev 按住约 5.820 秒后，同一松手时刻收到普通 `UP`（`flags=0x08`），34 毫秒后才请求重抓。
- 联想左 Alt：没有早到的取消，正常松手后才重抓。两把键盘的右 Alt 均收到普通 DOWN/UP，`tracking=false`，捕获序号不变。
- 菜单：左 Alt 松开后，`cursor=1000` 时仍不捕获；回到 `cursor=-1` 才请求捕获。

用户确认不再提前重抓，但 RS 8 持键移动鼠标仍转视角；联想不转。蓝牙 RS 8 的 `cursor` 在该 hold 内仍为 `-1`，而联想切到了 `1000`。二版虽保留了模块的 hold，却仍把合成的取消 `UP` 传给游戏。`mouseHook` 在未捕获时只短暂屏蔽切换瞬间的轴值，之后仍保留原生鼠标轴。因此最直接的待证假设是：游戏先于物理松手退出了自己的 Alt 光标状态。

## 游戏侧补充候选

通过现有 Activity `dispatchKeyEvent` hook 暂扣匹配的合成左 Alt `UP`，不拦截鼠标事件，也不改 native profile。正常 DOWN/UP 原样分发，普通 `UP` 到达时丢弃缓存；若因失焦、设备移除、关闭捕获或停止控制器而放弃 hold，则先清状态，再向同一 Activity 补发保存的取消 `UP`。右 Alt 与其他取消事件不变。

真机需比较 RS 8 按住时 `cursor` 是否像联想一样离开 `-1`，确认鼠标能移动光标而不转视角、真实 UP 后可恢复，且持键失焦和 USB/蓝牙切换不会卡住。二版的日志只证明 Android 不会提前重抓，不能代替这组游戏侧验收。

补充候选已获授权安装，设备 APK 哈希与构建产物一致。蓝牙 RS 8 的物理按住约 2.744 秒：`22:42:15.052` 的取消 UP 被暂扣，`.200` 日志显示 `cursor=1000` 且捕获关闭；真实 UP 到达 `22:42:17.767`，`.780` 恢复到 `cursor=-1` 并请求重抓。联想同组也进入 `cursor=1000`，普通松手后恢复。用户随后确认画面表现正常。

本地 `LeftAltHoldTest` 和 Activity 模拟回归通过，覆盖真实松手、失焦、拔键盘、关闭捕获、右 Alt 和菜单。前一候选的两把键盘右 Alt 已真机对照；最终候选的 USB、有持键状态的失焦尚未在平板复测。
