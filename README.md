# android-overlay-ball

Android 全屏悬浮层最简实现：**不装 APK**，编译成一个原生可执行文件，用 `sh` 启动，直接在系统最上层自建 Surface 画一层透明浮层，屏幕中央渲染一个可拖动的小球。

内置一个后台音频播放入口（`app_process` + `MediaPlayer`），启动时循环播放示例音频。

> 预览图是 PC 上软件渲染的布局验证，实际在手机上只有小球，背景是全透明的。

![preview](docs/preview.png)

## 特性

- **无 APK、无编译**：`sh ball.sh` 一条命令，所有二进制/字体/音频以 base64 嵌在脚本里，运行时释放到 `/data/local/tmp/`。
- **系统级悬浮**：通过 `libgui` 的 `SurfaceComposerClient` 直接创建 Surface（root/shell 身份），不依赖 `SYSTEM_ALERT_WINDOW`，也不走无障碍。
- **触摸直读 `/dev/input`**：不抢焦点、不干扰其他 App；兼容 MT 协议 A/B、老式单点、多屏/折叠屏、热插拔。
- **按 Android 版本自适应**：读 `ro.build.version.sdk` 后切换读取节奏、上报协议、旋转兜底、`app_process` 入口；低于 API 24 启动时给出明确提示。
- **后台音频**：`app_process` 起一个独立进程跑 `MediaPlayer` + `Looper`，与悬浮球互不阻塞。

## 目录

```
.
├─ ball.sh                  # 成品：单文件脚本，含全部 payload
├─ src/
│  ├─ main.cpp              # Surface/EGL/ImGui 主循环
│  ├─ ui.cpp                # 小球绘制 + 触摸手势（长按 1.2s 退出）
│  ├─ touch.cpp/.h          # /dev/input 多设备读取、协议自适应、自愈
│  ├─ sysinfo.cpp/.h        # 版本/ABI/Magisk/SELinux 探测
│  ├─ scan.cpp shot.cpp     # 截图/取色的可选工具
├─ java/audio/Campanel.java # 音频入口（MediaPlayer + Looper）
├─ java/audio/classes.dex   # 编译产物
├─ audio/bgm.mp3            # 示例音频（18s，循环）
├─ modules/ANativeWindowCreator.h   # libgui Surface 创建
├─ includes/ATouchEvent.h
├─ third_party/imgui        # Dear ImGui
├─ tools/
│  ├─ make_ball.py          # 打包成 ball.sh
│  ├─ preview_sh.sh         # PC 上渲染预览图
└─ CMakeLists.txt
```

## 运行

```sh
# 手机上（已 root）
sh ball.sh            # 悬浮球 + 后台循环音频
sh ball.sh noaudio    # 只要悬浮球
```

小球可以按住拖动；**长按 1.2 秒**（出现绿色进度环）退出，中途松手即取消。

停止音频进程（悬浮球关闭后音频会继续，需要手动停）：

```sh
pkill -f campanel.Campanel
```

## 自己编译

需要 Android NDK（r27+）与 CMake、ninja。

```sh
NDK=$HOME/Android/Sdk/ndk/29.0.14206865
cmake -B build/arm64-v8a -GNinja \
  -DCMAKE_TOOLCHAIN_FILE=$NDK/build/cmake/android.toolchain.cmake \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24 -DCMAKE_BUILD_TYPE=Release
ninja -C build/arm64-v8a

# armeabi-v7a 同理换 -DANDROID_ABI
```

重新打包脚本（会把上面两个产物、字体、dex、mp3 一起嵌进去）：

```sh
python3 tools/make_ball.py
```

## 音频模块的实现方式

按下面五步走，和悬浮球完全解耦：

1. `java/audio/Campanel.java`：`Looper.prepare()` → `MediaPlayer` 设 `AudioAttributes`（USAGE_MEDIA / CONTENT_TYPE_MUSIC）→ `setDataSource(路径)` → `prepareAsync()`（回调依赖消息循环）→ `start()` → `Looper.loop()` 挂住线程。
2. 编译成 dex：
   ```sh
   java -jar ecj.jar -source 8 -target 8 -bootclasspath $ANDROID_JAR -d out java/audio/Campanel.java
   d8 --release --min-api 24 --lib $ANDROID_JAR --output dex out/campanel/Campanel.class
   ```
   `d8` 产出的是压缩包，需要把里面的 `classes.dex` 取出来（本仓库 `java/audio/classes.dex` 就是解出来的 raw dex）。
3. `tools/make_ball.py` 把 dex 和 mp3 各自 base64 后写进 `ball.sh`（标签 `B64_DEX` / `B64_MP3`）。
4. 运行时解到 `/data/local/tmp/campanel/`：`classes.dex` + `bgm.mp3`。
5. 后台启动，不阻塞主程序：
   ```sh
   setsid app_process -Djava.class.path=/data/local/tmp/campanel/classes.dex \
       /system/bin campanel.Campanel /data/local/tmp/campanel/bgm.mp3 loop &
   ```

`setsid` 是为了让音频进程脱离 sh 的会话：主程序 `exec` 掉之后它仍然存活；要停就按类名 `pkill -f campanel.Campanel`。

## 版本适配

| 检测 | 依据 | 行为 |
|---|---|---|
| 读取节奏 | SDK ≥ 31 / 23–30 / ≤ 22 | 8 轮 64 事件 / 4 轮 64 / 2 轮 32 |
| 上报协议 | 有 MT 且 SDK ≥ 26 | 协议 B；否则 A/B 自适应；无 MT 走单点 |
| 设备识别 | SDK ≥ 29 | 无 `INPUT_PROP_DIRECT` 且名字不像触屏则降权 |
| 屏幕旋转 | SDK ≤ 27 且 theta 为 0 | 用 `ro.sf.hwrotation` 兜底 |
| 引擎入口 | SDK ≥ 21 | `app_process64` / `app_process32`，回退 `app_process` |

## 限制

- **必须 root 或 adb shell 身份**。读 `/dev/input`、创建全屏 Surface 都需要（`input` 组 + `graphics` 权限），普通 App 权限做不到。
- 二进制编译基线 **API 24（Android 7.0）**，更低版本 `SurfaceComposerClient` 私有符号不匹配，会黑屏。
- 音频默认循环；要播一次把 `campanel.Campanel` 第二个参数从 `loop` 换成别的值即可。

## 许可

- 本仓库代码：MIT。
- `third_party/imgui`：Dear ImGui，MIT。
- `dist/assets/font_sc.ttf`：思源黑体（Noto Sans CJK）子集，SIL Open Font License 1.1。
- `modules/ANativeWindowCreator.h`：改造自 [Bzi-Han/AndroidSurfaceImgui](https://github.com/Bzi-Han/AndroidSurfaceImgui)，遵循其原许可。
