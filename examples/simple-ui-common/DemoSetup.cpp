#include "DemoSetup.hpp"

#include "AddNode.hpp"
#include "DemoVariableType.hpp"
#include "IntNode.hpp"
#include "LabelNode.hpp"
#include "taskgraph/taskgraph.hpp"

#include <filesystem>

namespace {

constexpr const char* kDemoProjectDirName = "demo-project";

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

namespace simple {

void RegisterDemoNodes(tg::Controller& project) {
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
  project.registerNodeType<LabelNode>(
      "Label", "Text",
      tg::NodeTypeText{"文本",
                       "Formats an integer input with text, file, and folder "
                       "properties.",
                       "把整数输入与文本、文件、目录属性组合成字符串。", ""});
  project.registerNodeType<tg::StartNode>(
      "Start", "Flow",
      tg::NodeTypeText{"流程", "Entry point that starts a loop.",
                       "循环的显式入口。", ""});
  project.registerNodeType<tg::BranchNode>(
      "Branch", "Flow",
      tg::NodeTypeText{"流程",
                       "Chooses the then or else branch from a bool predicate.",
                       "按 bool 谓词选择 then 或 else 分支。", ""});
  project.registerNodeType<tg::ForLoopNode>(
      "For Loop", "Flow",
      tg::NodeTypeText{"流程",
                       "Counts iterations and outputs Loop Body or Completed.",
                       "按 iterations 计数并输出 Loop Body 或 Completed。", ""});
  project.registerNodeType<tg::WhileLoopNode>(
      "While Loop", "Flow",
      tg::NodeTypeText{"流程",
                       "Repeats Loop Body while the condition stays true.",
                       "condition 为真时重复 Loop Body。", ""});
  project.registerNodeType<tg::Compare<IntData_t>>(
      "Compare", "Flow",
      tg::NodeTypeText{"流程",
                       "Compares an integer input with a threshold and outputs "
                       "a bool.",
                       "把整数输入与 threshold 比较，输出 bool。", ""});
  project.registerNodeType<tg::VariableGetNode>(
      "Variable Get", "Variables",
      tg::NodeTypeText{"变量", "Reads a graph variable as a pure data source.",
                       "作为纯数据源读取图级变量。", ""});
  project.registerNodeType<tg::VariableSetNode>(
      "Variable Set", "Variables",
      tg::NodeTypeText{"变量", "Writes its input to a graph variable.",
                       "把输入写入图级变量。", ""});
  // 示例只注册 Int 变量类型；点云/图像等类型由下游应用注册。
  RegisterIntVariableType(project);
}

void OpenDemoProject(tg::Controller& project, const char* argv0) {
  const std::filesystem::path demo_root =
      ExecutableDirectory(argv0) / kDemoProjectDirName;
  if (!project.openProject(demo_root)) {
    tg::logError("Open default demo project failed: {}", demo_root.string());
  }
}

}  // namespace simple
