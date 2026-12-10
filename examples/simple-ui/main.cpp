#include "taskgraph/taskgraph.hpp"
#include "DemoSetup.hpp"
#include "IntNode.hpp"
#include "Ui.hpp"

#include <string>
#include <utility>

int main(int argc, char** argv) {
  tg::Controller project;
  simple::RegisterDemoNodes(project);
  // 示例自定义文案也走同一语言开关。
  tg::ui::RegisterTranslations({{"Custom Monitor", "自定义监视器"},
                                {"Int output", "整数输出"},
                                {"Text output", "文本输出"}});
  simple::OpenDemoProject(project, argc > 0 ? argv[0] : nullptr);

  Ui ui(project, "simple-ui");
  // 示例：给 Int 变量类型注册初值编辑器；其它类型由应用按需注册。
  ui.RegisterVariableInitialEditor("IntData", [](std::string& text) {
    int value = 0;
    try {
      value = std::stoi(text);
    } catch (...) {
      value = 0;
    }
    if (ImGui::InputInt("##var-initial", &value, 0)) {
      text = std::to_string(value);
    }
  });
  // 示例：注册一个自定义节点值窗口；窗口 chrome 和来源选择由 taskgraph 提供。
  MonitorView values_view;
  values_view.id = "node-values";
  values_view.title = "Custom Monitor";
  values_view.open_on_first_run = false;
  values_view.accepts = [](const tg::NodeData& data) {
    const std::string& id = data.type().id;
    return id == "IntData" || id == "StringData";
  };
  values_view.draw = [](const tg::NodeData& data, float, float) {
    if (const auto* int_data = dynamic_cast<const IntData_t*>(&data)) {
      ImGui::TextDisabled("%s", tg::ui::Tr("Int output"));
      ImGui::Text("value: %d", int_data->data());
    } else if (const auto* text_data =
                   dynamic_cast<const StringData_t*>(&data)) {
      ImGui::TextDisabled("%s", tg::ui::Tr("Text output"));
      ImGui::TextWrapped("%s", text_data->data().c_str());
    }
    ImGui::Separator();
    ImGui::TextUnformatted(data.debugSummary().c_str());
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
  return 0;
}
