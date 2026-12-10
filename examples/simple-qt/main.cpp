#include "taskgraph/taskgraph.hpp"
#include "DemoSetup.hpp"
#include "IntNode.hpp"
#include "Ui.hpp"

#include <QApplication>

#include <string>
#include <utility>

int main(int argc, char** argv) {
  QApplication app(argc, argv);

  tg::Controller project;
  simple::RegisterDemoNodes(project);
  simple::OpenDemoProject(project, argc > 0 ? argv[0] : nullptr);

  Ui ui(project, "simple-qt");
  // 示例：注册一个自定义节点值窗口；窗口和来源选择由 taskgraph 提供。
  MonitorView values_view;
  values_view.id = "node-values";
  values_view.title = "Custom Monitor";
  values_view.open_on_first_run = false;
  values_view.accepts = [](const tg::NodeData& data) {
    const std::string& id = data.type().id;
    return id == "IntData" || id == "StringData";
  };
  values_view.text = [](const tg::NodeData& data) {
    std::string body;
    if (const auto* int_data = dynamic_cast<const IntData_t*>(&data)) {
      body += "Int output\nvalue: ";
      body += std::to_string(int_data->data());
    } else if (const auto* text_data =
                   dynamic_cast<const StringData_t*>(&data)) {
      body += "Text output\n";
      body += text_data->data();
    }
    if (!body.empty()) {
      body += '\n';
    }
    body += data.debugSummary();
    return body;
  };
  values_view.status = [](const tg::NodeData* data) {
    if (const auto* int_data = dynamic_cast<const IntData_t*>(data)) {
      return "value " + std::to_string(int_data->data());
    }
    if (const auto* text_data = dynamic_cast<const StringData_t*>(data)) {
      return text_data->data();
    }
    return std::string();
  };
  ui.AddMonitorView(std::move(values_view));
  ui.Run();
  return app.exec();
}
