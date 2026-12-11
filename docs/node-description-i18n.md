# 节点说明与界面语言

本文给下游应用说明 0.5.0 的节点种类文本、节点说明界面、ImGui 中英文切换、翻译注册，以及中文字体资源与 CMake 接线。界面交互本身见 [`ui.md`](ui.md)；这里只写下游要用的接口、默认行为和限制。

这些能力只在 **ImGui 版**生效。Qt 版仍显示英文，也不读取本页的说明文本与语言状态，差异见文末「Qt 版」。

## 节点种类元数据

节点种类在 core 的注册表里登记。`tg::NodeTypeText` 是登记时附带的展示文本，四个字段都是 `std::string`：

| 字段 | 用途 | 为空时 |
| --- | --- | --- |
| `category_zh` | 中文分类显示名 | 回退到 `category` |
| `description_en` | 英文界面的 Quick Pick 与 Properties 页签的 Description 节 | 回退到 `description_zh` |
| `description_zh` | 中文界面的 Quick Pick 与 Properties 页签的 Description 节 | 回退到 `description_en` |
| `documentation_url` | 完整 URL，可带 `#anchor` | 不显示 **Open Documentation** |

说明文本按当前语言选择：中文界面优先 `description_zh`，英文界面优先 `description_en`；首选为空时使用另一种语言；两种都为空时显示 **No description available**。

`tg::NodeTypeText` 是聚合体，按声明顺序初始化：`category_zh`、`description_en`、`description_zh`、`documentation_url`。漏写中间的字段会静默错位，字段多时建议先建对象再逐个赋值：

```cpp
tg::Controller project;
tg::NodeTypeText text;
text.category_zh = "数学";
text.description_en = "Adds two integers.";
text.description_zh = "把两个整数相加。";
text.documentation_url = "https://example.com/nodes#add";
project.registerNodeType<MyNode>("My Node", "Math", text);
```

两种等价的注册方式：

```cpp
#include "taskgraph/taskgraph.hpp"

#include <memory>

tg::Controller project;

project.registerNodeType<MyNode>(
    "My Node", "Math",
    tg::NodeTypeText{"数学", "Adds two integers.", "把两个整数相加。",
                     "https://example.com/nodes#add"});

project.registerNodeType(
    "MyNode", [] { return std::make_shared<MyNode>(); }, "My Node", "Math",
    tg::NodeTypeText{"数学", "Adds two integers.", "把两个整数相加。",
                     "https://example.com/nodes#add"});
```

`MyNode` 是已定义的 `tg::Node` 子类，需要默认可构造，并提供 `static constexpr const char* kTypeId = "MyNode"`；上面的两段是二选一。重注册本身是允许的（行为见下），但示例里不要把这两段当两步连着执行。

- 同一个 `type_id` 重注册会更新工厂、`caption`、`category` 和 `text`，`nodeTypes()` 里的下标与顺序保持不变。
- `type_id` 与 `category` 是稳定键；`caption` 是列表显示名。三者都不走翻译，切换语言时不会变化。
- 需要本地化的是 `category_zh` 与两个 description。
- `documentation_url` 是完整 URL，不是工程相对路径；`#anchor` 原样交给系统浏览器。

## 说明出现在哪里

**Quick Pick / Node Catalog**：节点种类列表里悬停某一行时，在列表/弹窗右侧弹**浮动预览**（右侧放不下翻左）：标题是 caption、元信息是 `typeId · 分类`、正文是当前语言说明；不带文档链接。过滤同时匹配 caption 和当前语言的分类名；分类标题用当前语言的分类名，没有 `category_zh` 时仍显示 `category`。鼠标离开列表行或关闭列表即隐藏。说明为空时不弹。

**辅助侧栏的 Description 窗格**：辅助侧栏分上下两块，**Properties** 在上（约 60%）、**Description** 在下（约 40%），默认都显示，View 分别开关。Description 跟随当前选中的节点，显示该节点种类的 caption、`typeId`、分类、说明；`documentation_url` 非空时多一个 **Open Documentation**，用系统浏览器打开。选中图时显示图名大标题 + `Graph · 1 node` / `Graph · N nodes`（中文都是 `图 · N 个节点`），下面跟 **Note**；选中连线时显示无选中提示。选中变化只更新内容，不自动切换窗格；节点右键菜单不再提供 **Show Description**。没有选中任何对象时显示 `Select a node or graph to inspect.`。

选中的节点种类已从注册表移除时，按 `typeId` 查不到说明，Description 窗格显示 **Unknown node kind**。

**属性说明**：Properties 属性表里，每个属性行可以有作者声明的双语说明。悬停属性名时弹同一个**右侧浮动预览**（Properties 在屏幕右缘时翻到左侧）：标题是属性名、元信息是类型、正文是当前语言说明；没有说明不弹，值编辑器上不弹。说明跟节点种类说明同一套逻辑，由节点/库作者在代码里写，不进工程存档：

- 原生属性：在 `tg::PropertyHints::text`（`tg::PropertyText`）里写 `description_en` / `description_zh`，随 `addProperty` 一起声明。
- 输入槽属性：覆盖 `Node::fixedPortDescription(PortType, unsigned int)` 返回 `tg::PropertyText`，`ensureInputBindings()` 会把它写进该输入槽属性的 `hints.text`。
- 语言选择：中文优先 `description_zh`、空则回退 `description_en`；英文相反；两边都空返回空（`tg::ui::PropertyDescriptionText`）。
- 不做用户覆盖；节点说明的 My Catalog **Edit Description** 覆盖不扩展到属性。

## 语言切换与翻译

`tg::ui` 的接口随 Ui 组件头暴露，`Ui.hpp` 已包含 `I18n.hpp`、`NodeHelp.hpp`。

| 接口 | 行为 |
| --- | --- |
| `tg::ui::Language` | `English` / `Chinese` |
| `tg::ui::CurrentLanguage()` | 当前语言；未切换时为 `English` |
| `tg::ui::SetLanguage(Language)` | 只改全局状态，不写会话 |
| `Ui::SetLanguage(Language)` | 运行期切换；会话已加载时写入 `session.json` |
| `Ui::Language()` | 读取当前语言 |
| `tg::ui::LanguageId(Language)` | 返回 `"en"` / `"zh"` |
| `tg::ui::LanguageFromId(std::string_view)` | 返回 `std::optional<Language>`；未知 id 返回 `nullopt` |
| `tg::ui::LanguageLabel(Language)` | 返回 `"English"` / `"中文"` |
| `tg::ui::Tr(const char*)` | 返回 `const char*`，适合字面量 |
| `tg::ui::Tr(std::string_view)` | 返回 `std::string`，适合动态字符串 |
| `tg::ui::RegisterTranslations(std::initializer_list<Translation>)` | 登记英文到中文的映射 |

`Translation` 有两个 `std::string_view` 字段：`english` 与 `chinese`。后注册覆盖先注册，也允许覆盖内置表。

```cpp
tg::ui::RegisterTranslations({
    {"Custom Monitor", "自定义监视器"},
    {"My Panel", "我的面板"},
});

ImGui::TextUnformatted(tg::ui::Tr("My Panel"));
ImGui::TextDisabled("%s", tg::ui::Tr(some_dynamic_title).c_str());
```

`Tr` 在任何语言下都接受英文原文作为 key。中文界面查不到 key 时原样返回英文；英文界面直接返回原文，不查表。

动态字符串要小心临时对象：

```cpp
// 错：临时 std::string 在语句结束时销毁，指针悬垂。
const char* panel_title = tg::ui::Tr(some_dynamic_title).c_str();
ImGui::TextUnformatted(panel_title);

// 对：先存 std::string，再在需要时取 .c_str()。
const std::string panel_title = tg::ui::Tr(some_dynamic_title);
ImGui::TextUnformatted(panel_title.c_str());
```

同一条表达式里直接把 `Tr(std::string_view)` 的结果交给 ImGui 的 `%s` 参数是安全的，临时对象活到整条语句结束；一旦把 `.c_str()` 存成指针就会悬垂。

使用规则：

- 语言状态只允许 UI 线程读写。
- 翻译表是全局的，在 `Ui` 构造后、`Ui::Run()` 前注册即可。
- 不要翻译命令 id、`typeId`、`caption` 或快捷键 When 条件的原文；把模型里的稳定键和界面上的显示名分开。
- 自绘 ImGui 控件的稳定 ID 仍用 `##id` / `###stable_id`，只翻译可见文本。
- 自定义窗口标题用 `tg::ui::LocalizedWindowName(visible_title, stable_id)`。只有 `Tr(visible_title) == stable_id` 时不追加 `###`；其余情况都得到 `可见名###stable_id`。所以英文下 `PropertiesWindowName()` 返回 `Properties`、`CanvasWindowName()` 返回 `Canvas`，而 `ProjectWindowName()` 返回 `Nodes###Project`。
- 内置窗口名可直接用 `ProjectWindowName()`、`CanvasWindowName()`、`PropertiesWindowName()`、`OutputWindowName()`、`StatusBarWindowName()`、`ActivityBarWindowName()`。
- `ViewWindow::title` 与 `MonitorView::title` 的可见部分由 taskgraph 在显示时走 `Tr`，窗口名再走 `LocalizedWindowName`；下游给这些 title 登记翻译即可，`id` 保持稳定、不要翻译。
- `session.json` 的 `ui_language` 存 `"en"` / `"zh"`，启动时恢复。

已知限制：在 `Ui::Run()` 之前调用 `Ui::SetLanguage`，会被启动时从 session 恢复的语言覆盖。不要用它设置首次默认语言；首次语言以已有 session 或运行期在 **Preferences > Language** 里的切换为准。

## 字体资源与 CMake

Ui 的 assets 里带 `fonts/NotoSansSC-Regular.otf`（OFL）和 `fonts/OFL.txt`。`taskgraph_ui_copy_assets(target)` 把整个 `assets/` 复制到目标可执行文件旁的 `assets/`；在目标创建之后调用。

源码树消费：

```cmake
add_executable(my_app ...)
target_link_libraries(my_app PRIVATE taskgraph::Core taskgraph::Ui)
taskgraph_ui_copy_assets(my_app)
```

安装包消费：

```cmake
find_package(taskgraph CONFIG REQUIRED COMPONENTS Core Ui)

add_executable(my_app ...)
target_link_libraries(my_app PRIVATE taskgraph::Core taskgraph::Ui)
taskgraph_ui_copy_assets(my_app)
```

- 源码构建的来源是 `ui/imgui/assets`；安装包的来源是包内 `share/taskgraph/assets`。两边函数同名，安装包在 `find_package` 后即可直接调用。
- 字体随 Ui 组件交付，许可证为 OFL；不要删除 `OFL.txt`。
- 没有复制字体时只记一条 warning，英文界面正常，中文可能缺字。

## 最小接入示例

顺序是：登记节点种类与文本，登记下游翻译，构造 `Ui`，再 `Run()`。

```cpp
#include "taskgraph/taskgraph.hpp"
#include "Ui.hpp"

#include <memory>

int main() {
  tg::Controller project;
  project.registerNodeType<MyNode>(
      "My Node", "Math",
      tg::NodeTypeText{"数学", "Adds two integers.", "把两个整数相加。",
                       "https://example.com/nodes#add"});

  tg::ui::RegisterTranslations({
      {"Custom Monitor", "自定义监视器"},
      {"My Panel", "我的面板"},
  });

  Ui ui(project);
  ui.Run();
  return 0;
}
```

运行期用 **Preferences > Language** 在 **English** 与 **中文** 之间切换，或者在 UI 回调里调用 `ui.SetLanguage(tg::ui::Language::Chinese)`。两者都会立即重画并写入会话；不要在 `Run()` 之前调用它设置首次语言。

### Qt 版

`NodeTypeText` 仍会登记进 core 的注册表，但 Qt 界面只用 `caption` 和 `category` 分组，不读 `category_zh`、两个 description 或 `documentation_url`。Qt 版也没有语言菜单，界面仍为英文；`ui_language` 主要供 ImGui 前端使用。

## 可选辅助接口

`NodeHelp.hpp` 里有三个只读函数，下游自定义面板可以复用：

| 接口 | 返回 |
| --- | --- |
| `tg::ui::FindNodeType(controller, type_id)` | `const tg::NodeTypeInfo*`；找不到返回 `nullptr` |
| `tg::ui::NodeCategoryLabel(kind)` | 当前语言的分类名 `std::string_view` |
| `tg::ui::NodeDescriptionText(kind)` | 当前语言的说明 `std::string_view`；两种语言都空时为空 |

它们只读注册表，不复制数据。`FindNodeType` 的指针指向 `nodeTypes()` 的内部存储，`NodeCategoryLabel` / `NodeDescriptionText` 的视图也指向注册表里的字符串；不要在 `registerNodeType` 之后继续缓存这些指针或视图。
