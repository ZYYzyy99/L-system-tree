# 环境点缀（Environment Decoration）：石头 / 灌木 / 野花

> 本次迭代在已有的「枝干树形 + GPU 风场 + 降雪 + 樱花」基础上，给场景补上**地面自然景物层**：
> 随机散布的低模石头、叶团灌木和成片野花，全部程序化生成、走实例化绘制，并接入既有的
> 四季混合、风场、阴影、雾和 ACES 色彩管线。本文说明改了哪些文件、怎么实现、怎么查看结果，以及后续可以怎么继续做。

![全景](Demo/decor-review/decor-wide.png)

---

## 1. 效果一览（验收图）

| 图 | 内容 |
| --- | --- |
| `Demo/decor-review/plain-wide.png` / `decor-wide.png` | 同一机位、关/开点缀的 A/B 对照（全景） |
| `Demo/decor-review/plain-ground.png` / `decor-ground.png` | 低机位（贴近地面）A/B，看石头层理、灌木叶团、野花高度 |
| `Demo/decor-review/plain-top.png` / `decor-top.png` | 俯视 A/B，看撒点分布（石堆、灌木丛、野花片） |
| `Demo/decor-review/season-*.png` | 四季切换下的点缀（春浅绿 / 夏浓绿 / 秋金黄+干花 / 冬枯枝+积雪） |
| `Demo/decor-review/capture.json` | 本次抓帧的参数记录（树种子、点缀种子、数量、风速、机位），可复现 |

---

## 2. 修改清单

### 新增

| 文件 | 作用 |
| --- | --- |
| `Code/include/Decor.h` | `DecorParams`（数量/半径/尺寸/种子/土壤半径）+ `Decor` 类：3 种石头网格、2 种灌木网格、1 套野花网格；`build()` 撒点、`drawRocks/drawShrubs/drawFlowers()` 实例化绘制 |
| `Code/src/Decor.cpp` | 程序化几何（噪声变形 icosphere 石头、叶卡+内核灌木、茎/瓣/花心野花）、3D value noise / fbm、撒点算法与实例数据上传 |
| `Code/shaders/decor.vert` | 实例化顶点变换 + 灌木/野花顶点风摆（根部锚定、高度平方放大、阵风包络、横向乱流）；石头 `uKind=0` 不动 |
| `Code/shaders/decor.frag` | 三类材质分支：石纹/苔藓/强 AO、叶卡采样+季节混色+透光、野花四色调色板+秋季干花；统一 PCF 阴影、雾、ACES→gamma→饱和度 1.20、积雪 |
| `Code/shaders/depth_decor.vert` / `depth_decor.frag` | 点缀的阴影 pass：实例化 + 与 `decor.vert` 逐字一致的风摆（影子跟着叶子一起摆），灌木叶卡按 alpha<0.45 裁剪，避免阴影里出现方块 |
| `Code/shaders/decor_shadow.vert` / `decor_shadow.frag` | 接地阴影贴片：把"根部一圈暗部"用乘性贴片压到地面上，补足石头/灌木在正午阳光下"影长太短、整块藏在自己脚下"的问题 |

### 修改

| 文件 | 改动 |
| --- | --- |
| `Code/include/WindowsApp.h` | 新增 `decorShader_`、`depthDecorShader_`、`decorShadowShader_`、`decor_`、`decorParams_`、`decorEnabled_`，重建缓存字段，`buildDecor()` / `drawDecor()` / `drawDecorShadows()` / `captureDecor()` / `setDecorEnabled()` 声明 |
| `Code/src/WindowsApp.cpp` | 初始化时加载 `decor` / `depth_decor` / `decor_shadow` 着色器；`init/run/capture` 中调 `buildDecor()`；阴影 pass 里把石头/灌木画进 shadow map；**地面之后**画接地阴影贴片；**草地之后、树干之前**调用 `drawDecor()`；新增 `captureDecor()` 抓帧流程；UI 调用传入点缀参数与计数 |
| `Code/include/ShadowMap.h`、`Code/src/ShadowMap.cpp` | `lightMatrix()` 的第二个参数由 `radius` 改成 `halfExtent`（语义变为"正交框半边长"），让阴影框能按"树 + 点缀环"分别取范围，不再靠 `radius*3+2` 硬编码 |
| `Code/include/DebugUI.h`、`Code/src/DebugUI.cpp` | 新增 `Environment` 折叠面板（开关、drawn 计数、四项滑块、Rescatter）；`Restore defaults` 一并重置点缀 |
| `Code/src/main.cpp` | 参数改为通用循环解析：新增 `--capture-decor <dir>`、`--no-decor`，保留原有 `--capture-review` / `--capture-sakura` / `--wind` 用法 |

> 遵循 `README.md` 的约定：Windows x64 + CMake ≥ 3.21；着色器只放 `Code/shaders`（运行时在 exe 旁 `Release/shaders`）；不引入任何外部贴图/模型（叶片复用四季节 `leafTex_`，其余全部程序化）；变量小写驼峰、常量 `k` 前缀、uniform `u` 前缀、成员 `_` 后缀；关键算法带中文注释；UI 标签保持英文。

---

## 3. 实现要点

### 3.1 几何：一套实例化管线画三类景物

| 景物 | 网格 | 规模 |
| --- | --- | --- |
| 石头 | 二十面体细分 2 次（162 顶点 / 320 三角形），径向 fbm 噪声变形，底部压平后埋入地面；**逐面平坦法线**（低模棱面，避免"光滑塑料球"），顶点法线长度烘焙 AO | 3 种外形变体（粗糙度/种子不同，随机三轴缩放） |
| 灌木 | 不规则压扁内核（icosphere 细分 1 + 径向噪声）+ 5 根短细枝 + 球壳 0.45~1.0 半径上随机朝向的叶卡（uv 直接用 `proc::leaf` 叶片贴图坐标，alpha<0.45 裁掉） | 2 种疏密变体（密叶 260 片 / 疏叶 180 片） |
| 野花 | 十字细茎四边形 + 2 片底叶（part 0）+ 6 片花瓣（part 1，外缘上翘）+ 六边形花心（part 2），局部高 1.0，实例 Y 缩放即株高 0.18~0.38 m | 1 套通用网格 |

- 部件用 uv.y 编码：灌木 `0~0.99` = 叶卡、`1.5` = 枝干、`2.5` = 内核；野花 `0` = 茎叶、`1` = 花瓣、`2` = 花心。片元着色器按 `uKind` + 该标记分支。
- 实例布局固定 **10 个 float**：位置 3 + `(缩放 xyz, 绕 Y 朝向)` 4 + `(种子, 摇摆权重, 色调)` 3，属性 location 3/4/5，`uploadInstances(..., {{3,3},{4,4},{5,3}}, n)`。

### 3.2 撒点：确定性 + 群落感

- `std::mt19937(seed | 1)`：同一 `seed` 永远得到同一套摆位，`--capture-decor` 可复现。
- 只在外环区生长：`inner = max(soilRadius + 0.30, 1.4)`，`outer = max(radius, inner + 1.2)`，土壤圈内保持干净。
- 石头**成堆**（每堆 1~4 颗、带偏移与尺寸差），灌木**成丛**（1~3 丛扎堆、间距 0.65 m），野花**成片**（每片 8~17 株、间距 0.09 m）；用 `Footprint{位置, 半径}` + `clearOf()` 做相互遮挡与间距检查，避免穿模和"均匀撒盐"。
- 网格只在首次 `build()` 创建；之后只有数量/半径/尺寸/种子/土壤半径变化才重算实例（`WindowsApp::buildDecor()` 里做缓存比较），拖动滑块不卡。

### 3.3 着色：和现有场景同一套色调，不"跳出来"

- **石头**：低频层理 + 颗粒噪声明暗 + 大块色差；朝上缓坡长苔藓（固定暗绿，不随季节变黄）；`pow(ao, 1.6)` 强环境光遮蔽让凹处压深；`N.y` 朝上的面挂雪。
- **灌木**：叶卡采样 `uTexA/uTexB` 按 `uBlend` 混季，与树冠严格同季；叶色带抖动与冷暖斑，整体压暗（`0.55~0.87` 倍）并**按世界高度从下往上提亮**，补出没有自阴影时的"接触暗部"；冬季把残留枯叶去饱和成灰褐，避免暖阳把干叶照成橙红；内核用噪声深绿，只从叶隙里透一点。
- **野花**：白/黄/紫/粉四色调色板按实例色调选；秋季 `uDryness` 把花瓣褪成干花；`winter < 0.55` 才画（与草同一门限），所以冬天自动消失。
- **风**：`decor.vert` 里 `uKind > 0` 才摆动——根部锚定、`h²` 放大、阵风包络 + 横向乱流；摇摆权重灌木 0.35、野花 1.0、石头 0。
- 阴影：统一走 `uLightSpace` + PCF（shadow map 在 texture unit 2），与树干/草地一致；片元末尾走同一套 `ACES → gamma → saturation 1.20` 与雾，保证点缀不会比树冠更"亮"或更"脏"。

### 3.4 渲染顺序

`地面 → 点缀接地阴影贴片 → 土壤圈 → 草 → 点缀（石头→灌木→野花）→ 树干 → 树叶 → 落叶/樱花 → 雪 → UI`

点缀在草地之后、树干之前绘制，才能被树干正确遮挡；石头开背面剔除，灌木/野花是双面叶卡所以关剔除，画完恢复 `glEnable(GL_CULL_FACE)`。

### 3.5 投影：shadow map + 接地贴片，两层配合

只靠 shadow map 时，石头/灌木在画面里"没有影子"，原因不是投影坏了，而是**太阳太高、东西太矮**：

- `kSunDir = normalize(0.5, 0.8, 0.4)`，仰角约 51°，`cot ≈ 0.8`。
- 一颗典型石头高 0.3 m、半径 0.4 m，几何影长只有 `0.3 × 0.8 ≈ 0.24 m` —— 影子整块躺在石头自己底下，从任何机位都看不见；灌木同理。
- 树不一样：树冠在 4~6 m 高，影长 3~5 m，所以树影一直很清楚。

因此做了两层：

1. **shadow map（真实投影）**：新增 `depth_decor.vert/frag`，在阴影 pass 里把石头和灌木也画进 shadow map（风摆与主 pass 完全同步，灌木按叶卡 alpha 裁剪）。这样石头/灌木既能把影子投到地面，也能**接收树影**；shadow map 从 2048 提到 4096，正交框按"树 + 点缀环"取 `max(radius*3+2, decorRadius+2.5)`。
   - 石头在阴影 pass 里必须 `glDisable(GL_CULL_FACE)`：石头网格绕序不是严格一致，开前向剔除会让整块石头被剔掉、地上一点影子都没有（这次实测踩到的坑）。
2. **接地阴影贴片（观感）**：`Decor::build()` 时按太阳方位，在每颗石头/灌木脚下烘一块椭圆软贴片（`shadowMesh_`，一次 draw 画完），用乘性混合（`GL_ZERO / GL_SRC_COLOR`）把地面颜色压暗——只压暗、不糊掉草地纹理。
   - 贴片比物体脚印大 1.2~1.3 倍：中间那部分本来就被物体挡住，露在轮廓外的一圈"根部暗部"才是"站得住"的关键。
   - 沿光向偏移 `0.14~0.18 × cotElev × 高度`，并沿光向拉长 `1 + 0.30 × cotElev`，模拟低太阳的斜影；偏移刻意取小，避免"影子跟物体脱开"的漂浮感。
   - 浓度编码在法线长度里（沿用烘焙 AO 的通道技巧），石头 1.0、灌木 0.85，整体 `uStrength = 0.45`；雪地上按 `uSnow` 自动减淡 35%。
   - 野花刻意不投影：花茎只有 2 cm 粗，影子细碎、贴片反而会糊成一片脏点。

---

## 4. 参数与开关速查

### 4.1 `DecorParams`（`Code/include/Decor.h`）

| 字段 | 默认 | 说明 |
| --- | --- | --- |
| `rocks` | 110 | 石头数量（0 = 关闭） |
| `shrubs` | 24 | 灌木数量 |
| `flowers` | 650 | 野花数量（成片，实际株数会略少） |
| `radius` | 16.0 m | 撒点外半径 |
| `rockScale` | 1.0 | 石头整体尺寸倍率 |
| `soilRadius` | 由 `WindowsApp` 同步 | 土壤圈半径，圈内不长点缀 |
| `seed` | 2026 | 撒点种子，换值即整片重排 |

### 4.2 UI：`Environment` 面板

- `Scatter rocks, shrubs, flowers`：总开关（关闭后完全跳过绘制，便于 A/B）
- `drawn: N rocks / N shrubs / N flowers`：实际落位数量（受间距/边界影响会少于滑块值）
- `Rocks 0–240`、`Shrubs 0–80`、`Wildflowers 0–1600`、`Scatter radius 6–32 m`、`Rock size 0.4–2.0x`
- `Rescatter`：换随机种子重排（树不变、参数不变）

### 4.3 新增 uniform

- `decor.vert`：`uKind`、`uWindDir`、`uWindSpeed`、`uTime`、`uViewProj`、`uLightSpace`
- `decor.frag`：`uKind`、`uFoliageColor`、`uDryness`、`uSnowAmount`、`uSnowColor`、`uTexA`、`uTexB`、`uBlend` + 通用光照/阴影/雾/曝光
- `depth_decor.vert/frag`：`uLightSpace`、`uWindDir`、`uWindSpeed`、`uTime`、`uKind`、`uTex`、`uAlphaCutoff`
- `decor_shadow.vert/frag`：`uViewProj`、`uStrength`（贴片整体浓淡）、`uSnow`（雪地减淡）

---

## 5. 怎么查看结果

### 5.1 构建（Release，x64）

```powershell
cd C:\Users\lenovo\Desktop\L-system-tree-main\L-system-tree-main
cmake --preset vs2022-x64
cmake --build --preset vs2022-release --parallel
```

产物：`Release\LSystemTree.exe`，着色器在 `Release\shaders\`。

> 只改了着色器时，不必重新编译，直接同步即可：
> `cmake -E copy_directory Code/shaders Release/shaders`

### 5.2 交互查看（推荐）

```powershell
.\Release\LSystemTree.exe
```

- 右侧面板展开 **Environment**：拖 `Rocks / Shrubs / Wildflowers` 看密度变化，拖 `Scatter radius` 看点缀范围，点 `Rescatter` 换一套排布。
- 面板里切四季、调风速：灌木/野花会跟着风摆，冬季自动消失野花、石头和灌木挂雪。
- 快捷键：`L` 切叶片、`P` 截图（存到 exe 旁 `screenshots`）、`R` 重置视角、`Esc` 退出。
- 想快速对比：把 `Scatter rocks, shrubs, flowers` 勾掉再看一遍，就是"没有点缀"的原始场景。

### 5.3 复现验收截图

```powershell
# 输出目录必须为空，否则程序会拒绝覆盖
.\Release\LSystemTree.exe --capture-decor Demo\decor-review
```

生成 6 张 A/B 机位图（plain/decor × wide/ground/top）+ 四季 4 张 + `capture.json`。
只想要"关点缀"的版本：追加 `--no-decor`；想固定风速：`--wind 8`。

### 5.4 命令行速查

| 参数 | 作用 |
| --- | --- |
| `--capture-review <dir>` | 原有：树形/材质复核图 |
| `--capture-sakura <dir>` | 原有：樱花模式截图 |
| `--capture-decor <dir>` | 新增：点缀 A/B + 四季验收图 |
| `--wind <m/s>` | 指定风速（capture 与交互都可） |
| `--no-decor` | 关闭环境点缀（A/B 或回归对比） |

---

## 6. 验证记录

- 环境：Windows 10/11 x64，VS2022（MSVC 19.44），CMake 4.4，OpenGL 3.3.0 / NVIDIA 616.56。
- 构建：`cmake --build --preset vs2022-release` 通过，仅有 `README.md` 已记录的 `APIENTRY` 宏重定义 warning（`minwindef.h` 与 `glfw3.h` 冲突，无害）。
- 场景：`branches=395 leaves=6210`，点缀默认 `110 石头 / 24 灌木 / 650 野花`（实际落位受间距影响略少）。
- 截图输出：`Demo/decor-review/` 共 10 张 PNG + 1 个 JSON，时间戳一致，连续三次重跑结果完全一致（确定性撒点）。
- 四季行为：春浅绿、夏浓绿、秋灌木金黄+野花褪成干花、冬野花消失+石头/灌木积雪，与树冠季节切换同步。
- 投影验收：`decor-top / decor-ground / decor-wide / season-winter` 四张里，石头与灌木脚下都有贴地暗部，树影会扫过石头表面（说明点缀既投射也接收阴影）；对照实验——把主 pass 的点缀临时关掉后地面会留下完整影子，说明写 shadow map 的链路本身是通的。

---

## 7. 已知限制

1. **地形是平面**：撒点按 y=0 落位，石头下沉量是按尺寸估的；一旦以后加高度场，需要按高度采样调整 y 与法线。
2. **阴影是"两层近似"**：shadow map 负责真实投影（含接收树影），接地贴片负责近景根部暗部。贴片是贴在地面上的平面四边形，遇到斜坡或者以后加了高度场地形会穿帮；当前地形是平面，所以没有做投影贴地面法线的处理。
3. **野花不投影**：`drawFlowers()` 没有进阴影 pass，也没有贴片；远处成片时能看出花丛"轻飘"，属于刻意取舍（影子细碎反而更脏）。
4. **没有 LOD/合批**：石头 110、野花 650 还能撑住；数量上到几千时建议按距离分环、合并静态批次或改用 GPU 撒点。
5. **灌木是同季叶卡**：秋天整丛变金黄、冬天留枯叶，属于"落叶灌木"假设；若要常绿灌木需再拆一套材质。
6. **GLSL 330 约束**：不能用 attribute 初始化 `const` 局部变量（`C1059`），新增着色器代码时注意。

---

## 8. 后续优化方向

**第一优先级（性价比最高）**

1. ~~接触阴影 / 接地 AO~~ ✅ 已实现：shadow map 投射 + 接地贴片两层（见 3.5）；下一步是把贴片投影到地形法线，适配以后的高度场。
2. **地形高度与坡度采样**：把撒点从"平面环形"升级为"按高度场落位 + 沿法线对齐"，石头自然嵌进坡面，野花避开陡坡。
3. **点缀 LOD**：远环用合并网格 + 单批次绘制，近环保留实例与风摆，为后续上千株做准备。

**第二优先级（观感提升）**

4. **更多外形变体**：石头加 2~3 种（带裂隙、扁平板岩），灌木加"垂枝型/球型"，野花加"穗状/伞形"两种花序，用同一实例管线按权重抽取。
5. **生态群落**：用低频噪声做"植被密度场"，让石头沿干涸河床成带、野花在向阳缓坡成片、灌木在背风处更密，比纯随机更像自然。
6. **季节细节**：秋季给灌木加少量落叶、冬季给石头加"雪檐"（沿棱线堆积），野花秋季结籽（花瓣掉落 + 花心变深）。

**第三优先级（工程化）**

7. **GPU 撒点**：把位置/尺寸/种子放进 compute 或一次性 VBO 生成，CPU 只传参数，UI 拖动零卡顿。
8. **参数持久化**：把 `DecorParams` 与种子写进配置文件/URL 参数，方便组内共享同一套布景。
9. **性能统计**：在 DebugUI 里显示点缀的 draw call 与三角形数，和树/草的预算放在一起看。