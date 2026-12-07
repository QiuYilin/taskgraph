[![vcpkg-windows-2025](https://github.com/QiuYilin/taskgraph/actions/workflows/windows-2025.yml/badge.svg)](https://github.com/QiuYilin/taskgraph/actions/workflows/windows-2025.yml)

[![vcpkg-ubuntu-24.04](https://github.com/QiuYilin/taskgraph/actions/workflows/ubuntu-24.04.yml/badge.svg)](https://github.com/QiuYilin/taskgraph/actions/workflows/ubuntu-24.04.yml)

[![vcpkg-macos-15](https://github.com/QiuYilin/taskgraph/actions/workflows/macos-15.yml/badge.svg)](https://github.com/QiuYilin/taskgraph/actions/workflows/macos-15.yml)

# TaskGraph

A C++17 wrapper around [taskflow](https://github.com/taskflow/taskflow) for data-flow graphs, with an optional workbench built on ImGui or Qt. Its main purpose is to make algorithms that break down into operator pipelines easier to write and debug: every operator is a typed node, an edge is a binding, and the whole pipeline can be edited, inspected and run as a graph.

It can also be seen as an integration of a few awesome C++ projects: taskflow for scheduling, and for the workbench either ImGui (run through Hello ImGui) with imgui-node-editor or Qt with QtNodes.

Taskgraph currently satisfies ANF and acyclic term graphs: a graph is a first-order, single-assignment, acyclic term. An edge is a binding. One `run` computes the term's value.

## Modules

| Path | Target | Contents |
| --- | --- | --- |
| `core/` | `taskgraph::Core` | `Controller`, `Graph`, `Node`, node data, project I/O and logging; no UI dependencies. |
| `ui/model/` | `taskgraph::UiModel` | Header-only, backend-neutral state shared by both workbenches: session, themes, explorer/edits/clipboard logic, node catalog, path dialog. |
| `ui/imgui/` | `taskgraph::Ui` | ImGui workbench on Hello ImGui: docking plus an imgui-node-editor canvas. |
| `ui/qt/` | `taskgraph::Ui` | Qt workbench: Qt 6 widgets, a QtNodes canvas, and a Qt-Advanced-Docking-System shell. |
| `examples/` | — | `simple-core`, `simple-ui` (ImGui), `simple-qt` (Qt). |
| `tests/` | — | `core/` (gtest), `ui/` (gtest, ImGui only), `qt/` (QtTest). |

Only one workbench is built at a time; `TASKGRAPH_UI` selects it.

Core logging conventions (levels, categories, automatic node logs, threading) are in [docs/logging.md](docs/logging.md).

# Dependencies

C++17. Prefer [vcpkg](https://github.com/microsoft/vcpkg). Taskflow must be **3.11.0** (last release that builds as C++17); take it from the personal registry [QiuYilin/vcpkg-registry](https://github.com/QiuYilin/vcpkg-registry).

## Classic mode

Copy the `registries` entry from [`.github/manifest/vcpkg-configuration.json`](.github/manifest/vcpkg-configuration.json) into `vcpkg-configuration.json` at the vcpkg root. Add `default-registry` and set its `baseline` to the commit of that vcpkg checkout. `taskflow` resolves from the personal registry; other ports stay on that checkout.

Base (core and core tests):

```
vcpkg install taskflow spdlog nlohmann-json gtest
```

`TASKGRAPH_UI=imgui` (the default) additionally needs:

```
vcpkg install imgui[glfw-binding,opengl3-binding,docking-experimental] opengl imgui-node-editor hello-imgui[glfw-binding,opengl3-binding] portable-file-dialogs
```

`TASKGRAPH_UI=qt` additionally needs:

```
vcpkg install qtbase qtnodeeditor qt-advanced-docking-system portable-file-dialogs
```

## Manifest mode

Use [`.github/manifest/vcpkg.json`](.github/manifest/vcpkg.json) and [`.github/manifest/vcpkg-configuration.json`](.github/manifest/vcpkg-configuration.json). `TASKGRAPH_UI` adds the matching `ui-imgui` or `ui-qt` vcpkg feature; `BUILD_EXAMPLES` only controls whether the examples are built.

# Build

On Windows, `CMakePresets.json` provides `imgui` and `qt` configure presets (Visual Studio 2026, vcpkg at `C:\vcpkg`) plus `imgui-debug`, `imgui-release`, `qt-debug` and `qt-release` build presets:

```
cmake --preset imgui
cmake --build --preset imgui-debug
```

Use `--preset qt` / `--build --preset qt-debug` for the Qt workbench. Elsewhere, configure directly:

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake -DTASKGRAPH_UI=imgui
cmake --build build --config Release
```

| Option | Values | Default | Meaning |
| --- | --- | --- | --- |
| `TASKGRAPH_UI` | `imgui`, `qt`, `none` | `imgui` | Workbench backend; `none` builds core only. |
| `BUILD_EXAMPLES` | `ON` / `OFF` | `ON` | Build `simple-core` and the matching `simple-ui` or `simple-qt`. |
| `BUILD_TESTING` | `ON` / `OFF` | `ON` | Build the tests that match the backend. |
| `TASKGRAPH_BUILD_DOCS` | `ON` / `OFF` | `OFF` | Add the `doc` target; `ON` requires Doxygen and fails configure without it. |

Executables land in `bin/<config>/` under the build directory (`out/build/<preset>/bin/<config>/` when using the presets). On Windows the Qt example runs `windeployqt` after linking, so Qt DLLs and the platform plugin sit next to the executable.

## Install (find_package)

`cmake --install <build> --prefix <prefix>` installs the package; consume it with:

```
find_package(taskgraph CONFIG REQUIRED COMPONENTS Core Ui)
target_link_libraries(app PRIVATE taskgraph::Ui)
```

Installed headers are flat: `#include <Ui.hpp>`, `#include <WorkbenchParts.hpp>`, `#include <ThemeStyle.hpp>` (Core stays `#include <taskgraph/...>`). Do not add `Ui` / `UiModel` subdirectories to the include path; `taskgraph::Ui` exports them. `tests/install/` is a minimal consumer that CI builds against the installed package.

# Tests

```
ctest --test-dir build -C Debug --output-on-failure
```

`tests/core` runs with any backend. `tests/ui` (gtest) is built only for `TASKGRAPH_UI=imgui`; `tests/qt` (QtTest) is built only for `qt`, and ctest runs those headless with `QT_QPA_PLATFORM=offscreen`. CI builds the ImGui backend on windows-2025, ubuntu-24.04 and macos-15.

# Usage

## core

Build a graph with `tg::Controller` / `tg::Graph`, connect ports by caption names (`outport.out_data`, `inport.lhs`, …) and the data type (`connect<IntData_t>`), and `run`. A handwritten literal uses `setProperty<IntData_t>(input, value)`, naming the data type the same way as `connect`. It writes that input, disconnects incoming edges, and shows the slot as a property. Assigning to `inport` does not compile. A setting that is not an input yet is a `Prop<T>`, written with the same `setProperty`. No window required; pair core with another UI if you prefer. `addNode` ignores a node that already belongs to a graph. `connect` rejects a second source on the same input and any edge that would close a cycle. Data edges between the same two nodes share one schedule edge, removed with the last of those data edges. The editor and saved projects still call the runtime `connect` on port pointers; a mismatched `DataT` in handwritten code does not compile.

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

0.3.0 adds `double` property values and `PropertyHints` (`editor`, `min`/`max`/`step`/`decimals`, enum `choices`, `is_project_path`); `registerNodeType<NodeT>(caption, category)` groups the palette and node menu by category; and `Node::refreshPortTypes()` lets a node change its port types from a property (incompatible edges are dropped). Project files are version 3 and still load v1/v2. The CMake install package works with `find_package(taskgraph COMPONENTS Core Ui)`: `taskgraph::Ui` exports the flat Ui/UiModel header roots, and CI builds a minimal consumer against the installed package.

0.5.0 moves the ImGui workbench onto Hello ImGui and adds the editor features built on it. `tg::NodeTypeText` registers a localized category, English/Chinese description and documentation URL; the workbench switches **English / 中文** at runtime and stores the choice in `session.json` (`ui_language`), shipping `NotoSansSC-Regular.otf` (OFL) under `ui/imgui/assets/fonts` (call `taskgraph_ui_copy_assets(target)` to copy `assets/` next to the executable). Downstream apps extend the switch with `tg::ui::RegisterTranslations({{"English", "中文"}})` and show strings through `tg::ui::Tr`; see [docs/node-description-i18n.md](docs/node-description-i18n.md). The secondary sidebar gains a **Description** tab with **Open Documentation**, the activity bar gains an editable **Node Catalog** stored in the per-app config directory, node kinds accept description overrides (`node_type_descriptions.json`), and nodes carry per-node notes saved in the project. Project files are version 4 and still load v1/v2/v3. The Qt workbench aligns **Show Type Names** with ImGui.

## core + ui

Same `tg::Controller`: register kinds and open a project on **core**, then wrap with `Ui` and `Run()` for the workbench. Two backends share the same core and models; the interaction details for both are in [`docs/ui.md`](docs/ui.md). Run in the workbench only starts the current graph and returns to the event loop. `tryRun` still waits until that graph finishes. A graph that is still running cannot be edited; other graphs can run at the same time. The next paint shows a node's output in Monitor once that node's task returns.

`Ui` takes an optional application name as its second constructor argument; it selects the per-app user-config directory for `session.json` and the Node Catalog. It defaults to `taskgraph`; the examples pass `simple-ui` / `simple-qt`, and downstream apps should pass their own product name instead of sharing example data.

![simple-ui example (ImGui build)](docs/images/simple-ui.png)

### ImGui build

The default backend: a docking workbench on Hello ImGui with an activity bar, Explorer/Search, a user-editable Node Catalog, per-kind and per-node notes, an imgui-node-editor canvas, the Properties table, the Output panel, and the Dark / Light themes. Its dependencies are lightweight — Hello ImGui, imgui, imgui-node-editor, and GLFW/OpenGL — so it does not pull in a full widget toolkit like the Qt build. They are also permissively licensed (MIT/zlib/OFL), so there is no LGPL/GPL obligation or commercial Qt license to work around.

```
#include "taskgraph/taskgraph.hpp"
#include "AddNode.hpp"
#include "IntNode.hpp"
#include "Ui.hpp"
int main() {
    tg::Controller project;
    project.registerNodeType<IntNode>();
    project.registerNodeType<AddNode>();
    project.openProject(/* demo-project next to the executable */);
    Ui ui(project);
    ui.Run();
    return 0;
}
```

### Qt build

`TASKGRAPH_UI=qt`. A `QMainWindow` with Qt-Advanced-Docking-System docks and a QtNodes canvas; the program owns the `QApplication` and event loop. The Qt frontend is not covered by CI (CI only builds and tests the ImGui backend); it is verified locally and may contain issues.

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
    project.openProject(/* demo-project next to the executable */);
    Ui ui(project);
    ui.Run();
    return app.exec();
}
```

![simple-qt example (Qt build)](docs/images/simple-qt.png)

### Why two UI backends

One reason for writing two is to show that the core is not tied to any UI framework: `taskgraph::Core` has no UI dependency, and both backends are just observers over the same models. ImGui's immediate mode makes UI code easy to keep refining with AI: the frame is rebuilt from the current state every time, so a change stays local and shows up at once. The Qt build follows model/view, and the latest QtNodes supports MVD. With that separation, AI can implement and extend the UI very quickly. For reuse, the ImGui frontend runs on Hello ImGui and uses specs and adapters over native `ImGui::Begin` windows (panels, monitors, and view windows) and a native tab bar for editor tabs. Qt uses object-oriented MVD (model / view / delegate) for the workbench, and ADS docks for Monitor windows.
