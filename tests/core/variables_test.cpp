// core 测试：图级变量表与通用 Get/Set。
// - 变量类型注册与查找。
// - 变量表增删改、唯一名、引用阻止删除、改名同步引用、改类型刷新端口。
// - prepareRun 用初值重建运行期存储；连续 run 的累加结果一致。
// - 纯 Get 不 lower、没有控制边，纯数据源发出的数据边跳过控制路径检查。
// - 未定义变量、只读无初值、类型不符在运行前报错。
// - 工程保存/加载变量表；未知类型拒绝打开。

#include "taskgraph/ControlFlow.hpp"
#include "taskgraph/Controller.hpp"
#include "taskgraph/Error.hpp"
#include "taskgraph/Graph.hpp"
#include "taskgraph/Node.hpp"
#include "taskgraph/NodeData.hpp"
#include "taskgraph/ProjectFormat.hpp"
#include "taskgraph/VariableNodes.hpp"
#include "taskgraph/VariableTypeInfo.hpp"

#include <gtest/gtest.h>

#include <filesystem>
#include <memory>
#include <string>
#include <utility>

namespace {

constexpr char kIntId[] = "IntData";
constexpr char kIntName[] = "Int";
using TestIntData = tg::NodeData_<int, kIntId, kIntName>;

constexpr char kDoubleId[] = "DoubleData";
constexpr char kDoubleName[] = "Double";
using TestDoubleData = tg::NodeData_<double, kDoubleId, kDoubleName>;

constexpr int kIterations = 5;
constexpr int kStep = 1;
constexpr int kExpectedAccumulated = kIterations * kStep;

tg::VariableTypeInfo MakeIntTypeInfo() {
  tg::VariableTypeInfo info;
  info.type = TestIntData{}.type();
  info.caption = "Int";
  info.create_default = [] { return std::make_shared<TestIntData>(0); };
  info.serialize = [](const tg::NodeData& data) {
    const auto* const typed = dynamic_cast<const TestIntData*>(&data);
    return typed != nullptr ? std::to_string(typed->data()) : std::string{};
  };
  info.deserialize = [](const std::string& text)
      -> std::shared_ptr<tg::NodeData> {
    try {
      return std::make_shared<TestIntData>(std::stoi(text));
    } catch (...) {
      return nullptr;
    }
  };
  return info;
}

// 单输入单输出：sum = lhs + rhs 属性。
class VarAddNode : public tg::Node {
 public:
  static constexpr const char* kTypeId = "VarAddNode";
  static constexpr unsigned int kInLhs = 0;
  static constexpr unsigned int kOutSum = 0;
  static constexpr const char* kRhsProperty = "rhs";

  struct InPort {
    tg::In<TestIntData> lhs;
  };
  struct OutPort {
    tg::Out<TestIntData> sum;
  };

  VarAddNode()
      : inport{tg::In<TestIntData>{this, kInLhs}},
        outport{tg::Out<TestIntData>{this, kOutSum}} {
    setTypeId(kTypeId);
    _rhs = addProperty(kRhsProperty, 1);
  }

  unsigned int nFixedPorts(tg::PortType port_type) const override {
    return port_type == tg::PortType::In || port_type == tg::PortType::Out
               ? 1u
               : 0u;
  }

  tg::NodeDataType fixedDataType(tg::PortType,
                                 unsigned int) const override {
    return TestIntData{}.type();
  }

  const char* fixedPortId(tg::PortType port_type,
                          unsigned int) const override {
    return port_type == tg::PortType::In ? "lhs" : "sum";
  }

  const char* fixedPortCaption(tg::PortType port_type,
                               unsigned int index) const override {
    return fixedPortId(port_type, index);
  }

  void compute() override {
    const auto data = _in.lock();
    if (data == nullptr) {
      throw tg::NodeError("VarAddNode input has no data");
    }
    const auto typed = std::dynamic_pointer_cast<TestIntData>(data);
    if (typed == nullptr) {
      throw tg::NodeError("VarAddNode input expects IntData");
    }
    _out = std::make_shared<TestIntData>(typed->data() +
                                         std::get<int>(_rhs->value));
  }

  void onSetInPortData(unsigned int index,
                       std::shared_ptr<tg::NodeData> data) override {
    if (index == kInLhs) {
      _in = std::move(data);
    }
  }

  std::shared_ptr<tg::NodeData> getOutPortData(unsigned int index) override {
    return index == kOutSum ? _out : nullptr;
  }

  void set_step(int step) { _rhs->value = step; }

  InPort inport;
  OutPort outport;

 private:
  std::shared_ptr<Property> _rhs;
  std::weak_ptr<tg::NodeData> _in;
  std::shared_ptr<tg::NodeData> _out;
};

// 单输入节点：只为观察纯数据源是否按时 pull 到值。
class VarSinkNode : public tg::Node {
 public:
  static constexpr const char* kTypeId = "VarSinkNode";

  struct InPort {
    tg::In<TestIntData> value;
  };

  VarSinkNode() : inport{tg::In<TestIntData>{this, 0}} { setTypeId(kTypeId); }

  unsigned int nFixedPorts(tg::PortType port_type) const override {
    return port_type == tg::PortType::In ? 1u : 0u;
  }

  tg::NodeDataType fixedDataType(tg::PortType,
                                 unsigned int) const override {
    return TestIntData{}.type();
  }

  const char* fixedPortId(tg::PortType port_type,
                          unsigned int) const override {
    return port_type == tg::PortType::In ? "value" : "";
  }

  const char* fixedPortCaption(tg::PortType port_type,
                               unsigned int index) const override {
    return fixedPortId(port_type, index);
  }

  void compute() override {
    const auto data = _in.lock();
    if (data == nullptr) {
      throw tg::NodeError("VarSinkNode input has no data");
    }
    const auto typed = std::dynamic_pointer_cast<TestIntData>(data);
    if (typed == nullptr) {
      throw tg::NodeError("VarSinkNode input expects IntData");
    }
    _value = typed->data();
  }

  void onSetInPortData(unsigned int,
                       std::shared_ptr<tg::NodeData> data) override {
    _in = std::move(data);
  }

  std::shared_ptr<tg::NodeData> getOutPortData(unsigned int) override {
    return nullptr;
  }

  int value() const { return _value; }

  InPort inport;

 private:
  int _value = 0;
  std::weak_ptr<tg::NodeData> _in;
};

struct AccumulateGraph {
  std::shared_ptr<tg::Graph> graph;
  std::shared_ptr<tg::Node> final_get;
};

AccumulateGraph BuildAccumulate(tg::Controller& controller, int iterations,
                                int step, int initial) {
  AccumulateGraph built;
  built.graph = controller.createGraph("Accumulate");
  built.graph->addGraphVariable("acc", TestIntData{}.type());
  built.graph->setGraphVariableInitial("acc", std::to_string(initial));
  built.graph->setGraphVariableInitialData(
      "acc", std::make_shared<TestIntData>(initial));

  auto start = built.graph->createNode<tg::StartNode>();
  auto condition = built.graph->createNode<tg::ForLoopNode>();
  condition->setIterations(iterations);
  auto add = built.graph->createNode<VarAddNode>();
  add->set_step(step);
  auto set = built.graph->createNode<tg::VariableSetNode>();
  set->setVariable("acc");
  auto get = built.graph->createNode<tg::VariableGetNode>();
  get->setVariable("acc");
  built.final_get = built.graph->createNode<tg::VariableGetNode>();
  std::static_pointer_cast<tg::VariableGetNode>(built.final_get)
      ->setVariable("acc");

  EXPECT_TRUE(built.graph->connect(get->outputPort(0), add->inputPort(0)));
  EXPECT_TRUE(built.graph->connect(add->outputPort(0), set->inputPort(0)));
  EXPECT_TRUE(built.graph->connectControl(start, condition));
  EXPECT_TRUE(built.graph->connectControl(condition->then_out, add));
  EXPECT_TRUE(built.graph->connectControl(add, set));
  EXPECT_TRUE(built.graph->connectControl(set, condition));
  return built;
}

std::filesystem::path TempProject(const std::string& name) {
  const std::filesystem::path root =
      std::filesystem::temp_directory_path() / name;
  std::error_code error;
  std::filesystem::remove_all(root, error);
  return root;
}

}  // namespace

TEST(Variables, RegisterAndLookupType) {
  tg::Controller controller;
  controller.registerVariableType(MakeIntTypeInfo());
  ASSERT_NE(controller.variableType("IntData"), nullptr);
  EXPECT_EQ(controller.variableType("IntData")->caption, "Int");
  EXPECT_EQ(controller.variableType("DoubleData"), nullptr);

  tg::VariableTypeInfo replaced = MakeIntTypeInfo();
  replaced.caption = "Integer";
  controller.registerVariableType(std::move(replaced));
  ASSERT_EQ(controller.variableTypes().size(), 1u);
  EXPECT_EQ(controller.variableType("IntData")->caption, "Integer");
}

TEST(Variables, TableOperationsSyncReferences) {
  tg::Controller controller;
  auto graph = controller.createGraph("G");
  EXPECT_TRUE(graph->addGraphVariable("acc", TestIntData{}.type()));
  EXPECT_FALSE(graph->addGraphVariable("acc", TestIntData{}.type()));
  EXPECT_FALSE(graph->addGraphVariable("", TestIntData{}.type()));
  EXPECT_FALSE(graph->addGraphVariable("emptyType", tg::NodeDataType{}));

  EXPECT_TRUE(graph->setGraphVariableInitialData(
      "acc", std::make_shared<TestIntData>(3)));
  auto get = graph->createNode<tg::VariableGetNode>();
  get->setVariable("acc");
  EXPECT_TRUE(graph->isGraphVariableReferenced("acc"));
  EXPECT_FALSE(graph->removeGraphVariable("acc"));

  EXPECT_TRUE(graph->renameGraphVariable("acc", "total"));
  EXPECT_EQ(get->variableName(), std::string("total"));
  EXPECT_NE(graph->findGraphVariable("total"), nullptr);
  EXPECT_EQ(graph->findGraphVariable("acc"), nullptr);
  EXPECT_TRUE(graph->renameGraphVariable("total", "total"));

  tg::NodeDataType double_type;
  double_type.id = kDoubleId;
  double_type.name = kDoubleName;
  EXPECT_TRUE(graph->setGraphVariableType("total", double_type));
  ASSERT_NE(get->outputPort(0), nullptr);
  EXPECT_EQ(get->outputPort(0)->data_type.id, kDoubleId);
  // 换类型后旧初值的解析结果必须清掉，且只能写入新类型的数据。
  ASSERT_NE(graph->findGraphVariable("total"), nullptr);
  EXPECT_EQ(graph->findGraphVariable("total")->initial_data, nullptr);
  EXPECT_FALSE(graph->setGraphVariableInitialData(
      "total", std::make_shared<TestIntData>(1)));
  EXPECT_TRUE(graph->setGraphVariableInitialData(
      "total", std::make_shared<TestDoubleData>(1.0)));

  graph->removeNode(get);
  EXPECT_FALSE(graph->isGraphVariableReferenced("total"));
  EXPECT_TRUE(graph->removeGraphVariable("total"));
  EXPECT_TRUE(graph->graphVariables().empty());
}

TEST(Variables, InitialDataMustMatchType) {
  tg::Controller controller;
  auto graph = controller.createGraph("G");
  ASSERT_TRUE(graph->addGraphVariable("acc", TestIntData{}.type()));
  EXPECT_TRUE(
      graph->setGraphVariableInitialData("acc", std::make_shared<TestIntData>(3)));
  EXPECT_FALSE(graph->setGraphVariableInitialData(
      "acc", std::make_shared<TestDoubleData>(3.0)));
}

TEST(Variables, AccumulateRunsFromInitialEveryTime) {
  tg::Controller controller;
  AccumulateGraph built = BuildAccumulate(controller, kIterations, kStep, 0);
  for (int run = 0; run < 2; ++run) {
    ASSERT_FALSE(controller.tryRun(*built.graph));
    const auto output = built.graph->visibleOutput(*built.final_get, 0);
    const auto typed = std::dynamic_pointer_cast<TestIntData>(output);
    ASSERT_NE(typed, nullptr) << "run " << run;
    EXPECT_EQ(typed->data(), kExpectedAccumulated) << "run " << run;
  }
}

TEST(Variables, ReadOnlyWithoutInitialRejected) {
  tg::Controller controller;
  auto graph = controller.createGraph("G");
  ASSERT_TRUE(graph->addGraphVariable("acc", TestIntData{}.type()));
  auto get = graph->createNode<tg::VariableGetNode>();
  get->setVariable("acc");
  const auto error = controller.tryRun(*graph);
  ASSERT_TRUE(error.has_value());
  EXPECT_NE(error->find("read-only"), std::string::npos) << *error;
}

TEST(Variables, UndefinedVariableRejected) {
  tg::Controller controller;
  auto graph = controller.createGraph("G");
  auto get = graph->createNode<tg::VariableGetNode>();
  get->setVariable("missing");
  const auto error = controller.tryRun(*graph);
  ASSERT_TRUE(error.has_value());
  EXPECT_NE(error->find("undefined variable"), std::string::npos) << *error;
}

TEST(Variables, PureSourceRejectsControlEdges) {
  tg::Controller controller;
  auto graph = controller.createGraph("G");
  ASSERT_TRUE(graph->addGraphVariable("acc", TestIntData{}.type()));
  auto start = graph->createNode<tg::StartNode>();
  auto get = graph->createNode<tg::VariableGetNode>();
  get->setVariable("acc");
  EXPECT_FALSE(graph->connectControl(start, get));
  EXPECT_FALSE(graph->canConnectControl(start.get(), get.get(), 0));
}

TEST(Variables, PureSourceFeedsDataWithoutControlPath) {
  tg::Controller controller;
  auto graph = controller.createGraph("G");
  ASSERT_TRUE(graph->addGraphVariable("acc", TestIntData{}.type()));
  ASSERT_TRUE(graph->setGraphVariableInitial("acc", "7"));
  ASSERT_TRUE(graph->setGraphVariableInitialData(
      "acc", std::make_shared<TestIntData>(7)));
  auto get = graph->createNode<tg::VariableGetNode>();
  get->setVariable("acc");
  auto sink = graph->createNode<VarSinkNode>();
  auto start = graph->createNode<tg::StartNode>();
  ASSERT_TRUE(graph->connect(get->outputPort(0), sink->inputPort(0)));
  ASSERT_TRUE(graph->connectControl(start, sink));

  ASSERT_FALSE(controller.tryRun(*graph));
  EXPECT_EQ(sink->value(), 7);
  // 纯数据源不建 task，dump 里不应出现它的 identifier。
  EXPECT_EQ(graph->dump().find(get->getName()), std::string::npos);
}

TEST(Variables, LastWriterWinsInControlOrder) {
  tg::Controller controller;
  auto graph = controller.createGraph("G");
  const auto add_int_variable = [&graph](const std::string& name, int value) {
    EXPECT_TRUE(graph->addGraphVariable(name, TestIntData{}.type()));
    EXPECT_TRUE(graph->setGraphVariableInitial(name, std::to_string(value)));
    EXPECT_TRUE(graph->setGraphVariableInitialData(
        name, std::make_shared<TestIntData>(value)));
  };
  add_int_variable("acc", 0);
  add_int_variable("one", 1);
  add_int_variable("two", 2);

  auto start = graph->createNode<tg::StartNode>();
  auto set_a = graph->createNode<tg::VariableSetNode>();
  set_a->setVariable("acc");
  auto set_b = graph->createNode<tg::VariableSetNode>();
  set_b->setVariable("acc");
  auto get_one = graph->createNode<tg::VariableGetNode>();
  get_one->setVariable("one");
  auto get_two = graph->createNode<tg::VariableGetNode>();
  get_two->setVariable("two");
  auto final_get = graph->createNode<tg::VariableGetNode>();
  final_get->setVariable("acc");

  ASSERT_TRUE(graph->connect(get_one->outputPort(0), set_a->inputPort(0)));
  ASSERT_TRUE(graph->connect(get_two->outputPort(0), set_b->inputPort(0)));
  ASSERT_TRUE(graph->connectControl(start, set_a));
  ASSERT_TRUE(graph->connectControl(set_a, set_b));

  ASSERT_FALSE(controller.tryRun(*graph));
  const auto output = graph->visibleOutput(*final_get, 0);
  const auto typed = std::dynamic_pointer_cast<TestIntData>(output);
  ASSERT_NE(typed, nullptr);
  EXPECT_EQ(typed->data(), 2);
}

TEST(Variables, ProjectRoundtripKeepsVariables) {
  const std::filesystem::path root = TempProject("taskgraph_variables_rt");
  {
    tg::Controller controller;
    controller.registerVariableType(MakeIntTypeInfo());
    controller.registerNodeType<tg::VariableGetNode>("Variable Get");
    controller.registerNodeType<VarAddNode>();
    auto graph = controller.createGraph("G");
    ASSERT_TRUE(graph->addGraphVariable("acc", TestIntData{}.type()));
    ASSERT_TRUE(graph->setGraphVariableInitial("acc", "7"));
    ASSERT_TRUE(graph->setGraphVariableInitialData(
        "acc", std::make_shared<TestIntData>(7)));
    auto get = graph->createNode<tg::VariableGetNode>();
    get->setVariable("acc");
    auto add = graph->createNode<VarAddNode>();
    ASSERT_TRUE(graph->connect(get->outputPort(0), add->inputPort(0)));
    ASSERT_TRUE(controller.saveProjectAs(root));
  }
  {
    tg::Controller controller;
    controller.registerVariableType(MakeIntTypeInfo());
    controller.registerNodeType<tg::VariableGetNode>("Variable Get");
    controller.registerNodeType<VarAddNode>();
    ASSERT_TRUE(controller.openProject(root));
    const auto& graphs = controller.getGraphs();
    ASSERT_EQ(graphs.size(), 1u);
    ASSERT_EQ(graphs[0]->graphVariables().size(), 1u);
    const tg::GraphVariable& variable = graphs[0]->graphVariables()[0];
    EXPECT_EQ(variable.name, "acc");
    EXPECT_EQ(variable.type.id, kIntId);
    EXPECT_EQ(variable.initial_serialized, "7");
    ASSERT_NE(variable.initial_data, nullptr);
    const auto typed =
        std::dynamic_pointer_cast<TestIntData>(variable.initial_data);
    ASSERT_NE(typed, nullptr);
    EXPECT_EQ(typed->data(), 7);

    // Get 的输出端口类型来自变量表，载入时不能因为端口先建后填而丢边。
    std::shared_ptr<tg::Node> get_node;
    std::shared_ptr<tg::Node> add_node;
    for (const auto& node : graphs[0]->getNodes()) {
      if (node->typeId() == tg::VariableGetNode::kTypeId) {
        get_node = node;
      } else if (node->typeId() == VarAddNode::kTypeId) {
        add_node = node;
      }
    }
    ASSERT_NE(get_node, nullptr);
    ASSERT_NE(add_node, nullptr);
    ASSERT_NE(get_node->outputPort(0), nullptr);
    EXPECT_EQ(get_node->outputPort(0)->data_type.id, kIntId);
    EXPECT_EQ(get_node->outgoing().size(), 1u);
    EXPECT_EQ(add_node->incoming().size(), 1u);
  }
  std::error_code error;
  std::filesystem::remove_all(root, error);
}

TEST(Variables, UnknownVariableTypeRejectedOnOpen) {
  const std::filesystem::path root =
      TempProject("taskgraph_variables_unknown");
  {
    tg::Controller controller;
    auto graph = controller.createGraph("G");
    ASSERT_TRUE(graph->addGraphVariable("acc", TestIntData{}.type()));
    ASSERT_TRUE(controller.saveProjectAs(root));
  }
  {
    // 没有注册 IntData 变量类型，打开时必须失败。
    tg::Controller controller;
    EXPECT_FALSE(controller.openProject(root));
    EXPECT_TRUE(controller.getGraphs().empty());
  }
  std::error_code error;
  std::filesystem::remove_all(root, error);
}
