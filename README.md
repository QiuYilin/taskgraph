[![vcpkg-windows-2025](https://github.com/QiuYilin/taskgraph/actions/workflows/windows-2025.yml/badge.svg)](https://github.com/QiuYilin/taskgraph/actions/workflows/windows-2025.yml)

[![vcpkg-ubuntu-24.04](https://github.com/QiuYilin/taskgraph/actions/workflows/ubuntu-24.04.yml/badge.svg)](https://github.com/QiuYilin/taskgraph/actions/workflows/ubuntu-24.04.yml)

[![vcpkg-macos-15](https://github.com/QiuYilin/taskgraph/actions/workflows/macos-15.yml/badge.svg)](https://github.com/QiuYilin/taskgraph/actions/workflows/macos-15.yml)

# TaskGraph

A C++17 wrapper around [taskflow](https://github.com/taskflow/taskflow) for data-flow graphs, with optional ImGui and Qt workbenches. Operators are typed nodes, edges are bindings, and a pipeline can be edited, inspected and run as a graph.

Data edges only carry values. Control edges drive execution through taskflow's own primitives: Start, branch and loop nodes become condition tasks, and Strong/Weak edges become dependencies. Every runnable graph has one `StartNode`.

## Capabilities

- **Data flow** — typed nodes, single-assignment inputs, acyclic data edges, properties with hints, port/property switching.
- **Control flow** — Start, branch, loops and predicates, lowered faithfully to native taskflow.
- **Projects** — graph variables, node and graph notes, control-edge strengths.
- **Workbenches** — ImGui on Hello ImGui with English/中文, and a Qt subset; both edit control edges.
- **Packaging** — `find_package(taskgraph COMPONENTS Core Ui)` with flat `Ui` headers and an install consumer in CI.

Details: [UI](docs/ui.md), [logging](docs/logging.md), [node descriptions and language switching](docs/node-description-i18n.md).

## Modules

| Path | Target | Contents |
| --- | --- | --- |
| `core/` | `taskgraph::Core` | `Controller`, `Graph`, `Node`, node data, project I/O and logging; no UI dependencies. |
| `ui/model/` | `taskgraph::UiModel` | Header-only, backend-neutral state shared by both workbenches. |
| `ui/imgui/` | `taskgraph::Ui` | ImGui workbench on Hello ImGui: docking plus an imgui-node-editor canvas. |
| `ui/qt/` | `taskgraph::Ui` | Qt workbench: Qt 6 widgets, a QtNodes canvas, and a Qt-Advanced-Docking-System shell. |
| `examples/` | — | `simple-core`, `simple-ui` (ImGui), `simple-qt` (Qt). |
| `tests/` | — | `core/` (gtest), `ui/` (gtest, ImGui only), `qt/` (QtTest). |

Only one workbench is built at a time; `TASKGRAPH_UI` selects it.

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

Build a graph with `tg::Controller` / `tg::Graph`: connect typed ports with `connect<DataT>`, write literals with `setProperty<DataT>`, add execution order with `connectControl`, then `run`. A runnable graph needs exactly one `tg::StartNode`; `prepareRun` checks control paths and strengths before lowering. Control nodes live in `taskgraph/ControlFlow.hpp`. No window is required.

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

## core + ui

Register kinds and open a project on core, then wrap with `Ui` and call `Run()`. Run starts the current graph and returns to the event loop; `tryRun` waits for it. `Ui`'s optional second argument is the per-app config name (default `taskgraph`; the examples use `simple-ui` / `simple-qt`).

![simple-ui example (ImGui build)](docs/images/simple-ui.png)

### ImGui build

Default backend: a docking workbench on Hello ImGui (activity bar, Explorer/Search, Node Catalog, Properties + Description panes, Output, Monitor, Variables, Dark/Light, English/中文) with an imgui-node-editor canvas. Dependencies are lightweight and permissively licensed (MIT/zlib/OFL). Canvas wire routing is constrained by `imgui-node-editor` and will be revisited when that library reaches 0.10.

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

`TASKGRAPH_UI=qt`: `QMainWindow` with Qt-Advanced-Docking-System docks and a QtNodes canvas. The canvas edits control edges; the Variables panel and other ImGui-only features are missing. Qt is verified locally, not in CI.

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

`taskgraph::Core` has no UI dependency; both frontends observe the same models. ImGui's immediate mode keeps UI changes local and quick to iterate; Qt uses model/view/delegate and ADS docks.
