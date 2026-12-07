#include "taskgraph/taskgraph.hpp"
#include "AddNode.hpp"
#include "CastNode.hpp"
#include "DoubleNode.hpp"
#include "IntNode.hpp"
#include "LabelNode.hpp"
#include "Ui.hpp"

#include <filesystem>
#include <string>
#include <utility>

namespace {

// 可执行文件所在目录（argv[0] 解析）；解析失败则退回当前目录。
std::filesystem::path ExecutableDirectory(const char* argv0) {
  std::error_code error;
  std::filesystem::path invoked(argv0 != nullptr ? argv0 : "");
  if (invoked.empty()) {
    return std::filesystem::current_path(error);
  }
  const std::filesystem::path absolute =
      std::filesystem::absolute(invoked, error);
  if (error) {
    return std::filesystem::current_path(error);
  }
  return absolute.parent_path();
}

}  // namespace

int main(int argc, char** argv) {
  tg::Controller project;
  project.registerNodeType<IntNode>(
      "Int", "Math",
      tg::NodeTypeText{"数学",
                       "Outputs a constant integer from the value property.",
                       "把 value 属性作为常量整数输出。", ""});
  project.registerNodeType<AddNode>(
      "Add", "Math",
      tg::NodeTypeText{"数学",
                       "Adds two integer inputs and outputs the sum.",
                       "把两个整数输入相加并输出和。", ""});
  project.registerNodeType<DoubleNode>(
      "Double", "Math",
      tg::NodeTypeText{"数学",
                       "Outputs a double value edited by the factor property.",
                       "把 factor 属性作为 double 值输出。", ""});
  project.registerNodeType<CastNode>(
      "Cast", "Math",
      tg::NodeTypeText{"数学",
                       "Converts a double input to an integer using "
                       "round-to-nearest.",
                       "用四舍五入把 double 输入转换成整数。", ""});
  project.registerNodeType<LabelNode>(
      "Label", "Text",
      tg::NodeTypeText{"文本",
                       "Formats an integer input with text, file, and folder "
                       "properties.",
                       "把整数输入与文本、文件、目录属性组合成字符串。", ""});
  // 示例自定义文案也走同一语言开关。
  tg::ui::RegisterTranslations({{"Custom Monitor", "自定义监视器"},
                                {"Int output", "整数输出"},
                                {"Double output", "双精度输出"}});

  const char* argv0 = argc > 0 ? argv[0] : nullptr;
  const std::filesystem::path exe_dir = ExecutableDirectory(argv0);
  const std::filesystem::path demo_root = exe_dir / "demo-project";
  if (!project.openProject(demo_root)) {
    tg::logError("Open default demo project failed: {}", demo_root.string());
  }

  Ui ui(project, "simple-ui");
  // 示例：注册一个自定义节点值窗口；窗口 chrome 和来源选择由 taskgraph 提供。
  MonitorView values_view;
  values_view.id = "node-values";
  values_view.title = "Custom Monitor";
  values_view.open_on_first_run = false;
  values_view.accepts = [](const tg::NodeData& data) {
    const std::string& id = data.type().id;
    return id == "IntData" || id == "DoubleData";
  };
  values_view.draw = [](const tg::NodeData& data, float, float) {
    if (const auto* int_data = dynamic_cast<const IntData_t*>(&data)) {
      ImGui::TextDisabled("%s", tg::ui::Tr("Int output"));
      ImGui::Text("value: %d", int_data->data());
    } else if (const auto* double_data =
                   dynamic_cast<const DoubleData_t*>(&data)) {
      ImGui::TextDisabled("%s", tg::ui::Tr("Double output"));
      ImGui::Text("factor: %g", double_data->data());
    }
    ImGui::Separator();
    ImGui::TextUnformatted(data.debugSummary().c_str());
  };
  values_view.status = [](const tg::NodeData* data) {
    if (const auto* int_data = dynamic_cast<const IntData_t*>(data)) {
      return "value " + std::to_string(int_data->data());
    }
    if (const auto* double_data = dynamic_cast<const DoubleData_t*>(data)) {
      return "factor " + std::to_string(double_data->data());
    }
    return std::string();
  };
  ui.AddMonitorView(std::move(values_view));
  ui.Run();
  return 0;
}
