#include "taskgraph/taskgraph.hpp"
#include "AddNode.hpp"
#include "DemoVariableType.hpp"
#include "IntNode.hpp"
#include "LabelNode.hpp"

#include <cstdlib>
#include <iostream>
#include <memory>
#include <utility>

namespace {

constexpr int kFibSeed0 = 0;
constexpr int kFibSeed1 = 1;
constexpr int kExpectedFib6 = 8;
constexpr const char* kFibGraphName = "Fibonacci";

constexpr double kWhileThreshold = 3.0;
constexpr int kWhileStep = 1;
constexpr int kForIterations = 2;
constexpr int kForStep = 10;
constexpr int kExpectedControlFlowValue =
    static_cast<int>(kWhileThreshold) * kWhileStep +
    kForIterations * kForStep;
constexpr int kRepeatRuns = 2;

bool RenameNode(tg::Graph& graph, const std::shared_ptr<tg::Node>& node,
                const char* name) {
  if (!graph.renameNode(node, name)) {
    std::cerr << "failed to rename " << name << '\n';
    return false;
  }
  return true;
}

bool ConnectInt(tg::Graph& graph, const tg::Out<IntData_t>& from,
                const tg::In<IntData_t>& to, const char* label) {
  if (!graph.connect<IntData_t>(from, to)) {
    std::cerr << "failed to connect " << label << '\n';
    return false;
  }
  return true;
}

bool ConnectControl(tg::Graph& graph, const std::shared_ptr<tg::Node>& from,
                    const std::shared_ptr<tg::Node>& to, const char* label) {
  if (!graph.connectControl(from, to)) {
    std::cerr << "failed to connect control " << label << '\n';
    return false;
  }
  return true;
}

bool ConnectControl(tg::Graph& graph, const tg::Node::ExecOut& from,
                    const std::shared_ptr<tg::Node>& to, const char* label) {
  if (!graph.connectControl(from, to)) {
    std::cerr << "failed to connect branch " << label << '\n';
    return false;
  }
  return true;
}

bool ConnectBool(tg::Graph& graph, const tg::Out<tg::BoolData>& from,
                 const tg::In<tg::BoolData>& to, const char* label) {
  if (!graph.connect<tg::BoolData>(from, to)) {
    std::cerr << "failed to connect bool " << label << '\n';
    return false;
  }
  return true;
}

// 按属性名写入原生属性；Compare 的 threshold/operator 没有专门 setter。
bool SetNodeProperty(tg::Node& node, const char* name,
                     tg::PropertyValue value) {
  const auto& properties = node.getProperties();
  for (std::size_t index = 0; index < properties.size(); ++index) {
    if (properties[index] != nullptr && properties[index]->name == name) {
      node.setProperty(static_cast<int>(index), std::move(value));
      return true;
    }
  }
  return false;
}

// 按属性名改 Label 的 title；其它属性保持默认。
bool SetLabelTitle(LabelNode& node, const std::string& title) {
  const auto& properties = node.getProperties();
  for (std::size_t index = 0; index < properties.size(); ++index) {
    if (properties[index] != nullptr &&
        properties[index]->name == LabelNode::kTitleProperty) {
      node.setProperty(static_cast<int>(index), tg::PropertyValue{title});
      return true;
    }
  }
  return false;
}

}  // namespace

int main() {
  tg::Controller project;
  // 变量类型要在建变量表（以及打开工程）之前注册，初值才能反序列化。
  RegisterIntVariableType(project);

  // 图 1：静态斐波那契。fib0=0，fib1=1，后面每一项是前两项之和。
  // 数据边只传值；执行顺序由同方向的控制边给出。
  auto fib_graph = project.createGraph(kFibGraphName);
  auto fib0 = fib_graph->createNode<IntNode>();
  auto fib1 = fib_graph->createNode<IntNode>();
  fib0->setProperty<IntData_t>(fib0->inport.value, kFibSeed0);
  fib1->setProperty<IntData_t>(fib1->inport.value, kFibSeed1);
  auto fib2 = fib_graph->createNode<AddNode>();
  auto fib3 = fib_graph->createNode<AddNode>();
  auto fib4 = fib_graph->createNode<AddNode>();
  auto fib5 = fib_graph->createNode<AddNode>();
  auto fib6 = fib_graph->createNode<AddNode>();
  auto fib_start = fib_graph->createNode<tg::StartNode>();
  if (!RenameNode(*fib_graph, fib0, "fib0") ||
      !RenameNode(*fib_graph, fib1, "fib1") ||
      !RenameNode(*fib_graph, fib2, "fib2") ||
      !RenameNode(*fib_graph, fib3, "fib3") ||
      !RenameNode(*fib_graph, fib4, "fib4") ||
      !RenameNode(*fib_graph, fib5, "fib5") ||
      !RenameNode(*fib_graph, fib6, "fib6") ||
      !RenameNode(*fib_graph, fib_start, "start")) {
    return EXIT_FAILURE;
  }
  if (!ConnectInt(*fib_graph, fib1->outport.out_data, fib2->inport.lhs,
                  "fib1 -> fib2") ||
      !ConnectInt(*fib_graph, fib0->outport.out_data, fib2->inport.rhs,
                  "fib0 -> fib2") ||
      !ConnectInt(*fib_graph, fib2->outport.sum, fib3->inport.lhs,
                  "fib2 -> fib3") ||
      !ConnectInt(*fib_graph, fib1->outport.out_data, fib3->inport.rhs,
                  "fib1 -> fib3") ||
      !ConnectInt(*fib_graph, fib3->outport.sum, fib4->inport.lhs,
                  "fib3 -> fib4") ||
      !ConnectInt(*fib_graph, fib2->outport.sum, fib4->inport.rhs,
                  "fib2 -> fib4") ||
      !ConnectInt(*fib_graph, fib4->outport.sum, fib5->inport.lhs,
                  "fib4 -> fib5") ||
      !ConnectInt(*fib_graph, fib3->outport.sum, fib5->inport.rhs,
                  "fib3 -> fib5") ||
      !ConnectInt(*fib_graph, fib5->outport.sum, fib6->inport.lhs,
                  "fib5 -> fib6") ||
      !ConnectInt(*fib_graph, fib4->outport.sum, fib6->inport.rhs,
                  "fib4 -> fib6")) {
    return EXIT_FAILURE;
  }
  if (!ConnectControl(*fib_graph, fib_start, fib0, "start -> fib0") ||
      !ConnectControl(*fib_graph, fib_start, fib1, "start -> fib1") ||
      !ConnectControl(*fib_graph, fib0, fib2, "fib0 -> fib2") ||
      !ConnectControl(*fib_graph, fib1, fib2, "fib1 -> fib2") ||
      !ConnectControl(*fib_graph, fib1, fib3, "fib1 -> fib3") ||
      !ConnectControl(*fib_graph, fib2, fib3, "fib2 -> fib3") ||
      !ConnectControl(*fib_graph, fib2, fib4, "fib2 -> fib4") ||
      !ConnectControl(*fib_graph, fib3, fib4, "fib3 -> fib4") ||
      !ConnectControl(*fib_graph, fib3, fib5, "fib3 -> fib5") ||
      !ConnectControl(*fib_graph, fib4, fib5, "fib4 -> fib5") ||
      !ConnectControl(*fib_graph, fib4, fib6, "fib4 -> fib6") ||
      !ConnectControl(*fib_graph, fib5, fib6, "fib5 -> fib6")) {
    return EXIT_FAILURE;
  }

  // 图 2：控制流展示。Branch 选入口；WhileLoop 由 Compare 驱动，循环体把
  // acc 加 1 直到不再小于阈值；随后 ForLoop 固定再累加两次。两个循环的
  // Completed 与 Branch 的 else 都汇到最终 Label。Get 是纯数据源。
  auto control_graph = project.createGraph("Control Flow");
  if (!control_graph->addGraphVariable("acc", IntData_t{}.type())) {
    std::cerr << "failed to add variable acc\n";
    return EXIT_FAILURE;
  }
  const tg::VariableTypeInfo* const int_variable =
      project.variableType(IntData_t{}.type().id);
  if (int_variable == nullptr || !int_variable->deserialize) {
    std::cerr << "missing Int variable type\n";
    return EXIT_FAILURE;
  }
  control_graph->setGraphVariableInitial("acc", "0");
  if (!control_graph->setGraphVariableInitialData(
          "acc", int_variable->deserialize("0"))) {
    std::cerr << "failed to set variable initial\n";
    return EXIT_FAILURE;
  }
  auto control_start = control_graph->createNode<tg::StartNode>();
  auto control_branch = control_graph->createNode<tg::BranchNode>();
  auto control_compare =
      control_graph->createNode<tg::Compare<IntData_t>>();
  auto control_while = control_graph->createNode<tg::WhileLoopNode>();
  auto control_while_add = control_graph->createNode<AddNode>();
  auto control_while_set =
      control_graph->createNode<tg::VariableSetNode>();
  auto control_for = control_graph->createNode<tg::ForLoopNode>();
  auto control_for_add = control_graph->createNode<AddNode>();
  auto control_for_set = control_graph->createNode<tg::VariableSetNode>();
  auto control_get = control_graph->createNode<tg::VariableGetNode>();
  auto control_final = control_graph->createNode<tg::VariableGetNode>();
  auto control_show = control_graph->createNode<LabelNode>();
  if (!RenameNode(*control_graph, control_start, "start") ||
      !RenameNode(*control_graph, control_branch, "branch") ||
      !RenameNode(*control_graph, control_compare, "compare") ||
      !RenameNode(*control_graph, control_while, "while_loop") ||
      !RenameNode(*control_graph, control_while_add, "add_while") ||
      !RenameNode(*control_graph, control_while_set, "set_while") ||
      !RenameNode(*control_graph, control_for, "for_loop") ||
      !RenameNode(*control_graph, control_for_add, "add_for") ||
      !RenameNode(*control_graph, control_for_set, "set_for") ||
      !RenameNode(*control_graph, control_get, "get_acc") ||
      !RenameNode(*control_graph, control_final, "final_acc") ||
      !RenameNode(*control_graph, control_show, "show_acc")) {
    return EXIT_FAILURE;
  }
  if (!control_branch->setProperty<tg::BoolData>(
          control_branch->inport.predicate, true) ||
      !SetNodeProperty(*control_compare,
                       tg::Compare<IntData_t>::kThresholdProperty,
                       kWhileThreshold) ||
      !SetNodeProperty(*control_compare,
                       tg::Compare<IntData_t>::kOperatorProperty,
                       tg::Compare<IntData_t>::kOpLess)) {
    std::cerr << "failed to configure branch or compare\n";
    return EXIT_FAILURE;
  }
  control_for->setIterations(kForIterations);
  if (!control_while_add->setProperty<IntData_t>(
          control_while_add->inport.rhs, kWhileStep) ||
      !control_for_add->setProperty<IntData_t>(control_for_add->inport.rhs,
                                               kForStep)) {
    std::cerr << "failed to set loop steps\n";
    return EXIT_FAILURE;
  }
  control_while_set->setVariable("acc");
  control_for_set->setVariable("acc");
  control_get->setVariable("acc");
  control_final->setVariable("acc");
  if (!SetLabelTitle(*control_show, "acc")) {
    std::cerr << "failed to set control flow label title\n";
    return EXIT_FAILURE;
  }
  if (!control_graph->connect(control_get->outputPort(0),
                              control_compare->inputPort(0)) ||
      !control_graph->connect(control_get->outputPort(0),
                              control_while_add->inputPort(0)) ||
      !control_graph->connect(control_get->outputPort(0),
                              control_for_add->inputPort(0)) ||
      !ConnectBool(*control_graph, control_compare->outport.result,
                   control_while->inport.predicate, "compare -> while_loop") ||
      !control_graph->connect(control_while_add->outputPort(0),
                              control_while_set->inputPort(0)) ||
      !control_graph->connect(control_for_add->outputPort(0),
                              control_for_set->inputPort(0)) ||
      !control_graph->connect(control_final->outputPort(0),
                              control_show->inputPort(0))) {
    std::cerr << "failed to connect control flow data\n";
    return EXIT_FAILURE;
  }
  if (!ConnectControl(*control_graph, control_start, control_branch,
                      "start -> branch") ||
      !ConnectControl(*control_graph, control_branch->then_out,
                      control_compare, "branch then -> compare") ||
      !ConnectControl(*control_graph, control_branch->else_out,
                      control_show, "branch else -> show") ||
      !ConnectControl(*control_graph, control_compare, control_while,
                      "compare -> while") ||
      !ConnectControl(*control_graph, control_while->loop_body_out(),
                      control_while_add, "while body -> add") ||
      !ConnectControl(*control_graph, control_while_add, control_while_set,
                      "add_while -> set_while") ||
      !ConnectControl(*control_graph, control_while_set, control_compare,
                      "set_while -> compare") ||
      !ConnectControl(*control_graph, control_while->completed_out(),
                      control_for, "while completed -> for") ||
      !ConnectControl(*control_graph, control_for->loop_body_out(),
                      control_for_add, "for body -> add") ||
      !ConnectControl(*control_graph, control_for_add, control_for_set,
                      "add_for -> set_for") ||
      !ConnectControl(*control_graph, control_for_set, control_for,
                      "set_for -> for") ||
      !ConnectControl(*control_graph, control_for->completed_out(),
                      control_show, "for completed -> show")) {
    std::cerr << "failed to connect control flow control\n";
    return EXIT_FAILURE;
  }

  if (const auto error = project.tryRun(*fib_graph)) {
    std::cerr << *error << '\n';
    return EXIT_FAILURE;
  }
  const auto fib6_value = fib6->outport.sum.nodeData();
  if (fib6_value == nullptr) {
    std::cerr << "no fib6 computed\n";
    return EXIT_FAILURE;
  }
  if (fib6_value->data() != kExpectedFib6) {
    std::cerr << "fib6: " << fib6_value->data() << '\n';
    return EXIT_FAILURE;
  }
  std::cout << "fib6: " << fib6_value->data() << '\n';

  // 连续跑两次：每次 run 都从变量初值 0 开始，最终 Get 应都读到 23。
  for (int run = 0; run < kRepeatRuns; ++run) {
    if (const auto error = project.tryRun(*control_graph)) {
      std::cerr << *error << '\n';
      return EXIT_FAILURE;
    }
    const auto final_data = control_graph->visibleOutput(*control_final, 0);
    const auto typed = std::dynamic_pointer_cast<IntData_t>(final_data);
    if (typed == nullptr) {
      std::cerr << "no control flow value\n";
      return EXIT_FAILURE;
    }
    if (typed->data() != kExpectedControlFlowValue) {
      std::cerr << "control flow value: " << typed->data() << '\n';
      return EXIT_FAILURE;
    }
    std::cout << "control flow (run " << run + 1 << "): " << typed->data()
              << '\n';
    const auto shown = control_show->outport.text.nodeData();
    if (shown == nullptr) {
      std::cerr << "no control flow label output\n";
      return EXIT_FAILURE;
    }
    std::cout << "control flow label (run " << run + 1 << "): "
              << shown->data() << '\n';
  }

  return EXIT_SUCCESS;
}
