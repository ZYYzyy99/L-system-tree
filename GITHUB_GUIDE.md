# 小组 GitHub 协作约定

项目：[L-system-tree](https://github.com/ZYYzyy99/L-system-tree)。

**自己的任务分支开发 → 提交清晰的 commit → 推送分支 → 发起 PR → 审核后合并 main。**

## 1. 在自己的任务分支修改

每项任务从最新 main 创建分支，建议命名为 `feature/姓名缩写-任务` 或 `fix/姓名缩写-问题`。

工作区干净时，例如：

```powershell
git switch main
git pull --ff-only
git switch -c feature/zyy-tree-shape
```

如果已经修改代码但尚未提交，可以先用 `git switch -c feature/zyy-tree-shape` 新建分支并带上当前改动。已有任务分支则继续使用，不必重复创建。

## 2. 提交、推送自己的改动

完成修改并编译验证后，检查并提交本次任务涉及的文件：

```powershell
git status
git diff
git add Code/src/LSystem.cpp Code/include/LSystem.h
git diff --cached
git commit -m "feat(tree): 调整主枝长度与分枝角度"
git push -u origin feature/zyy-tree-shape
```

分支名和文件路径按实际任务替换。后续在同一分支继续修改、提交，使用 `git push` 即可。

## 3. 让 commit 一眼能看懂

一个 commit 表达一项明确改动，说明中写清**改了什么**。建议使用以下形式：

```text
feat(tree): 沿细枝重新分配叶片
fix(shadow): 修复隐藏叶片后的残留投影
docs: 补充分工和效果对比记录
```

- 功能、修复和文档整理尽量分开提交。
- 复杂改动可在提交正文补充原因和验证结果。
- 避免 `update`、`修改代码`、`123` 等无法判断内容的说明。
- 提交前查看 `git diff --cached`，确认只包含本次任务的改动。

## 4. 发起 PR，由组长审核合并

推送后在 GitHub 创建 **Pull Request**，选择 **base：main**，**compare：自己的任务分支**。

PR 说明写清：

- 本次解决什么问题、修改了哪些内容。
- 如何验证，编译和运行结果如何。
- 视觉改动附上前后截图。

由郑源羽汇总检查并合并 main。需要调整时，在原任务分支继续 commit、push，同一个 PR 会自动更新。

## 5. 合并后同步，再开始下一项

PR 合并、工作区干净后：

```powershell
git switch main
git pull --ff-only
```

下一项任务再从最新 main 创建新分支。任务尚未完成而需要同步 main 时，先提交自己的工作，再 `git fetch origin`、`git merge origin/main`，验证后推送。

出现冲突先和相关成员确认最终内容；共同维护的 main 统一通过 PR 合并，避免直接推送或强制覆盖。
