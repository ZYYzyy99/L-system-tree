### 〇、实施状态（2026-12-14）

- **已完成**：四季太阳色规范化（L1）、曝光统一（L3）、半球环境光（L4）、旋转 Poisson 软阴影（L5）、叶片视角透射/透射色/蜡质高光（L7–L9）、太阳盘/暖光晕/云层 Alpha（L2、L11–L13）、光照验收截图与文档（L16–L17）。
- **暂缓**：L6（单独地面补光，已由 `groundAmbient` 覆盖）、L10（逐叶法线/厚度随机）。
- **樱花**：保持独立，本轮未改 `sakura.frag` / `Sakura`。
- **验收入口**：`.\Release\LSystemTree.exe --capture-lighting Demo\lighting\after`；对比 `python tools\lighting_compare.py Demo\lighting\before Demo\lighting\after Demo\lighting\compare`。完整说明见 [README_REALISM.md 3.10 节](README_REALISM.md#310-光照升级新增2026-12)。
- **实际落地**：太阳色/强度沿用下表；`kExposure=0.62`、`kSkyExposure=0.85`；PCF 16 tap、约 6 texel；叶片透射 0.45/上限 0.75；日轮角半径 0.65°；云层由 `ProcTex` 写入 Alpha、`skybox.frag` 合成受光/背光色。
- **2026-12-14 补充**：草地改为“烘焙接触阴影”方案（`Grass.cpp` 256² 每丛软斑 + `mesh.frag`/`grass.frag` 两次采样），避免把 5800+ 片草重绘进 4096 shadow map；地面强度 0.50、草叶根部 0.35，解决稀疏树状态下草没有接地暗部的问题。

---

### 一、四季太阳光色调设计方案（以原版效果为基准）

在 [WindowsApp.cpp](file:///C:/Users/23587/Desktop/L-system-tree/Code/src/WindowsApp.cpp#L442) 中，最终传给着色器的太阳光是 `uLightColor = look.sunColor * look.sunIntensity`。
建议把 `sunColor` 规范为最大分量为 `1.0` 的**纯色相比例**，亮度统一由 `sunIntensity` 控制；以你认可的原版秋季乘积 `1.40 * (1.12, 0.86, 0.64) ≈ (1.57, 1.20, 0.90)` 作为“最暖标杆”，调整后四季对比如下：

| 季节 | 原版 `sunColor` × `sunIntensity` | 建议 `sunColor` × `sunIntensity` | 乘积对比 & 视觉意图 |
| :--- | :--- | :--- | :--- |
| **春** | `(1.00, 0.96, 0.88)` × `1.35` | **`(1.00, 0.93, 0.80)` × `1.38`** | 降低 B 通道、微降 G，从“偏白”转为柔和的早春暖金，比秋天更清亮 |
| **夏** | `(1.00, 0.98, 0.92)` × `1.55` | **`(1.00, 0.95, 0.84)` × `1.52`** | 去掉正午刺眼的冷白感，让树冠和草地受光面更柔和温暖，同时保留高亮度与鲜绿感 |
| **秋** | `(1.12, 0.86, 0.64)` × `1.40` | **`(1.00, 0.77, 0.57)` × `1.57`** | 与原版最终光色 `(1.57, 1.21, 0.89)` **完全等价**，仅把 >1 的分量归入 `sunIntensity` |
| **冬** | `(0.88, 0.92, 1.00)` × `1.10` | **`(1.00, 0.88, 0.72)` × `1.22`** | 纠正原版偏冷的问题：比春夏更暖，但比秋克制一点红橙感以防白雪发橘；配合冷蓝环境光形成“暖阳 + 冷雪影” |

*(注：后续加上 L4 半球环境光时，再让 `skyAmbient` 保持冷蓝、冬季 `groundAmbient` 保持冷亮灰白，就能把“暖受光面 + 冷阴影面”的层次拉开。)*

---

### 二、樱花树与云层遮罩确认

1. **樱花树（`sakura`）独立不处理**：
   核对过 [WindowsApp.cpp](file:///C:/Users/23587/Desktop/L-system-tree/Code/src/WindowsApp.cpp#L515) 和 [第 792 行](file:///C:/Users/23587/Desktop/L-system-tree/Code/src/WindowsApp.cpp#L792)，樱花树的阴影 pass 和主绘制都受 `if (params_.sakura)` 控制，不勾选就不会执行。后续修改 `applyLighting` 时，只要保留对 `uAmbient` 的兼容赋值（不删掉 `sakura.frag` 依赖的 uniform），就不会影响樱花模块，可以放心将其独立出去、本轮不动。
2. **云层遮罩**：
   方向一致，后续实施天空部分时会将 `ProcTex::sky()` 与 `Skybox::create()` 改为 `GL_RGBA8`，把云层权重存入 Alpha 通道，在 `skybox.frag` 中区分天空与云层。

---

### 三、手动调参位置、编译与运行指南

如果你要自己反复微调**太阳光颜色**和**天空本身的颜色**，它们的位置和生效方式如下：

#### 1. 太阳光颜色（三元组）在哪里改？
* **文件**：[Code/src/Season.cpp](file:///C:/Users/23587/Desktop/L-system-tree/Code/src/Season.cpp#L5-L54) 的 `seasonLook(int index)` 函数。
* **对应字段**：
  * `case 0`（春）、`case 1`（夏）、`case 2`（秋）、`default`（冬）下的 `l.sunColor`（RGB 三元组）和 `l.sunIntensity`（强度）。
  * 同一个函数里还有 `l.skyTint`（四季对天空盒的整体染色）、`l.ambient`（环境光）、`l.fogColor`（远景雾色与背景清屏色）。
* **是否需要编译**：**需要重新编译**（修改了 `.cpp` 文件）。

#### 2. 天空本身的颜色在哪里改？
天空最终颜色由“程序化生成底图（C++）” + “四季染色（C++）” + “后处理微调（Shader）”三处共同决定：
* **天空基础渐变与云色**（需要重新编译）：
  * [Code/src/ProcTex.cpp](file:///C:/Users/23587/Desktop/L-system-tree/Code/src/ProcTex.cpp#L227-L285) 的 `proc::sky()` 函数：
    * 第 232 行 `zenith[3]`：天顶深蓝 `{0.10f, 0.28f, 0.62f}`
    * 第 233 行 `horizon[3]`：地平线色 `{0.86f, 0.90f, 0.94f}`
    * 第 234 行 `below[3]`：地平线以下颜色 `{0.30f, 0.36f, 0.30f}`
    * 第 267 行地平线薄雾混合目标色 `0.98f`、第 278 行云层颜色 `cloudShade[3]`
* **天空四季染色**（需要重新编译）：
  * [Code/src/Season.cpp](file:///C:/Users/23587/Desktop/L-system-tree/Code/src/Season.cpp#L12) 中四季的 `l.skyTint`。
* **天空最终输出亮度与蓝度微调**（**无需编译 C++**）：
  * [Code/shaders/skybox.frag](file:///C:/Users/23587/Desktop/L-system-tree/Code/shaders/skybox.frag#L16-L20) 中的 `color * 0.85f`（整体亮度）和 `vec3(1.0, 1.0, 1.06)`（末尾抬蓝）。
  * **免编译技巧**：程序运行时读取的是 `Release/shaders/` 下的着色器（不是 `Code/shaders/`）。如果你**只改了 `.frag`/`.vert`**，直接把改好的文件同步复制到 `Release/shaders/` 对应文件，然后重启 `Release/LSystemTree.exe` 就能立刻看到效果，不用等编译。（注意保留 `Code/shaders/` 为最新，否则下次编译 CMake 会用 `Code/shaders/` 覆盖 `Release/shaders/`。）

#### 3. 修改 `.cpp` 后如何编译与运行
在项目根目录 `c:\Users\23587\Desktop\L-system-tree` 下打开 PowerShell：

1. **首次配置（如果之前没生成过 `build` 目录）**：
   ```powershell
   cmake --preset vs2022-x64
   ```
   *(如果是 VS2019，把 `vs2022` 换成 `vs2019`，下同。)*

2. **每次改完 `.cpp` 后增量编译**（编译时 CMake 会自动把 `Code/shaders` 拷贝到 `Release/shaders`）：
   ```powershell
   cmake --build --preset vs2022-release --parallel
   ```

3. **运行程序**：
   ```powershell
   .\Release\LSystemTree.exe
   ```
