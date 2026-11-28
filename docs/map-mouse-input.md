# 地图鼠标拖动及空白处标记

## 证据与定位

用户提供 `com.miHoYo.Yuanshen.cs` SDK，报告鼠标和触控板均能选择锚点，鼠标可以滚轮缩放，但无法拖动地图，也不能在空白处打开标记面板。

SDK 给出了 `MihoyoStandaloneInputModule.ProcessDrag`、`MonoExUITouch`、`EasyTouch.UpdateTouches`、`EasyTouchInput.GetMouseTouch` 的完整签名与 RVA。与当前游戏库静态指令及运行时对象核对后，地图页面为 `InLevelMapPage`，EasyTouch 的 Swipe、SimpleTap、TouchStart 等事件实际订阅到 `MonoExUITouch`。锚点按钮与这些地图背景手势属于不同输入链。

先排查了 UI 拖动对 Unity 光标锁定的检查：此 Android 屏幕管理器的 Cursor.lockState getter 虚表项指向返回 0 的实现，排除“Unity 光标锁定仍为 Locked”的假设。

Android 的 `EasyTouch.Update` 直接读取真实触摸点数，并以 `realTouch=true` 调用 `UpdateTouches`，不会自然使用库中仍存在的 `GetMouseTouch`。因此鼠标能操作 UI 按钮，却没有送入地图的背景手势回调。

| 入口 | 当前 ARM64 RVA | 用途 |
| --- | --- | --- |
| EasyTouch.UpdateTouches | `0x97dad60` | 唯一新增 inline hook |
| EasyTouchInput.GetMouseTouch | `0x915ccfc` | 由游戏原 UpdateTouches 自行调用，生成原生 Finger/触屏手势 |
| Input.GetMouseButton | `0x4a92efc` | 原生左键持续状态，只调用 |
| Input.GetMouseButtonDown | `0x4a92f3c` | 原生按下边沿，只调用 |
| Input.GetMouseButtonUp | `0x4a92f70` | 原生释放边沿，只调用 |
| MonoExUITouch Swipe / SimpleTap | `0xbba304c` / `0xbba3ccc` | 地图原生手势订阅，未 hook 或重写 |

## 0.1.27 实现边界

仅在模块已应用 PC 模式、游戏有焦点、菜单光标状态、顶层为地图、对象为当前 InputManager 的 EasyTouch，且没有真实触摸点或近期触屏事件时转换左键手势。必须在地图内收到新的左键按下才开始会话，不将进入地图前已经按住的攻击键当作地图拖动。保留释放帧，让原生手势系统产生结束或单击事件；离开地图或失焦时不把会话延续到其他界面。

转换时调用原 `UpdateTouches(self, false, 1)`，让它使用自己的鼠标手势转换。`enableRemote` 会再次强制进入真实触摸分支，因此仅在这一原调用期间暂时置 0，返回后恢复原值。没有修改地图坐标、点击/拖动阈值或地图回调，也不自行保存标记。按钮命中、UI 遮挡与手势验证仍由游戏处理。

独立指纹组验证上述入口；不匹配或 hook 失败时透传。诊断 `mapMouseState=[安装状态,地图采样帧,转换帧,左键Down帧,左键Up帧,真实触屏帧]`；安装成功为 1，代码不匹配为 -1，hook 失败为 -2。

## 验证

- `tests/map_mouse_test.cpp` 已在 ARM64 设备通过：地图内按下/持续/释放、进入地图前已按住、真实触屏优先、临时字段恢复，以及非地图/世界镜头/失焦/模块关闭/非 PC 模式透传。
- 0.1.27 APK 构建及 v2/v3 签名校验通过，已覆盖安装、恢复触控板辅助服务并重启游戏。
- 用户实测鼠标/触控板拖动、单击空白处弹出标记面板、锚点点击和滚轮缩放后回复“正常”。未要求用户保存测试标记，验证后没有继续操作地图。

验证限于当前游戏版本的大世界地图；未扩展到其他活动地图页面。真实触屏优先已验证代码分支，本轮未单独要求用户做触屏手势回归。

## 角色详情页的鼠标拖动

在同一 Build ID 的 dump 与 ARM64 库中，角色详情页上下文为 `LDALOPOAFFN`，持有 `MonoCharacterPage`，其角色、圣遗物模型通过 `MonoUIModelSetup` 处理 `MonoEasyTouchEventHandlerBase` 订阅的手势。Android 的 `EasyTouch.Update` 默认只送入真实触摸，原修复又只允许顶层地图转换，所以角色页的鼠标拖动没有进入这条链路。

原版复用地图的转换入口，单独识别角色详情页上下文。`mapMouseState` 仍只统计地图。

## 共用菜单鼠标手势

角色详情（包括圣遗物）、地图，以及使用同类 EasyTouch 回调的预览和活动控件，共用同一套按下、持续、松开和退出状态。要求 PC 键鼠模式、有效顶层页面、正常菜单光标且没有捕获指针。除已知地图外，页面必须主动声明 `Normal` 光标；大世界主页面、仅继承光标状态的浮层、真实触屏和非 PC 模式不使用转换。

地图从左键按下开始送给原生识别器，保留空白处标记。角色页不再需要类名特判。没有启用点按的会话只记录按下坐标，移动超过 EasyTouch 的 `StationaryTolerance` 后才用原位置命中并开始拖动。切页、失焦或真实触屏接管时清理模拟手指；拖动专用入口不匹配时，不影响地图。

这覆盖共享 EasyTouch 且符合上述菜单条件的单指拖动，不替换 Unity 原有的鼠标事件，也不模拟多指手势。使用独立输入链路或没有声明菜单光标的玩法不在自动覆盖范围内。

## 通用点按：图鉴首页分类

用户确认图鉴首页的「旅行日志」等立体图标能拖动但不能单击。`MonoSceneUISetup.SetOnDragCodexSlot` 的无拖动释放分支会调用 `CAHMKPNFKOG`，再交给原生分类选择；前版除地图外没有转发静止按下和松开。

每次在符合条件的菜单新按左键时，以 EasyTouch 的 `GetFirstUIElement` 原生刷新命中。仅无 UI 命中，或命中对象及祖先没有 `IPointerDownHandler` / `IPointerClickHandler` 时，才沿用地图的完整手势，让游戏处理单击与命中。已有普通鼠标接收者、命中查询不完整或可选版本指纹不匹配时，保留原鼠标点击和只补拖动。无需在代码中增加图鉴页名；地图及其计数行为保持原样。

0.1.34 通用点按候选已在 Lenovo TB710FU 上覆盖安装并重启游戏，用户反馈图鉴点按正常。地图、拖动、按钮不重复转发和触屏接管由 ARM64 独立回归测试覆盖，未逐个实测所有菜单。
