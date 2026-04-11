# MTodo

一个置顶、磨砂透明的桌面今日待办小窗，对接 [KodBox](https://github.com/kalcaddle/kodbox) 项目任务，并支持本地快速待办。

## 特性

- **今日视图 + 日期导航** — 自动过滤 KodBox 任务到当天，按开始时间 / 优先级排序；可前后翻日查看
- **逾期追踪** — 远程和本地逾期任务合并到列表顶部，红色加粗标注，状态栏显示逾期数量
- **磨砂透明窗口** — Windows 11 DWM Acrylic 毛玻璃效果，永远置顶；Ubuntu 下使用不透明 fallback
- **亮色 / 暗色 / 跟随系统** — 集中式 Theme 配色系统，设置里 ComboBox 切换，支持跟随系统主题
- **彩色计数角标** — 根据最高优先级自动变色（红 / 橙 / 绿 / 灰）
- **本地快速待办** — 下方输入框回车即建，支持中文自然语言解析时间（"明天下午3点开会"）
- **AI 解析** — 可选 DeepSeek API 进行自然语言智能解析，失败时自动 fallback 到本地解析器
- **任务勾选** — 勾选 KodBox 任务会通过 `plugin/project/taskEdit` 同步到服务端，失败自动回滚 UI 状态
- **到点提醒** — 任务开始时间到达时弹出磨砂 Toast 提醒，支持完成 / 稍后 10 分 / 打开操作
- **边缘吸附 + 鼠标感应自动隐藏** — 拖到屏幕左 / 右 / 上边缘自动吸附，鼠标离开后滑出隐藏为小药丸，鼠标悬浮上去自动展开
- **手动缩小模式** — 顶部箭头按钮缩成小药丸，双击还原
- **跨屏幕移动时保持物理像素不变** — 避免在不同 DPI 显示器之间来回拖动时窗口突然缩放
- **后端接口抽象** — `ITodoBackend` 接口层，方便后续接入 CalDAV / 其他系统
- **Windows 打包** — 基于 `windeployqt` 的 `package` 目标，一键生成 `MTodo-<version>-win64.zip`

## 系统要求

- Windows 10 / 11（DWM Acrylic 毛玻璃 + 圆角）
- Ubuntu / Linux（不透明 fallback，跟随系统主题检测基于 QPalette）
- Qt 6.5+（建议 6.8），使用 `Qt6::Widgets` + `Qt6::Network`
- MinGW 或 MSVC 任一均可；打包脚本默认 MinGW

## 构建

```bash
# 配置
cmake -S . -B build -G Ninja ^
  -DCMAKE_BUILD_TYPE=Release ^
  -DCMAKE_PREFIX_PATH=C:/Qt/6.8.0/mingw_64

# 编译
cmake --build build

# 打包（生成 build/MTodo-0.4.0-win64.zip）
cmake --build build --target package
```

> 如果你的 Qt 装在别的目录，`CMakeLists.txt` 顶部有个默认 fallback 路径 `C:/Qt/6.8.0/mingw_64`，替换成你的位置即可，或通过 `-DCMAKE_PREFIX_PATH=…` 注入。

## 首次配置

首次启动会自动弹出设置窗口并创建配置文件 `~/.mtodo/config.json`：

```json
{
  "backend": "kodbox",
  "baseUrl": "https://your-kodbox-host",
  "username": "...",
  "password": "...",
  "refreshSeconds": 300,
  "themeMode": "system"
}
```

`themeMode` 可选 `"dark"` / `"light"` / `"system"`（跟随系统）。密码和 DeepSeek API Key 以混淆形式存储。

填好后保存即可连接服务。修改后无需重启：设置窗口点 **确定** 会自动重建后端并刷新。

## 交互

| 操作 | 行为 |
|---|---|
| 拖动窗口 | 按住窗体空白处拖动；拖到屏幕边缘 20 px 内自动吸附 |
| 吸附后鼠标移出 | 500 ms 后自动收起为边缘小药丸 |
| 吸附后鼠标悬浮小药丸 | 自动展开 |
| 点击 ≡ | 弹出菜单：立即刷新 / 设置… / 关于… / 退出 |
| 点击 ⤡ | 手动收起为小药丸 |
| 双击小药丸 | 还原窗口 |
| 勾选任务 | KodBox 任务异步写回服务端；本地任务写入 `local.json` |
| 回车（本地输入框） | 创建今天的本地待办（支持自然语言时间） |
| Ctrl+Enter | 使用 DeepSeek AI 解析输入 |
| `×`（本地条目） | 永久删除本地待办 |
| 日期左右箭头 | 切换查看日期；点击日期标签回到今天 |
| 拖动边缘 | 改变窗口大小（四角不可调整） |

## 目录结构

```
MTodo/
├── CMakeLists.txt
├── main.cpp                       — 入口、全局 QSS、字体
├── src/
│   ├── TodoWidget.{h,cpp}         — 主窗口：列表、日期导航、逾期合并、主题切换
│   ├── TodoRepository.{h,cpp}     — 数据层：拥有后端指针、文件监听、缓存
│   ├── TodoRowWidget.{h,cpp}      — 单条待办行组件、优先级配色
│   ├── FramelessController.{h,cpp}— 无边框窗口：拖动、缩放、吸附、动画
│   ├── ReminderService.{h,cpp}    — 到点提醒服务：轮询、免打扰、Toast 管理
│   ├── ReminderToast.{h,cpp}      — 磨砂提醒弹窗
│   ├── QuickAddService.{h,cpp}    — 快速添加：本地解析 + AI fallback
│   ├── QuickAddParser.{h,cpp}     — 中文自然语言时间解析
│   ├── DeepSeekClient.{h,cpp}     — DeepSeek API 客户端
│   ├── SettingsDialog.{h,cpp}     — 磨砂设置对话框
│   ├── AboutDialog.{h,cpp}        — 关于对话框
│   ├── Config.{h,cpp}             — ~/.mtodo/config.json 读写
│   ├── Theme.h                    — 集中式亮/暗配色 token
│   ├── SurfacePainter.h           — 磨砂面板共用绘制
│   ├── FrostedMenu.h              — 磨砂右键菜单
│   ├── IconFactory.{h,cpp}        — SVG 图标工厂
│   ├── AppIcon.{h,cpp}            — 多分辨率应用图标
│   ├── ITodoBackend.h             — 后端抽象接口
│   ├── KodBoxBackend.{h,cpp}      — KodBox 实现（login / taskListSelf / taskEdit）
│   ├── LocalTodoStore.{h,cpp}     — 本地 JSON 存储
│   ├── TodoItem.h                 — DTO
│   └── WindowBlurHelper.{h,cpp}   — Windows DWM 毛玻璃 / 圆角 API 封装
```

## 后端抽象

```cpp
class ITodoBackend : public QObject {
public:
    virtual void fetchTodosForDate(const QDate &date, FetchCallback cb) = 0;
    virtual void setTaskDone(const QString &id, bool done, SetDoneCallback cb);
};
```

要接入新的日程后台：

1. 继承 `ITodoBackend`，实现 `fetchTodosForDate` 返回 `QList<TodoItem>`；
2. 如果你的后台支持状态更新，重写 `setTaskDone`；
3. 在 `main.cpp::createBackend` 里加一个分支；
4. 在 `SettingsDialog::buildUi` 的 `backendCombo_` 里加一个 `addItem` 以及对应的 `QStackedWidget` 页。

## 数据文件

所有用户数据都放在 `~/.mtodo/`：

| 文件 | 用途 |
|---|---|
| `config.json` | 后台连接、刷新间隔、主题模式（dark/light/system）、DeepSeek Key |
| `local.json` | 本地快速待办（包含 `id / name / date / createdAt / done / doneAt`） |
| `notified.json` | 已提醒过的任务 id，按日期分组，3 天后自动清理 |

## 鸣谢

- 磨砂窗口实现参考了 [MPaste](../MPaste) 的 `WindowBlurHelper`
- KodBox HTTP 接口形态参考了 [KodBox_CalDAV](../KodBox_CalDAV) 与 [TencentMeeting_KodBox](../TencentMeeting_KodBox)
