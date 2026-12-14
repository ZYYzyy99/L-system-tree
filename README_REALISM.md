# 真实感升级 · README（代码与框架总览）

> 分支 `feature/realistic-texture`：在原有 L-system 分形树基础上，实施**四条写实化改造**，
> 并保持代码命名清晰、中文注释完整。本文档说明「改了什么」和「整个框架怎么运转」，
> 新同学打开仓库先看这一篇即可上手。

---

## 0. 一句话速览

| 层次 | 做什么 | 主要文件 |
| --- | --- | --- |
| 参数 | 树形随机参数（阶段开关、枝角、叶大小…） | `Code/include/LSystem.h` |
| 文法 | L-system 展开 + 海龟解释出骨架 | `Code/src/LSystem.cpp` |
| 网格 | 枝干/叶片三角网格生成 | `Code/src/Tree.cpp`, `Code/src/TreeGeometry.cpp` |
| 贴图 | 全部程序化生成（含法线贴图） | `Code/src/ProcTex.cpp`, `Code/include/ProcTex.h` |
| 着色 | 光照 / 阴影 / 法线 / 色调映射 | `Code/shaders/*.frag` |
| 风 | GPU 顶点风场（枝干摇摆 + 每片叶子独立摇晃，滑块控制风速） | `Code/shaders/*.vert`, `WindowsApp.cpp` |
| 落叶 | CPU 粒子物理（量随风速，重力+阻力+风场，billboard 渲染） | `Code/include/FallingLeaves.h`, `Code/src/FallingLeaves.cpp` |
| 土壤 | 树根附近的裸土圈（GPU 着色，滑块控制半径/过渡） | `Code/shaders/mesh.frag` |
| 组装 | 窗口、帧循环、四季、绘制调度 | `Code/src/WindowsApp.cpp`, `Code/include/WindowsApp.h` |

本次四条改造分别落在 **着色**（① tone mapping）、**贴图**（② 写实纹理）、
**着色+贴图**（③ 叶片 SSS/抖动）、**网格**（④ 曲面细分）。见第 1~4 节。
此后又新增 **风效果**（⑤ GPU 顶点风场，见 3.6 节）、**落叶效果**（⑥ 随风量物理飘落，见 3.7 节）
与 **树根土壤圈**（⑦ 树根附近呈现裸土，见 3.8 节）。

---

## 1. 代码框架总览（一帧是怎么画出来的）

`WindowsApp::run()` 每帧调用 `render()`，流程如下：

```
LSystemParams ──► LSystem::buildRules / expand / interpret ──► Skeleton（branches + leaves）
                                                                  │
     Tree::rebuild ──┬─ buildTrunk ──┬─ TreeGeometry::buildBranchGeometry   (refined：Hermite 曲线网格)
                     │               └─ 基础圆柱 + 关节补球                     （对比版本用）
                     └─ buildLeaves ─┬─ 十字四边形 或 TreeGeometry::buildCurvedLeafGeometry
                                     └─ 实例属性：pos3 + normal3 + tangent3 + size + rot + cut
                                                                  │
  指定帧 render()：[1] shadowPass 渲深度图 ─► [2] 天空盒 ─► [3] 地面+树干(meshShader) ─► [4] 叶子(leafShader)
                                       │
                       输出管线：uExposure ─► ACES 色调映射 ─► gamma(1/2.2) ─► 屏幕
```

**贴图单元分配**（同一帧内固定约定）：

| 单元 | 内容 |
| --- | --- |
| 0 / 1 | 季节 A / B 的颜色贴图（树木、地面、叶子共用约定，用 `uBlend` 交叉淡入） |
| 2 | Shadow Map 深度贴图（`uShadowMap`） |
| 3 / 4 | 树皮法线贴图 A / B（仅树干段启用，`uUseNormalMap=1`；地面为 0） |

**四季过渡**：`Season::indexA/indexB/blend` 给出两个相邻季节索引与混合系数，
树干/树叶颜色贴图和法线贴图都按 `uBlend` 混合，实现春→夏→秋→冬平滑切换。

---

## 2. 四条写实化改造详解

### ① 色彩分级：ACES 色调映射 + gamma 校正（第 1 步）

- **为什么**：直出线性光照在天空/高光处会「死白」，暗部层次也被压没。
- **改了哪**：`Code/shaders/mesh.frag`、`leaf.frag`、`skybox.frag`。
- **关键实现**：

```glsl
vec3 tonemapACES(vec3 x) {                 // 电影级色调映射，压高光、提暗部
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}
// 主函数末尾：
color *= uExposure;          // 曝光（可整体提亮/压暗）
color = tonemapACES(color);  // ACES
color = pow(color, vec3(1.0 / 2.2));   // gamma 校正
```

### ② 写实程序纹理三件套（第 2 步）

全部在 `Code/src/ProcTex.cpp`，纯代码生成、无素材文件、四边无缝。

**树皮 + 法线贴图**（最重要）：

- 抽出公共高度场 `proc::barkHeight(u, v, seed)`：竖向裂缝（fbm）+ V 形沟槽 + 细颗粒，
  颜色贴图 `bark()` 与法线贴图 `barkNormal()` **共用同一高度场**，凹凸和明暗天然一致。
- `bark()` 新增：皮孔（高频噪声里的深色小斑点）、竖向浅条纹，四季四套深浅色。
- `barkNormal()`：数值微分求坡度 → 切线空间法线（R=沿切向、G=沿副法向、B=向上），
  在 `mesh.frag` 用屏幕空间导数重建 TBN 后采样，让树皮沟壑有真实立体感。
- 绑定：`WindowsApp::render()` 树干段把 `barkNormalTex_[iA]/[iB]` 绑到单元 3/4，
  地面段关掉（`uUseNormalMap=0`）。

**叶片**：`leaf()` 在原有五裂掌状叶 + 叶脉基础上，加了「叶基深、叶尖亮」的渐变，
厚薄不均更像真叶。

**天空**：`sky()` 重写为 天顶深蓝 → 地平线薄雾暖白 的大气渐变；双层云（大团云+碎云，
越近地平线越淡）；太阳换成「极亮日轮 + 两级暖色光晕」；云会被阳光烘暖。

### ③ 叶片次表面散射 + 叶色抖动（第 3 步）

- **改了哪**：`Code/shaders/leaf.frag` + `WindowsApp::render()` 叶子段。
- **次表面散射（SSS）**：光从叶片背后射入时，整片叶子透光发亮——

```glsl
if (!gl_FrontFacing) N = -N;                    // 背面翻转法线
float wrapped   = clamp((ndl + 0.30) / 1.30, 0.0, 1.0);  // wrap 漫反射
float backlit   = clamp(-ndl, 0.0, 1.0);
float trans     = uTransmission * pow(backlit, 1.6);      // 背光透射
color = ambient + albedo*uLightColor*wrapped*shadow
                + albedo*uLightColor*trans*shadow;        // + 透射项
```

- **叶色抖动**：每片叶子带上随机阈值 `vThreshold`，用它做哈希种子得到 ±色相偏移，
  同一棵树上深浅不一的叶片，打破「全树一个颜色」的塑料感。

```glsl
float j = fract(vThreshold * 127.1 + 0.5) * 2.0 - 1.0;    // [-1,1]
vec3 jitterTint = vec3(1.0 + 0.25*j, 1.0 - 0.12*j, 1.0 - 0.18*j);
albedo *= mix(vec3(1.0), jitterTint, uColorJitter);
```

### ④ 枝干曲线化 + 更多分段（第 4 步）

- **改了哪**：`Code/src/TreeGeometry.cpp`（`buildBranchGeometry`）、`Code/src/Tree.cpp`。
- **更多侧面**：靠近主干的圆柱侧面数 20/12/10/8 → **24/16/12/10**，表面更平滑。
- **弯曲自适应分段**：段数 `spans = clamp(ceil((5或3) × (1 + 弯曲角×2)), 3, 10)`，
  弯得越狠切得越细，Hermite 曲线越圆润。
- **表皮起伏**：沿主链累计长度 `chainAlong` 做连续相位，`radius ×= 1 + 振幅×(sin+sin)`，
  枝干表面有自然不平整，接头处相位连续不裂开；振幅随位置缓慢变化，每枝略不同。

---

## 3. 新参数速查（想微调改哪里）

| 参数 | 作用 | 位置 |
| --- | --- | --- |
| `uExposure = 0.62` | 全局曝光（越大越亮，ACES 前乘上） | `WindowsApp::applyLighting()` |
| `trunkThickness = 1.0` | 树干粗细全局倍率（0.5~2.0，拖动即时重建） | `LSystem.h` 默认 + `DebugUI.cpp` 滑块 |
| 饱和度恢复 1.20 | ACES 压平色彩后向原色度拉回 | `mesh.frag`/`leaf.frag` 末尾 |
| 天空曝光 0.85 + 蓝增益 `*1.06` | 天空单独曝光+gamma（不走 ACES，保住蓝天） | `skybox.frag` 内常量 |
| `uTransmission = 0.45` | 叶片透光强度（SSS 强弱） | `WindowsApp::render()` 叶子段 |
| `uColorJitter = 0.35` | 单叶色相抖动幅度（0=同色） | 同上 |
| `strength = 2.2` | 树皮法线凹凸强度 | `ProcTex.cpp::barkNormal()` |
| `bake 尺寸 512` | 树皮/法线贴图分辨率 | `WindowsApp::init()` |
| `kSpawnRate = 2.5` | 每秒落叶数 = kSpawnRate × 风速（量随风速增大） | `FallingLeaves.cpp` 常量 |
| `soilRadius = 2.0` | 树根土壤圈半径（米，0 = 关闭） | `WindowsApp.h` 默认 + `DebugUI.cpp` Ground 面板 |
| `soilFeather = 0.12` | 土壤圈边缘软过渡宽度（0~1，默认窄边） | 同上 |

---

## 3.5 树干粗细（新增滑块）

- 面板 Tree shape → **Trunk thickness** 滑块（0.5x~2.0x）：全局半径倍率，拖动后整棵树即时重建。
- 原理：`LSystem.cpp::interpret()` 计算初始半径（baseRadius）时乘上 `trunkThickness`，所有枝条半径都源于它，粗细自然等比传递。
- 效果对比（v4 树根特写，[1.0x](Demo/realism-snapshots/trunk-1.0x.png) vs [1.6x](Demo/realism-snapshots/trunk-1.6x.png)）：

## 3.6 风效果（新增）

- 面板 Wind → **Wind speed** 滑块（0~12 m/s）：**0 = 无风**；数值越大，**树枝摇摆**和**叶片抖动**
  幅度越大，拖动即时生效、不重建树。
- 原理：全部在 **GPU 顶点着色器** 完成（`mesh.vert` / `leaf.vert` / `depth.vert` / `depth_leaf.vert`
  四个文件同步维护，无 GLSL include 机制，改动需一致）：
  - 共享 `windDisplacement(pos)`：摆幅 = 风速 × 0.02 × `(高度/树高)^1.6`（树冠摆得大、根部锚定）；
    相位 = 位置哈希噪声 + 时间 → 相邻顶点连续，枝条整体弯曲而非碎抖；慢速正弦阵风对整体调幅。
  - 叶片：先按附着点（`aInstPos`）叠加同样的枝干位移（保持连枝），再叠加**逐叶独立摇晃**
    （`leaf.vert` / `depth_leaf.vert` 同步维护）：位置哈希派生 3 个逐叶随机种子 → **慢速阵风包络**
    （每片叶子强弱节奏互不相同）+ **中频叠频**（两个错相位正弦互相调制，忽大忽小的非周期扑动）
    + **快频湍流**（另一组相位的高频微颤）；运动分解为沿风主拍 + 横向乱流 + 垂直微颤，
    并**绕叶柄扭转**（叶片随风翻面，法线随之变化 → 明暗起伏）；风速 <2 用 `smoothstep`
    阻尼静息（微风只有轻颤），沿风振幅随风速**非线性**增大（`0.012·v + 0.0006·v²`）。
      - **树冠暴露度（内静外动）**：`exposure = max(径向通道, 高度通道)` —— 离树干轴越远、或越高
        （树冠外层，`uCrownRadius` = 叶位离轴最大距离，本树实测 3.00 世界单位）摇晃幅度越大：
        内部叶 0.25×、外层叶 1.0×（世界空间振幅 4 倍对比），内部受荫蔽更安静。
  - 阴影一致：两个 depth pass 用同一位移函数，阴影跟随树摆动；地面段 `uWindEnabled=0` 不受风。
- uniform：`uWindDir`（固定方向 ≈ normalize(1,0,0.35)）、`uWindSpeed`、`uTime`（每帧 `glfwGetTime()`）、`uTreeHeight`、`uCrownRadius`（树冠半径，`tree_.leafSites()` 每帧算最大离轴距离）。
- 可复现验证：`Release\LSystemTree.exe --capture-review Demo/realism-snapshots/wind-8 --wind 8`
  （capture 模式固定风时间 3.7s）；像素对比（wind-0 vs wind-8）：叶帧 1.7%~2.7% 像素明显变化、
  树根区 Δ=0，见 [wind 对比图](Demo/realism-snapshots/wind/v4-seed-1234-leaves-wind-compare.png)；
  定量脚本 `tools/wind_compare.py`。风一吹，树冠的叶子还会掉下来——见 3.7 节。
- 叶片独立摇晃验证（新旧同帧对比：`wind-8` 旧版 vs `flutter-8` 新版，枝干位移函数未变 → 差异即**纯叶片摇晃**）：
  v4 全树叶帧 **251 个独立变化区块、84% 为 <25px 的小块**（碎片化的叶级独立抖动，而非整簇同步摆动）；
  无风对照（`wind-0` vs `flutter-0`）**像素级零差异**（微风静息生效，未改变无风状态）；树根区 Δ=0 锚定不变。
  树冠暴露度验证（同帧对比加暴露度前后）：内部叶带绝对运动 3.55→3.32（荫蔽生效），外部叶带 0.077 保持不变（外层摇晃不减）。
  对比图：[满树叶片摇晃](Demo/realism-snapshots/flutter/v4-seed-1234-leaves-flutter-compare.png)、
  [树根特写](Demo/realism-snapshots/flutter/v4-root-detail-flutter-compare.png)、
  [2026 种子树](Demo/realism-snapshots/flutter/v2-seed-2026-leaves-flutter-compare.png)。

## 3.7 落叶效果（新增）

- 面板 **Wind → Wind speed** 大于 0 时，树冠开始飘落 **落叶**：**落量随风速增大**
  （每秒约 `kSpawnRate × 风速` 片，`kSpawnRate = 2.5`），风速 0 不生成；
  已落下的叶子会继续飘完再停，拖动滑块即时生效、不重建树。
- 物理：CPU 粒子系统（`Code/src/FallingLeaves.cpp`，最多 800 片活跃，开销可忽略），
  逐帧半隐式欧拉积分——
  - **重力 + 二次空气阻力**：`vy -= (g + k·vy·|vy|)·dt`，终端速度约 2.2 单位/s（真实落叶的缓慢下落，而非自由落体）；
  - **水平追风**：水平速度指数趋近 `windDir × windSpeed × 0.25 × gust`
    （`kWindDrift = 0.25`：叶面乱流使落叶水平漂移远小于风速、不会瞬间被吹走；gust 与 3.6 同一阵风公式，落叶与树枝受同一阵风）；
  - **飘摆翻滚**：绕下落轴缓慢翻滚 + 横向正弦摆动，逐叶随机相位/频率，姿态自然。
- 出生点 = **树冠真实叶片位置**（`Tree::leafSites()` 随机采样），所以看起来就是从树上掉下来的；
  落地（y≤0）后 0.5s 缩小淡出回收，不会堆在地表。
- **大小与树冠叶子一致**：出生时直接取该叶位在树上的真实尺寸（约 0.15~0.34 单位，
  随「叶大小」参数联动），不做放大——透视投影下**视角越近落叶越大**、拉远变小，与树上叶子同步变化；
- 渲染：复用 `leafShader` 的实例布局（`leaf.vert` 挂 `uFalling=1` 走 **billboard** 分支，
  落叶始终面向相机并随相机转身），季节着色与树冠一致——秋天掉的就是秋色叶。
  树冠叶密度裁剪对落叶不生效（`uLeafDensity` 置 1），保证一直可见。
- 已知取舍：落叶不参与 shadow pass（不投阴影，接受树影）；冬天 `leafDensity=0`
  树冠无叶时落叶仍会飘落（视觉上仍合理：冬风吹落最后一批）。
- 可复现验证：`Release\LSystemTree.exe --capture-review Demo/realism-snapshots/fall-8 --wind 8`
  （capture 固定模拟时钟 + 同风速同种子，可复现同一串落叶）；对比图见
  [树根特写落叶对比](Demo/realism-snapshots/fall/v4-root-detail-fall-compare.png) 与
  [满树落叶对比](Demo/realism-snapshots/fall/v4-seed-1234-leaves-fall-compare.png)。

## 3.8 树根土壤圈（新增）

- 面板 Ground → **Soil radius / Soil feather** 两个滑块：
  树根附近的地面呈现一片**干净裸土**（带深棕/浅棕色块，模仿真实土壤），
  中心全土、外缘窄边向草地软过渡；拖动即时生效、不重建树（全部在 GPU 片元着色器完成）。
- 原理（`Code/shaders/mesh.frag`）：
  - 树根画在原点（`uTreePos=(0,0,0)`），以它为圆心按距离平滑掏土：
    `soilMask = 1 - smoothstep(radius·(1-feather), radius, |xz-树根|)`——
    `soilRadius` 定圆大小、`soilFeather` 定边缘过渡宽度；
  - **花纹修复（本版本）**：早期版本在圈内叠加了两层「质感」——1m 尺度的 ±5% 土色调制，
    以及 `appliedNormal()` 里用 3 层低频世界噪声（频率 3.0/7.5/13.0）×`uSoilBump` 做屏幕空间导数法线。
    屏幕空间导数对低频高度场只按 2×2 像素取常值，会形成**棱角分明的灰/橄榄色斑块与灰色条带**
    （与用户截图里的「浅灰色斑块」一致）。现在：**移除地面屏幕空间浮雕**（`appliedNormal()` 只服务树皮法线贴图）、
    土色改为**均匀棕**只留 ~3cm 尺度 ±1.5% 颗粒（`vnoise(wp*34)`，是土质感的微噪点、不成片），
    默认 `soilFeather` 0.35→**0.12**（边缘过渡缩到约 0.24m 窄带，避免大范围把草地绿混进土面），
    并对土壤圈内**关掉镜面高光**（`spec *= 1-soilMask`：土不反光，不出现浅灰亮斑）。
  - **深浅色块（模仿真实土壤）**：在干净的棕底上叠加 ~0.3~0.4m 尺度的低频平滑噪声色块
    （`fbm2(wp*2.6)/0.875` 主块 + `vnoise(wp*7.9)` 次块，`smoothstep` 拉开明暗），
    深块乘 `(0.80,0.72,0.60)` 偏暗红棕、浅块乘 `(1.15,1.10,1.02)` 偏亮沙色；
    色块只改变明暗和微偏色、始终 R>G>B 保持棕色域，不产生绿/灰斑；3cm 细颗粒保留。
- uniform：`uTreePos`、`uSoilRadius`（默认 **2.0 m**，小范围土盘）、`uSoilColor{0.34,0.26,0.18}`（明亮裸土棕）、`uSoilFeather`（默认 **0.12**）。
  - **纯棕色 + 无黑色条纹**：土色不做 1m 尺度调制，只留细颗粒；并且**土壤圈内豁免接收树影**——豁免与土壤边缘渐变（feather）解耦，
    独立用极窄过渡：`shadeExempt = 1 - smoothstep(radius, radius+0.05, |xz-树根|)`，
    圈内 100% 无影（纯棕不受干扰）、圈外 0.05m 内瞬间回到真实树影。
    避免早期「豁免随 feather 在 1.3~2.0m 渐入」造成的**与土壤层同心的灰色条带圆**。
- 可复现验证：capture 同相机截帧，v4 树根特写棕色区平均亮度 139、**无任何 <62 的暗像素**
  （最暗 69.7，黑色条纹与黑斑均消除）；
  远景帧树根处呈现一小圈土棕（约 170px 半径），整体协调；
  窄过渡版验证：土壤圈内暗像素占比 **0.22%~1.98%**（完全干净），圈外树影在 2m 边界外
  即刻出现，无同心灰色条带圆。
  花纹修复验证（同相机 v4 树根特写，圈内像素、排除树干与圈外草地）：空间标准差
  **luma_std 17.35 → 2.29（降为 1/7.6）**、量化色 **110 → 25 种**、每通道标准差降到 ~2，
  土面由「卡其底+橄榄/灰斑」变为单一均匀棕；对照图
  [before/after/差异三连](Demo/realism-snapshots/soil/v4-soil-clean-compare.png)。
  深浅色块验证（同相机、同像素掩码）：luma_std **2.29 → 6.71**、量化色 **25 → 58 种**，
  深棕块约占 **34.7%**、浅棕块 **34.3%**（亮暗相当、分布自然），灰像素与绿偏色均为 **0%**，
  仍是纯净棕色调；对照图
  [均匀棕 vs 深浅色块 before/after/差异](Demo/realism-snapshots/soil/v4-soil-patches-compare.png)。
  A/B 归因（只把低频屏幕空间浮雕临时加回、其余保持修复后状态）：圈内 luma_std 立刻回到
  **16.90**（≈修复前 17.35），且明暗块呈棱角分明的迷彩状——确认花纹就是该浮雕造成的，与土色/过渡无关。
  历史对比图：[树根特写 4m 版 before/after/差异](Demo/realism-snapshots/soil/v4-root-detail-soil-compare.png)、
  [黑斑修复三连图](Demo/realism-snapshots/soil/v4-root-detail-soil-fix-compare.png)、
  [2m 版效果（特写+远景）](Demo/realism-snapshots/soil/v4-soil-2m-view.png)、
  [窄过渡版（特写+远景，黄圈=豁免圆）](Demo/realism-snapshots/soil/v4-soil-narrow-transition.png)、
  [无花纹前后对比（before/after/差异）](Demo/realism-snapshots/soil/v4-soil-clean-compare.png)。

## 3.9 土壤圈上的草（新增）

- 面板 Ground → **Grass density / Grass height** 两个滑块：
  - 在土壤盘**环形区域**（树干底座 r=0.38m 内留空、外接土壤半径）随机长出草，
    密度默认 **75 丛/m²**（滑块 0~120，每丛 5~8 片叶，默认约 5500 片实例）、高度 **0.20 ~ 0.45 m** 之间随机（既不太高遮住树基、也不太矮看不见）；
    拖动滑块或改土壤半径即时生效（重建判定：密度/高度/土壤半径/树种子任一变化才重建 GPU 实例，否则每帧零开销）。
- 实现（升级为丛生多叶 + 阴影接收，仍是那 4 个文件）：
  - `Code/include/Grass.h` + `Code/src/Grass.cpp`：每**丛** = 5~8 片薄片四边形（共享 4 顶点 6 索引网格），
    `mt19937` 固定种子在环形面积上均匀撒丛点（面积加权 `r=sqrt(rInner^2+u*(rOuter^2-rInner^2))`），
    每丛随机：基准高度、**扇形张角**（0.55~1.30 rad）、中轴朝向；丛内每片叶再随机：相对角度、宽度（0.020~0.040m）、种子；
    **中间高、外圈矮**（1-0.38*|偏离|）形成真实草墩轮廓；实例缓冲 7 float/片：`aInstPos`(3) + `aInstParams`(4: h,w,seed,朝向角)，`divisor=1` 实例化。
  - `Code/shaders/grass.vert`：叶片沿 `t=aCorner.y`（0=根、1=尖）由底部向上生长，**尖端收窄**（叶宽乘 1.0->0.10），
    每片沿**自己的朝向角** a 水平展开（`dir=(cos a,0,sin a)`，不再 billboard：各朝向交叉更有体量感），
    二次曲线**自然弯垂**（`bend=t^2*droop*h`，droop 由种子导出 0.18~0.56），
    风：**双频**（主横摆 sin(2t+φ) + 次级颤振 sin(3.3t+5a)）随叶高放大，再加**风向整体压弯**（windBend*t^2*h），风速线性上限 8m/s；
    输出 `vWorld` / `vLightSpacePos` 供片元做阴影接收。
  - `Code/shaders/grass.frag`：每片颜色 = 基底绿 *(0.60+0.30*vSeed)（整体调深） + 黄绿偏色（种子 0.42~0.85、权重 0.55）+ 少量枯黄叶
    （种子>0.86 向土黄 mix 0.35）+ **叶尖晒黄、叶根略暗** 渐变（`smoothstep(0.55,1.0,uv.y)*(1.06,1.00,0.86)` 权重 0.45 等）；
    **PCF 软阴影接收**（与 leaf.frag 同款：uShadowMap=2、16 tap 旋转 Poisson、bias 修正）——树冠影下草明暗有层次；
    光照 `N=(0,1,0)` 全漫反射，整体调深倍率 `*=0.88`；**色彩分级与树冠/土壤同一流水线**：ACES 色调映射 -> gamma -> 饱和度 1.20。
- 草地**地面质感**优化（mesh.frag 地面分支，uUseNormalMap=0；树干分支不受影响）：
  - **① UV 低频扰动**：采样坐标加 ±0.03 格（约 ±12cm）低频噪声抖动，打散 4m 平铺网格的直线重复感；
  - **② 草色斑驳**：世界坐标约 1m 尺度噪声（0.94+0.12*fbm2(wp*1.05+3.7)/0.875），形成草色深浅不一的草丛团；
  - **③ 远处纯绿**：相机水平距离 >16m 开始平滑过渡、>48m 完全渲染成本贴图最高 mip 平均色（textureLod(...,9.0)，季节 tint 一致）——远景不再有平铺重复与摩尔纹，雾照常叠加；
  - 参数在 WindowsApp.cpp 地面 pass 硬化：uGrassFadeStart=16.0f / uGrassFadeEnd=48.0f。
- 接线：`WindowsApp.h/.cpp`：`grassShader_` 载入、`grass_.build()` 懒重建并缓存上一次参数；
  render() 中在地面之后、树干之前加一道草 pass（双面渲染 `glDisable(GL_CULL_FACE)`）；
  冬季门控 `winter<0.55`（雪盖后不再画草）；`uGrassColor = mix(鲜绿, 枯黄, 秋衰)` 随季节在绿->黄间过渡；
   **夏季鲜绿增强**：`summerWeight()`（春→夏/夏→秋线性过渡，纯夏=1）乘 `(0.92,1.12,0.86)`——提 G、收敛 R/B，其他季节不变。
- 可复现验证（capture 同相机同 seed A/B，旧单片草 vs 新丛生草，土壤盘内像素排除树干）：
  - 地面质感验证：远景地面行（相机约 22~60m 处）亮度方差 PRE->NEW **降 2~5%**（远景被抹平为均匀草绿）、色相 159.5° 不变（仍是绿不是灰/棕）、近景地面统计不变（±0.3%）；土壤盘特写 green 68.71%->68.71%、亮度均值 0.6274 不变——**土壤圈零回归**；整帧无黑像素；
  - 地面质感对照图 [旧 / 新 / 差异三连（3 个相机位）](Demo/realism-snapshots/soil/v4-grass-quality-compare.png)；
  盘内草覆盖 **47.5% -> 71.2%**（土壤露出 50.4% -> 25.2%）——数量明显更多，且土壤斑点仍可见；
  草只长在土壤盘内（盘外对照无新增绿色）；构建 EXITCODE=0、capture 25 文件、启动冒烟通过；
   夏季增强验证（同 exe 同 seed 前后）：草像素饱和度 0.452 -> 0.493、色相 90.8° -> 92.3°、G-R 差距 +16%；
  对照图 [旧单片草 / 新丛生草 / 差异三连](Demo/realism-snapshots/soil/v4-grass-tuft-compare.png)。

## 3.10 光照升级（新增，2026-12）

本轮按 `LIGHTING_CHECKLIST.md` / `LIGHTING_TODO.md` 实施，范围是 **P0 + L1–L5 + L7–L9 + L11–L13 + L16–L17**；L6（单独地面补光）与 L10（逐叶法线随机）暂缓，樱花模块保持独立不动。已明确不做 god rays、太阳高度/时间调节、彩色透光阴影、体积雾和镜头光晕。

### 参数入口

| 项目 | 文件 / 入口 | 当前值 |
| --- | --- | --- |
| 四季太阳色/强度 | `Code/src/Season.cpp` → `seasonLook()` | 春 `(1.00,0.93,0.80)×1.38`；夏 `(1.00,0.95,0.84)×1.52`；秋 `(1.00,0.77,0.57)×1.57`；冬 `(1.00,0.88,0.72)×1.22` |
| 半球环境光 | `SeasonLook::skyAmbient` / `groundAmbient` | 天空侧冷蓝、地面侧偏暖；冬季地面为冷亮灰白 |
| 场景曝光 | `Code/src/WindowsApp.cpp` → `kExposure` | `0.62`（所有材质统一） |
| 天空曝光 | `Code/src/WindowsApp.cpp` → `kSkyExposure` | `0.85`（天空不叠 ACES） |
| 软阴影 | `kPCFRadius` / `kShadowBias`；shader 内 16 tap 旋转 Poisson | 半径 2 × 3.0 = 6 texel；bias `0.0035`；shadow map 4096 |
| 叶片透射 | `leaf.frag` + `WindowsApp.cpp` | 强度 `0.45`、上限 `0.75`；季节色 `SeasonLook::transmissionColor` |
| 叶片蜡质高光 | `leaf.frag` | 指数 64、强度 0.045，受 shadow 抑制 |
| 草地接触阴影 | `Grass.cpp` + `mesh.frag` / `grass.frag` | 256² R 贴图，每丛一个软斑；地面强度 0.50、草叶根部 0.35 |
| 日轮/光晕 | `Code/shaders/skybox.frag` + `WindowsApp.cpp` | 角半径 `0.65°`；核心白、外围太阳色柔光；固定 `kSunDir` |
| 云层 | `ProcTex.cpp` → `proc::sky()` + `skybox.frag` | cubemap 改 RGBA8，A 存云量；云受光暖边、背光冷灰 |

### 实现要点

- **L1/L3 太阳色**：`sunColor` 规范为最大分量 1.0 的色相比例，亮度只由 `sunIntensity` 控制；秋季新乘积 `(1.57,1.21,0.89)` 与原版 `(1.12,0.86,0.64)×1.40` 等价，作为最暖基准。冬季从原版偏冷改为偏暖，避免“冬天一定是冷白光”的直觉错误。
- **L4 半球环境光**：`ambient = mix(groundAmbient, skyAmbient, N.y*0.5+0.5)`，覆盖地面/树干、叶片、草、石头/灌木/野花；叶片保留原先 `×1.7` 的亮度补偿。`uAmbient` 仍保留给樱花等着色器。
- **L5 软阴影**：`mesh/leaf/grass/decor` 的 5×5 方阵 PCF 统一改为 16 tap 旋转 Poisson disk；逐像素 hash 旋转，半径 6 texel，保持 bias 按 `N·L` 缩放。
- **L7–L9 叶片**：透射增加 `throughView = dot(V,-L)` 视角因子（逆光明显、侧看/顺光减弱），透射色为 `albedo × transmissionColor`，并有上限；新增低强度、受阴影抑制的蜡质高光。
- **草地接触阴影（2026-12-14 补充）**：草叶原先只接收 shadow map，自己不写深度，所以稀疏树状态下草地只有树影、没有草的接地暗部。这里没有把 5800+ 片草再画进 4096 shadow map（实测会掉约 30% FPS），而是在 `Grass::build()` 里按每丛位置烘一张 256² 的 R 通道软斑图：地面在 `mesh.frag` 按土壤圈 UV 采样压暗，草叶在 `grass.frag` 按根/尖权重采样（根重尖轻），两次 texture 采样、零额外 draw。强度分别 0.50 / 0.35，只压草根附近，不会把整片土地压成黑影。
- **L11–L13 天空**：从 `proc::sky()` 移除烘焙日轮，避免双太阳；cubemap 改为 RGBA8，A 存云量；`skybox.frag` 用固定 `kSunDir` 实时计算日轮核心 + 柔光，云在受光侧带暖边。太阳附近会“烧穿”云层，防止白盘落在白云上不可见。
- **樱花隔离**：`sakura.frag` / `Sakura` 不参与本轮光照改动；`applyLighting` 仍设置 `uAmbient`，不给樱花传新 uniform。

### 验收

```powershell
# 生成 after 矩阵（输出目录必须为空）
.\Release\LSystemTree.exe --capture-lighting Demo\lighting\after

# 与 before 对比：生成 4 张四季拼图 + 16 张 pair + 指标表
python tools\lighting_compare.py Demo\lighting\before Demo\lighting\after Demo\lighting\compare
```

- [日轮入画 before/after](Demo/lighting/compare/compare-sun-wide.png)：移除烘焙日轮后，日轮位置与阴影方向一致，不再是一大块过曝白斑。
- [树冠逆光 before/after](Demo/lighting/compare/compare-leaf-backlit.png)：叶片透射只在逆光视角明显，春季/夏季叶色更饱和，冬季裸枝可看到日轮从枝间透出。
- [阴影面 before/after](Demo/lighting/compare/compare-shade-wide.png)：暖阳光 + 冷天空补光，树影边缘更软。
- [树根地面 before/after](Demo/lighting/compare/compare-ground.png)：树干底部、草根和土壤圈不再死黑，秋季裸土与冬季雪影层次更清楚。
- [草地接触阴影特写](Demo/lighting/compare/grass-contact-closeup.png)：右图草根/土壤有柔和的接地暗部，左图只有树影；强度刻意压低，不抢树影。
- 完整数值见 [lighting_summary.md](Demo/lighting/compare/lighting_summary.md)：高光 clip 比例、暗部比例、R-B 色温代理、逐图差异与 FPS。

> 说明：`--capture-lighting` 为光照对比关闭了飘雪粒子（地面积雪仍正常渲染），并固定 seed、风相位与相机，保证逐像素可复现；交互运行时飘雪不受影响。本机 capture 的中位帧率在 1600×900 下多数机位约 100–270 FPS；GPU 时钟/后台负载会让单次 FPS 有波动，最终以交互运行 UI 读数为准。PCF tap 数从 25 降到 16，阴影 pass 本身是减负的；草地接触阴影只增加两次 texture 采样，不增加 draw call。

## 4. 构建与运行

沿用主 README：VS2026 生成器已在本机验证——

```powershell
cmake -S . -B build/vs2026-x64 -G "Visual Studio 18 2026" -A x64
cmake --build build/vs2026-x64 --config Release --target LSystemTree --parallel
.\Release\LSystemTree.exe
```

VS2026 用户也可在 `CMakeUserPresets.json`（本机文件，已被 `.gitignore` 忽略，不会影响团队共享的 `CMakePresets.json`）中保存 `vs2026-local` / `vs2026-release-local` 预设，之后使用：

```powershell
cmake --preset vs2026-local
cmake --build --preset vs2026-release-local
```

若 `--parallel` 在受限终端里无错误信息退出，去掉 `--parallel` 串行构建即可。

只改了 shader 时：`cmake -E copy_directory Code/shaders Release/shaders` 即可热更新（需重启 exe；运行时读的是 `Release/shaders`）。

## 5. 命名约定（保持一致）

- 变量/函数小写驼峰，常量 `k` 前缀，uniform `u` 前缀，成员 `_` 后缀。
- 关键算法处均有中文注释说明「为什么这么做」。
- 新增生成器与既有 `proc::` 命名风格统一，公共高度场等复用函数放匿名命名空间。

---

*本文档随 `feature/improve-grass` 分支维护；既有改造与新增风效果、落叶效果、树根土壤圈均做了编译与启动冒烟验证。*
