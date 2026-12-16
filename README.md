# L-system-tree

计算机图形学期末大作业：使用 C++17 和 OpenGL 3.3 实现随机三维 L-system 分形树。

当前功能：随机文法与种子、枝干网格、实例化叶片、程序生成纹理、立方体天空盒、地面、局部光照、Shadow Map 阴影、环绕摄像机及四季过渡。ImGui 面板支持调整树形、切换优化阶段和随机生成。

![初始版本默认参数下的运行效果](Demo/default-view.png)

初始版本全部图形效果与功能由**石翔宇**实现；**郑源羽**负责仓库维护、项目部署与任务部署，并推进后续树形优化。六人小组的贡献记录和后续分工见 [成员贡献与任务分工](CONTRIBUTIONS.md)。

## 1. 首次运行需要安装什么

小组提交与合并流程见 [GitHub 协作约定](GITHUB_GUIDE.md)，包括任务分支、commit 规范、PR 和同步更新。

当前工程面向 **Windows x64**，使用 Windows API 和 `opengl32`，不能直接按本说明在 macOS/Linux 上构建。

| 工具 | 要求 |
| --- | --- |
| Visual Studio | VS2019 / VS2022 / VS2026，安装“使用 C++ 的桌面开发”工作负载，包含对应的 MSVC 工具集和 Windows SDK |
| CMake | 3.21 或更新版本；终端应能执行 `cmake --version` |
| Git | 用于克隆仓库；也可下载 ZIP 后解压 |
| 显卡驱动 | 支持 OpenGL 3.3 Core Profile 的显卡及驱动 |

团队共享预设保留 VS2019 / VS2022；本机（郑源羽，2026-12）验证环境为 **VS2026 18.11、MSVC v145、Windows SDK 10.0.26100、CMake 4.5.0-rc1**。因为团队中只有一人使用 VS2026，VS2026 预设放在被忽略的 `CMakeUserPresets.json`，不写入共享的 `CMakePresets.json`。

GLFW、GLM、Dear ImGui 和 stb 源码/头文件已放在 `Code/include`，无需额外下载，不需要配置 vcpkg 或手动填写库目录。CMake 会编译并链接所需依赖。

## 2. 从 GitHub 获取项目

在 PowerShell 中切换到准备存放项目的目录，然后执行：

```powershell
git clone https://github.com/ZYYzyy99/L-system-tree.git
cd L-system-tree
```

也可在仓库页面选择 **Code → Download ZIP**，解压后在包含 `CMakeLists.txt` 的目录打开终端。ZIP 可以构建运行，但不能直接用 `git pull` 更新。

仓库不包含原作者的构建缓存、本机配置或预编译 exe。每个人首次获取源码后，都需要在自己的电脑上生成一次工程。

## 3. 配置并编译

以下命令均在**项目根目录**执行。根据本机安装的 Visual Studio 版本，选择一组命令即可。

### 使用 VS2019

```powershell
cmake --preset vs2019-x64
cmake --build --preset vs2019-debug --parallel
.\Release\LSystemTree.exe
```

生成的解决方案为 `build/vs2019-x64/LSystemTree.sln`。双击打开后，选择 **Debug | x64**，按 **F5** 调试；默认启动项目已设为 `LSystemTree`。

### 使用 VS2022

```powershell
cmake --preset vs2022-x64
cmake --build --preset vs2022-debug --parallel
.\Release\LSystemTree.exe
```

生成的解决方案为 `build/vs2022-x64/LSystemTree.sln`，打开后的调试方法相同。

### 使用 VS2026

VS2026 的生成器名称是 `Visual Studio 18 2026`，解决方案为 `.slnx`。共享预设里没有 VS2026，直接指定构建目录即可：

```powershell
cmake -S . -B build/vs2026-x64 -G "Visual Studio 18 2026" -A x64
cmake --build build/vs2026-x64 --config Release --target LSystemTree --parallel
.\Release\LSystemTree.exe
```

也可在 `CMakeUserPresets.json`（本机文件，已被 `.gitignore` 忽略）中保存 `vs2026-local` / `vs2026-release-local` 预设，之后使用 `cmake --preset vs2026-local` 和 `cmake --build --preset vs2026-release-local`。不要修改共享的 `CMakePresets.json` 来加入个人 VS2026 配置。

### 编译用于演示的 Release 版本

先完成对应版本的 CMake 配置，再执行以下一条命令：

```powershell
# VS2019：
cmake --build --preset vs2019-release --parallel

# 或 VS2022：
cmake --build --preset vs2022-release --parallel
```

当前所有构建配置都输出到 `Release/LSystemTree.exe`，因此 Debug 和 Release 会互相覆盖；切换后请确认最后编译的是哪个版本。

### 不使用预设时

例如使用 VS2019，可自行指定新的构建目录：

```powershell
cmake -S . -B build-custom -G "Visual Studio 16 2019" -A x64
cmake --build build-custom --config Debug --target LSystemTree --parallel
```

VS2022 的生成器名称是 `Visual Studio 17 2022`。不要共用不同生成器的构建目录，也不要复制其他电脑的 `CMakeCache.txt` 或 `.sln`。

## 4. 运行和操作

- 在场景中按住鼠标左键拖动：围绕树旋转视角。
- 鼠标滚轮：缩放。
- `Tree shape` 面板可调整分枝层数、分枝角、首处分枝高度、主枝展开幅度和叶片大小。只显示当前版本适用的控件。
- `Compare versions` 下拉菜单可切换原版与四步优化效果。切换时保留随机种子和视角，便于比较。
- `Randomize tree` 用当前参数随机生成树形，`Restore defaults` 恢复默认树形、秋季与部分环境设置；完整恢复启动状态请使用右侧 `System` 面板中的 `Reset all to defaults`。
- `Show leaves` / L 可切换叶片及其投影。R 重置对比视角，P 将当前画面保存到 exe 旁的 `screenshots` 文件夹。
- 左侧 `Environment` 面板集中了风速、地形起伏、落叶增删、雾气/体积光/雨、环境点缀与周边森林。
- 左侧 `Time` 面板合并了季节与 Day & Night：可选季节、调整季节变化速度（速度为 0 时暂停）、设定时刻与自动昼夜循环。`Render` 面板可开关阴影。
- 右侧 `System` 面板包含演示/镜头运动与 `Reset all to defaults` 按钮；该按钮会把季节、时间、风速、雾气/雨、地形、点缀、森林、树形和相机等全部恢复到程序启动状态。
- Esc：退出。

### 四季镜头和动态雾气

| 同机位关闭雾气 | 开启动态体积雾 |
| --- | --- |
| ![春季无雾](Demo/atmosphere/0-clear.png) | ![春季体积雾](Demo/atmosphere/0-fog.png) |

在右上角 `System` 面板点击 `Play demo` 或按空格。每轮 40 秒，镜头绕树一周，先推进到树冠，再拉远、降低视角，最后回到起点。每季停留 6 秒，用 4 秒过渡到下一季。

- 空格暂停或继续镜头与自动季节，拖动时间轴可暂停在指定时刻。风、降雪和雾的时间变化仍继续。关闭 `Auto seasons` 可以使用左侧的季节设置。
- 直接拖动画面或滚轮缩放可从当前机位接管。按 R 重置视角。停止演示后可在 `Camera motion` 独立开启自动环绕和推拉。
- F 切换雾气，H 隐藏或显示控制面板，P 截图。录制时建议先按空格，再按 H。
- 左侧 `Environment` 面板的 Atmosphere 分组中，Density 控制基础雾浓度，Season + snow 让夏季更通透、冬季随降雪增强雾气。3D mist 单独开关体积雾，Mist amount 调节雾团强度，Height 改变雾层高度，Dynamic 和 Speed 控制随时间的变化。调节同一面板的 Wind speed 可以改变雾的漂移速度。
- 镜头关键帧用平滑插值连接。树干、地面、叶片、草、点缀、樱花与天空共用 Code/shaders/fog.glsl。程序启动时预计算四层周期噪声并上传 128³ 单通道纹理。片段着色器将视线裁剪到雾层和可见表面之间，最多采样 24 次，按指数衰减累积透射率和散射光。每个采样点查询太阳阴影贴图，并沿光源方向再取一次雾密度，近似雾团的自遮挡。远处逐渐过渡为距离雾。
- 可在配置 CMake 时用 -DLSYS_OUT=目录 指定可执行文件和着色器的输出路径，默认仍为项目下的 Release。

从项目根目录运行 `.\Release\LSystemTree.exe --capture-demo build/demo-check`，可在空目录中导出第 0、6、14、23、33、40 秒的有雾与无雾对照图。启用 `LSYS_BUILD_TESTS` 后，运行 CTest 前请同时编译 `TreeGeometryChecks` 和 `PresentationChecks`。

### 树形优化与版本对比

启动时显示带叶片的第 4 步最终版，场景停在夏季。四步优化依次是新骨架、枝条粗细与长度分级、沿细枝分布叶片、细化枝干和叶片网格。

批量导出统一条件的 V0～V4 对比图和根部近景（输出目录需为空）：

```powershell
.\Release\LSystemTree.exe --capture-review Demo/review-next
```

### 光照验收截图

`--capture-lighting` 固定种子、风相位和相机，输出四季 × 4 机位（日轮入画 / 阴影面 / 逆光树冠 / 树根地面）共 16 张图 + `capture.json`（含相机与中位帧率）。输出目录必须为空：

```powershell
.\Release\LSystemTree.exe --capture-lighting Demo/lighting/after
python tools\lighting_compare.py Demo/lighting/before Demo/lighting/after Demo/lighting/compare
```

详细参数、before/after 对比和实现说明见 [写实化说明的光照升级章节](README_REALISM.md#310-光照升级新增2026-12)。

### 可选：运行几何检查

```powershell
cmake --preset vs2019-x64 -DLSYS_BUILD_TESTS=ON
cmake --build build/vs2019-x64 --config Debug --target TreeGeometryChecks PresentationChecks --parallel
ctest --test-dir build/vs2019-x64 -C Debug --output-on-failure
```

VS2022 用户替换预设名和构建目录；VS2026 用户使用 `build/vs2026-x64`（共享预设里没有 VS2026）。测试不创建图形窗口，检查骨架/叶片不变性、父子连接、可重复生成、网格索引和法线、三角形朝向等。

编译会自动将 `Code/shaders` 复制到 `Release/shaders`。运行时必须保留以下结构：

```text
Release/
  LSystemTree.exe
  shaders/
    mesh.vert
    mesh.frag
    ...
```

给其他人演示时，请编译 Release 版本并打包整个 `Release` 文件夹。对方不必安装 Visual Studio，但若提示缺少 `VCRUNTIME140.dll` 或 `MSVCP140.dll`，需要安装微软 Visual C++ x64 运行库。Debug 版本依赖开发用运行库，不适合分发。

## 5. 修改代码和同步更新

| 路径 | 内容 |
| --- | --- |
| `Code/src` | 应用、L-system、树网格、渲染、相机和交互实现 |
| `Code/include` | 项目头文件及随附第三方依赖 |
| `Code/shaders` | GLSL 着色器；请修改这里的源文件 |
| `CMakeLists.txt` | 编译规则 |
| `CMakePresets.json` | 团队共享的 VS2019/VS2022 配置 |
| `Demo` | 演示图片，后续可补充视频 |
| `build` / `build-*` | 本机生成的构建文件，不上传 |
| `Release` | 本机生成的程序、调试信息和着色器副本，不上传 |

修改 C++ 后重新构建即可。如果只修改着色器，C++ 目标可能无需重新链接，此时可手动同步后重新启动程序：

```powershell
cmake -E copy_directory Code/shaders Release/shaders
```

可以自行创建 `CMakeUserPresets.json` 保存个人配置；此文件已被忽略，不上传。原项目所在电脑已有的 `local-vs2019` / `local-debug` 个人预设仍可使用。

通过 Git 克隆的组员，在本地改动已提交或妥善保存后，可以获取远端更新：

```powershell
git pull --ff-only
cmake --preset vs2019-x64
cmake --build --preset vs2019-debug --parallel
```

VS2022 用户将预设名替换为 `vs2022-x64` 和 `vs2022-debug`。若 Git 提示本地改动或分支分歧，请先处理提示，不要强制覆盖文件。

## 6. 常见问题

| 现象 | 处理方法 |
| --- | --- |
| 找不到 `cmake` 或 `git` 命令 | 安装对应工具并加入 PATH，然后重新打开终端 |
| 找不到 VS、C++ 编译器或 Windows SDK | 在 VS Installer 中补装“使用 C++ 的桌面开发”，确认预设版本与已安装 VS 一致 |
| 生成器不匹配，或缓存指向其他人的路径 | 使用新的构建目录重新配置，不要沿用其他电脑的缓存 |
| 着色器文件加载失败 | 检查 exe 旁的 `shaders` 文件夹，重新同步 `Code/shaders` |
| GLFW/OpenGL 初始化失败 | 检查显卡驱动和 OpenGL 3.3 支持；远程桌面或虚拟环境可能影响 OpenGL 上下文创建 |
| 高迭代次数生成缓慢 | 降低 iterations；分枝数量随迭代增长，当前调参会同步重建模型 |
| `APIENTRY` 宏重定义警告 | 本机存在此警告，当前不阻止编译；请区分 warning 与实际 error |

## 7. 项目来源与第三方依赖

本仓库用于课程小组开发，起始工程由石翔宇实现并以打包形式提供，后续改动通过 Git 记录。成员贡献见 [CONTRIBUTIONS.md](CONTRIBUTIONS.md)。本仓库未为原始工程另行声明开源许可证。

保留第三方依赖随附的版权和许可声明：GLFW 的 `Code/include/glfw/LICENSE.md`、Dear ImGui 的 `Code/include/imgui/LICENSE.txt`，以及 GLM、stb 源文件中的许可声明。
