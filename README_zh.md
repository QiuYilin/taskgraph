[![vcpkg-windows-2025](https://github.com/QiuYilin/taskgraph/actions/workflows/windows-2025.yml/badge.svg)](https://github.com/QiuYilin/taskgraph/actions/workflows/windows-2025.yml)

[![vcpkg-ubuntu-24.04](https://github.com/QiuYilin/taskgraph/actions/workflows/ubuntu-24.04.yml/badge.svg)](https://github.com/QiuYilin/taskgraph/actions/workflows/ubuntu-24.04.yml)

[![vcpkg-macos-15](https://github.com/QiuYilin/taskgraph/actions/workflows/macos-15.yml/badge.svg)](https://github.com/QiuYilin/taskgraph/actions/workflows/macos-15.yml)

# taskgraph

对 [taskflow](https://github.com/taskflow/taskflow) 的 C++17 包装，面向数据流图，并可选提供 ImGui 或 Qt 工作台。算子是带类型的节点，边是绑定，整条流水线可以当作一张图来编辑、检查和运行。

数据边只传值。控制边通过 taskflow 原生能力决定执行顺序：Start、分支和循环节点变成条件任务，Strong/Weak 边变成依赖。每张可运行图有一个 `StartNode`。

## 功能

- **数据流** — 节点带类型，输入单赋值，数据边无环；属性 hint 与端口/属性切换。
- **控制流** — Start、分支、循环、谓词，忠实 lower 到 taskflow 原生实现。
- **工程** — 图级变量、节点与图备注、控制边强度。
- **工作台** — ImGui（Hello ImGui，English / 中文）与 Qt 子集，都能编辑控制边。
- **安装** — `find_package(taskgraph COMPONENTS Core Ui)`，平铺 `Ui` 头目录，CI 安装消费。

细节见 [界面](docs/ui.md)、[日志](docs/logging.md)、[节点说明与语言切换](docs/node-description-i18n.md)。

## 模块

| 路径 | 目标 | 内容 |
| --- | --- | --- |
| `core/` | `taskgraph::Core` | `Controller`、`Graph`、`Node`、节点数据、工程读写和日志；不依赖 UI。 |
| `core/http/` | `taskgraph::HttpService` | 监听 `127.0.0.1` 的本地 HTTP 服务（`GET /api/health`、`GET /api/node-types`）；`TASKGRAPH_BUILD_HTTP_SERVICE=ON` 时构建。 |
| `ui/model/` | `taskgraph::UiModel` | 只含头文件、与后端无关的共享状态。 |
| `ui/imgui/` | `taskgraph::Ui` | 基于 Hello ImGui 的 ImGui 工作台：停靠加 imgui-node-editor 画布。 |
| `ui/qt/` | `taskgraph::Ui` | Qt 工作台：Qt 6 控件、QtNodes 画布、Qt-Advanced-Docking-System 外壳。 |
| `examples/` | — | `simple-core`、`simple-ui`（ImGui）、`simple-qt`（Qt）、`http-v0`（HTTP，可选）。 |
| `tests/` | — | `core/`（gtest）、`ui/`（gtest，仅 ImGui）、`qt/`（QtTest）。 |

同一时间只构建一个工作台，由 `TASKGRAPH_UI` 选择。

# 依赖

C++17。推荐用 [vcpkg](https://github.com/microsoft/vcpkg)。Taskflow 须为 **3.11.0**（最后一个可按 C++17 编译的版本），请用个人注册表 [QiuYilin/vcpkg-registry](https://github.com/QiuYilin/vcpkg-registry)。

## 全局模式

把 [`.github/manifest/vcpkg-configuration.json`](.github/manifest/vcpkg-configuration.json) 里的 `registries` 放进 vcpkg 根目录的 `vcpkg-configuration.json`，并补上 `default-registry`，把它的 `baseline` 写成这份 vcpkg 检出的提交。`taskflow` 从个人注册表解析，其余端口仍来自这份检出。

基础（core 与 core 测试）：

```
vcpkg install taskflow spdlog nlohmann-json gtest
```

`TASKGRAPH_UI=imgui`（默认）另需：

```
vcpkg install imgui[glfw-binding,opengl3-binding,docking-experimental] opengl imgui-node-editor hello-imgui[glfw-binding,opengl3-binding] portable-file-dialogs
```

`TASKGRAPH_UI=qt` 另需：

```
vcpkg install qtbase qtnodeeditor qt-advanced-docking-system portable-file-dialogs
```

`TASKGRAPH_BUILD_HTTP_SERVICE=ON` 另需：

```
vcpkg install crow:x64-windows
```

## 清单模式

使用 [`.github/manifest/vcpkg.json`](.github/manifest/vcpkg.json) 和 [`.github/manifest/vcpkg-configuration.json`](.github/manifest/vcpkg-configuration.json)。`TASKGRAPH_UI` 会加上对应的 `ui-imgui` 或 `ui-qt` 特性；`TASKGRAPH_BUILD_HTTP_SERVICE=ON` 会加上 `http` 特性（Crow）；`BUILD_EXAMPLES` 只决定是否构建示例。

# 构建

Windows 上用 `CMakePresets.json` 里的 `imgui` / `qt` / `http` 配置预设（Visual Studio 2026，vcpkg 在 `C:\vcpkg`），以及 `imgui-debug`、`imgui-release`、`qt-debug`、`qt-release`、`http-debug`、`http-release` 构建预设：

```
cmake --preset imgui
cmake --build --preset imgui-debug
```

Qt 工作台换成 `--preset qt` / `--build --preset qt-debug`。`http` 预设不构建工作台（`TASKGRAPH_UI=none`、`TASKGRAPH_BUILD_HTTP_SERVICE=ON`），用于构建 core + HTTP 示例：

```
cmake --preset http
cmake --build --preset http-release --target tg-http-v0
```

可执行文件在 `out/build/http/bin/Release/tg-http-v0.exe`。其它平台直接配置：

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake -DTASKGRAPH_UI=imgui
cmake --build build --config Release
```

| 选项 | 取值 | 默认 | 含义 |
| --- | --- | --- | --- |
| `TASKGRAPH_UI` | `imgui`、`qt`、`none` | `imgui` | 工作台后端；`none` 只构建 core。 |
| `TASKGRAPH_BUILD_HTTP_SERVICE` | `ON` / `OFF` | `OFF` | 构建本地 HTTP 服务（`taskgraph::HttpService`）和 `tg-http-v0`；`ON` 需要 Crow（vcpkg 特性 `http`）。 |
| `BUILD_EXAMPLES` | `ON` / `OFF` | `ON` | 构建 `simple-core`、对应的 `simple-ui` 或 `simple-qt`，开启 HTTP 时还构建 `tg-http-v0`。 |
| `BUILD_TESTING` | `ON` / `OFF` | `ON` | 构建与后端匹配的测试。 |
| `TASKGRAPH_BUILD_DOCS` | `ON` / `OFF` | `OFF` | 增加 `doc` 目标；`ON` 时必须有 Doxygen，找不到会直接配置失败。 |

可执行文件在构建目录的 `bin/<config>/`（用预设时是 `out/build/<preset>/bin/<config>/`）。Windows 上 Qt 示例链接后会跑 `windeployqt`，Qt DLL 和平台插件就在 exe 旁。

## 安装（find_package）

`cmake --install <build> --prefix <prefix>` 安装到前缀后，按已安装的包消费：

```
find_package(taskgraph CONFIG REQUIRED COMPONENTS Core Ui)
target_link_libraries(app PRIVATE taskgraph::Ui)
```

安装后的头是平铺的：`#include <Ui.hpp>`、`#include <WorkbenchParts.hpp>`、`#include <ThemeStyle.hpp>`（Core 仍是 `#include <taskgraph/...>`）。不要把 `Ui` / `UiModel` 子目录手动加到 include 路径，`taskgraph::Ui` 会导出它们。`tests/install/` 是 CI 用来验证安装包的最小消费工程。

# 测试

```
ctest --test-dir build -C Debug --output-on-failure
```

`tests/core` 在任何后端下都跑。`tests/ui`（gtest）只在 `TASKGRAPH_UI=imgui` 时编译；`tests/qt`（QtTest）只在 `qt` 时编译，ctest 用 `QT_QPA_PLATFORM=offscreen` 无界面运行。CI 在 windows-2025、ubuntu-24.04、macos-15 上构建 ImGui 后端。

# 用法

## core

用 `tg::Controller` / `tg::Graph` 建图：`connect<DataT>` 连端口，`setProperty<DataT>` 写字面量，`connectControl` 加执行顺序，最后 `run`。可运行图恰好一个 `tg::StartNode`；`prepareRun` 在 lower 前校验控制路径与强度。控制节点在 `taskgraph/ControlFlow.hpp`。不需要窗口。

```
#include "taskgraph/taskgraph.hpp"
#include "AddNode.hpp"
#include "IntNode.hpp"
#include <iostream>
#include <memory>
int main() {
    tg::Controller project;
    auto graph = project.createGraph();
    auto node1 = graph->createNode<IntNode>();
    node1->setProperty<IntData_t>(node1->inport.value, 1);
    auto node2 = graph->createNode<IntNode>();
    node2->setProperty<IntData_t>(node2->inport.value, 2);
    auto node3 = graph->createNode<AddNode>();
    graph->connect<IntData_t>(node1->outport.out_data, node3->inport.lhs);
    graph->connect<IntData_t>(node2->outport.out_data, node3->inport.rhs);
    graph->connectControl(node1, node3);
    graph->connectControl(node2, node3);
    if (const auto error = project.tryRun(*graph)) {
        std::cerr << *error << '\n';
        return 1;
    }
    const auto sum = node3->outport.sum.nodeData();
    if (sum == nullptr) {
        return 1;
    }
    std::cout << sum->data() << '\n';
    return 0;
}
```

## core + http（V0）

开启 `TASKGRAPH_BUILD_HTTP_SERVICE=ON` 后，`tg-http-v0` 在 `127.0.0.1:<port>`（默认 `8787`）提供只读节点类型接口。启动后用 curl 查询：

```powershell
.\out\build\http\bin\Release\tg-http-v0.exe --port 8787
curl.exe -sS -i http://127.0.0.1:8787/api/health
curl.exe -sS -i http://127.0.0.1:8787/api/node-types
```

`GET /api/health` 返回 `{"ok":true}`；`GET /api/node-types` 返回 `{"nodeTypes":[{"typeId":"...","caption":"...","category":"..."}]}`。V0 服务只监听 `127.0.0.1`，不做鉴权、HTTPS、CORS、静态文件、项目读写或 `POST /api/run`。

## core + ui

在 core 上登记种类并打开工程，再套上 `Ui` 调用 `Run()`。Run 只启动当前图并立刻返回事件循环；`tryRun` 会等到结束。`Ui` 的第二个构造参数是应用名（默认 `taskgraph`，示例用 `simple-ui` / `simple-qt`）。

![simple-ui 示例界面（imgui 版）](docs/images/simple-ui.png)

### ImGui 版

默认后端：基于 Hello ImGui 的停靠工作台（活动栏、Explorer/Search、Node Catalog、Properties + Description 上下两块、Output、Monitor、Variables、Dark/Light、English / 中文），画布用 imgui-node-editor。依赖轻量且为宽松许可证（MIT/zlib/OFL）。画布连线走向受 `imgui-node-editor` 限制，等该库更新到 0.10 后再调整。

```
#include "taskgraph/taskgraph.hpp"
#include "AddNode.hpp"
#include "IntNode.hpp"
#include "Ui.hpp"
int main() {
    tg::Controller project;
    project.registerNodeType<IntNode>();
    project.registerNodeType<AddNode>();
    project.openProject(/* 可执行文件旁的 demo-project 副本 */);
    Ui ui(project);
    ui.Run();
    return 0;
}
```

### Qt 版

`TASKGRAPH_UI=qt`：`QMainWindow` 配 Qt-Advanced-Docking-System 停靠和 QtNodes 画布。画布可编辑控制边；Variables 面板及其余 ImGui 专属功能尚未接入。Qt 仅在本地验证，不进 CI。

```
#include "taskgraph/taskgraph.hpp"
#include "AddNode.hpp"
#include "IntNode.hpp"
#include "Ui.hpp"
#include <QApplication>
int main(int argc, char** argv) {
    QApplication app(argc, argv);
    tg::Controller project;
    project.registerNodeType<IntNode>();
    project.registerNodeType<AddNode>();
    project.openProject(/* 可执行文件旁的 demo-project 副本 */);
    Ui ui(project);
    ui.Run();
    return app.exec();
}
```

![simple-qt 示例界面（Qt 版）](docs/images/simple-qt.png)

### 为什么写两套 UI

`taskgraph::Core` 不依赖 UI，两个前端都只是同一份模型上的观察者。ImGui 的立即模式让改动集中、迭代快；Qt 用 model/view/delegate 和 ADS 停靠。
