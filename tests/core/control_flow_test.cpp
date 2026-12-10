// core 测试：控制边执行模型。
// - 只有数据边、没有控制路径时，run 报 GraphError 并指出边。
// - 控制边 + 数据边：下游在 compute 前 pull 到上游输出。
// - 条件惰性：只执行选中分支。
// - 显式 Start + For Loop 回跳循环：N 次迭代结果正确，连续 run 由 onRunStart 重置。
// - 纯普通控制环拒绝；条件环允许；有可执行节点却没有 Start 拒绝。
// - connectControl 校验：条件源必须用 ExecOut、单分支单目标、自环/重复拒绝；Start 无入边、可多出边。
// - v5 保存/重开控制边（含回跳）一致并能运行。

#include "taskgraph/ControlFlow.hpp"
#include "taskgraph/Controller.hpp"
#include "taskgraph/Error.hpp"
#include "taskgraph/Graph.hpp"
#include "taskgraph/Node.hpp"
#include "taskgraph/NodeData.hpp"
#include "taskgraph/ProjectFormat.hpp"

#include <gtest/gtest.h>

#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <variant>

namespace {

constexpr char kIntId[] = "IntData";
constexpr char kIntName[] = "Int";
using TestIntData = tg::NodeData_<int, kIntId, kIntName>;

constexpr char kDoubleId[] = "DoubleData";
constexpr char kDoubleName[] = "Double";
using TestDoubleData = tg::NodeData_<double, kDoubleId, kDoubleName>;

constexpr unsigned int kOutOnly = 0;
constexpr unsigned int kLhs = 0;
constexpr unsigned int kRhs = 1;

// 整数源：value 属性 → IntData 输出。
class IntSourceNode : public tg::Node {
 public:
  static constexpr const char* kTypeId = "CtlIntSourceNode";
  static constexpr const char* kValueProperty = "value";

  IntSourceNode() {
    setTypeId(kTypeId);
    _value = addProperty(kValueProperty, 0);
  }

  unsigned int nFixedPorts(tg::PortType type) const override {
    return type == tg::PortType::Out ? 1u : 0u;
  }

  tg::NodeDataType fixedDataType(tg::PortType type,
                                 unsigned int) const override {
    return type == tg::PortType::Out ? TestIntData{}.type()
                                     : tg::NodeDataType{};
  }

  const char* fixedPortId(tg::PortType type, unsigned int) const override {
    return type == tg::PortType::Out ? "value" : "";
  }

  const char* fixedPortCaption(tg::PortType type,
                               unsigned int index) const override {
    return fixedPortId(type, index);
  }

  void compute() override {
    _out = std::make_shared<TestIntData>(std::get<int>(_value->value));
  }

  void onSetInPortData(unsigned int, std::shared_ptr<tg::NodeData>) override {}

  std::shared_ptr<tg::NodeData> getOutPortData(unsigned int index) override {
    return index == kOutOnly ? _out : nullptr;
  }

  void set_value(int value) { _value->value = value; }

 private:
  std::shared_ptr<Property> _value;
  std::shared_ptr<tg::NodeData> _out;
};

// 单输入单输出：out = in * 2；端口无数据时抛 NodeError。
class TransformNode : public tg::Node {
 public:
  static constexpr const char* kTypeId = "CtlTransformNode";
  static constexpr int kFactor = 2;

  TransformNode() { setTypeId(kTypeId); }

  unsigned int nFixedPorts(tg::PortType type) const override {
    if (type == tg::PortType::In || type == tg::PortType::Out) {
      return 1u;
    }
    return 0u;
  }

  tg::NodeDataType fixedDataType(tg::PortType, unsigned int) const override {
    return TestIntData{}.type();
  }

  const char* fixedPortId(tg::PortType type, unsigned int) const override {
    return type == tg::PortType::In ? "in" : "out";
  }

  const char* fixedPortCaption(tg::PortType type,
                               unsigned int index) const override {
    return fixedPortId(type, index);
  }

  void compute() override {
    const auto data = _in.lock();
    if (data == nullptr) {
      throw tg::NodeError("TransformNode input has no data");
    }
    const auto typed = std::dynamic_pointer_cast<TestIntData>(data);
    if (typed == nullptr) {
      throw tg::NodeError("TransformNode input expects IntData");
    }
    _out = std::make_shared<TestIntData>(typed->data() * kFactor);
  }

  void onSetInPortData(unsigned int, std::shared_ptr<tg::NodeData> data) override {
    _in = std::move(data);
  }

  std::shared_ptr<tg::NodeData> getOutPortData(unsigned int) override {
    return _out;
  }

 private:
  std::weak_ptr<tg::NodeData> _in;
  std::shared_ptr<tg::NodeData> _out;
};

// int 加法（lhs + rhs），记录 compute 是否执行以验证惰性。
class RecordingAddNode : public tg::Node {
 public:
  static constexpr const char* kTypeId = "CtlRecordingAddNode";

  RecordingAddNode() { setTypeId(kTypeId); }

  unsigned int nFixedPorts(tg::PortType type) const override {
    switch (type) {
      case tg::PortType::In:
        return 2u;
      case tg::PortType::Out:
        return 1u;
    }
    return 0u;
  }

  tg::NodeDataType fixedDataType(tg::PortType, unsigned int) const override {
    return TestIntData{}.type();
  }

  const char* fixedPortId(tg::PortType type, unsigned int index) const override {
    if (type == tg::PortType::In && index == kLhs) {
      return "lhs";
    }
    if (type == tg::PortType::In && index == kRhs) {
      return "rhs";
    }
    if (type == tg::PortType::Out && index == kOutOnly) {
      return "sum";
    }
    return "";
  }

  const char* fixedPortCaption(tg::PortType type,
                               unsigned int index) const override {
    return fixedPortId(type, index);
  }

  void compute() override {
    computed = true;
    _out = std::make_shared<TestIntData>(readInt(_lhs) + readInt(_rhs));
  }

  void onSetInPortData(unsigned int index,
                       std::shared_ptr<tg::NodeData> data) override {
    if (index == kLhs) {
      _lhs = std::move(data);
    } else if (index == kRhs) {
      _rhs = std::move(data);
    }
  }

  std::shared_ptr<tg::NodeData> getOutPortData(unsigned int) override {
    return _out;
  }

  bool computed = false;

 private:
  static int readInt(const std::weak_ptr<tg::NodeData>& weak) {
    const auto data = weak.lock();
    const auto typed = std::dynamic_pointer_cast<TestIntData>(data);
    if (typed == nullptr) {
      throw tg::NodeError("RecordingAddNode input has no int");
    }
    return typed->data();
  }

  std::weak_ptr<tg::NodeData> _lhs;
  std::weak_ptr<tg::NodeData> _rhs;
  std::shared_ptr<tg::NodeData> _out;
};

// 累加：sum += value；onRunStart 归零。value 可作端口或属性露面。
class SumNode : public tg::Node {
 public:
  static constexpr const char* kTypeId = "CtlSumNode";

  SumNode()
      : inport{tg::In<TestIntData>{this, 0}},
        outport{tg::Out<TestIntData>{this, 0}} {
    setTypeId(kTypeId);
  }

  unsigned int nFixedPorts(tg::PortType type) const override {
    if (type == tg::PortType::In || type == tg::PortType::Out) {
      return 1u;
    }
    return 0u;
  }

  tg::NodeDataType fixedDataType(tg::PortType, unsigned int) const override {
    return TestIntData{}.type();
  }

  const char* fixedPortId(tg::PortType type, unsigned int) const override {
    return type == tg::PortType::In ? "value" : "sum";
  }

  const char* fixedPortCaption(tg::PortType type,
                               unsigned int index) const override {
    return fixedPortId(type, index);
  }

  void onRunStart() override { _sum = 0; }

  void compute() override {
    int value = 0;
    if (isInputShownAsProperty(0)) {
      const auto property = inputProperty(0);
      if (property != nullptr) {
        value = std::get<int>(property->value);
      }
    } else {
      const auto data = _in.lock();
      if (data == nullptr) {
        throw tg::NodeError("SumNode input has no data");
      }
      const auto typed = std::dynamic_pointer_cast<TestIntData>(data);
      if (typed == nullptr) {
        throw tg::NodeError("SumNode input expects IntData");
      }
      value = typed->data();
    }
    _sum += value;
    _out = std::make_shared<TestIntData>(_sum);
  }

  void onSetInPortData(unsigned int, std::shared_ptr<tg::NodeData> data) override {
    _in = std::move(data);
  }

  std::shared_ptr<tg::NodeData> getOutPortData(unsigned int) override {
    return _out;
  }

  struct InPort {
    tg::In<TestIntData> value;
  };
  struct OutPort {
    tg::Out<TestIntData> sum;
  };

  InPort inport;
  OutPort outport;

 private:
  int _sum = 0;
  std::weak_ptr<tg::NodeData> _in;
  std::shared_ptr<tg::NodeData> _out;
};

// 透传输出节点。
class PassNode : public tg::Node {
 public:
  static constexpr const char* kTypeId = "CtlPassNode";

  PassNode()
      : inport{tg::In<TestIntData>{this, 0}},
        outport{tg::Out<TestIntData>{this, 0}} {
    setTypeId(kTypeId);
  }

  unsigned int nFixedPorts(tg::PortType type) const override {
    if (type == tg::PortType::In || type == tg::PortType::Out) {
      return 1u;
    }
    return 0u;
  }

  tg::NodeDataType fixedDataType(tg::PortType, unsigned int) const override {
    return TestIntData{}.type();
  }

  const char* fixedPortId(tg::PortType type, unsigned int) const override {
    return type == tg::PortType::In ? "in" : "out";
  }

  const char* fixedPortCaption(tg::PortType type,
                               unsigned int index) const override {
    return fixedPortId(type, index);
  }

  void compute() override {
    _out = std::dynamic_pointer_cast<TestIntData>(_in.lock());
  }

  void onSetInPortData(unsigned int, std::shared_ptr<tg::NodeData> data) override {
    _in = std::move(data);
  }

  std::shared_ptr<tg::NodeData> getOutPortData(unsigned int) override {
    return _out;
  }

  struct InPort {
    tg::In<TestIntData> in;
  };
  struct OutPort {
    tg::Out<TestIntData> out;
  };

  InPort inport;
  OutPort outport;

 private:
  std::weak_ptr<tg::NodeData> _in;
  std::shared_ptr<tg::NodeData> _out;
};

int ReadIntOutput(tg::Node& node, unsigned int index = kOutOnly) {
  const auto typed =
      std::dynamic_pointer_cast<TestIntData>(node.getOutPortData(index));
  return typed != nullptr ? typed->data() : -1;
}

std::shared_ptr<tg::Node::Property> FindProperty(tg::Node& node,
                                                 const std::string& name) {
  for (const auto& property : node.getProperties()) {
    if (property != nullptr && property->name == name) {
      return property;
    }
  }
  return nullptr;
}

// 最小 If 图：x 喂两支，条件字面量选支。
struct IfFixture {
  std::shared_ptr<IntSourceNode> x;
  std::shared_ptr<IntSourceNode> one;
  std::shared_ptr<IntSourceNode> ten;
  std::shared_ptr<tg::BranchNode> cond;
  std::shared_ptr<RecordingAddNode> then_add;
  std::shared_ptr<RecordingAddNode> else_add;
};

IfFixture BuildIf(tg::Graph& graph) {
  IfFixture f;
  const auto start = graph.createNode<tg::StartNode>();
  f.x = graph.createNode<IntSourceNode>();
  f.x->set_value(1);
  f.one = graph.createNode<IntSourceNode>();
  f.one->set_value(1);
  f.ten = graph.createNode<IntSourceNode>();
  f.ten->set_value(10);
  f.cond = graph.createNode<tg::BranchNode>();
  f.then_add = graph.createNode<RecordingAddNode>();
  f.else_add = graph.createNode<RecordingAddNode>();

  EXPECT_TRUE(graph.renameNode(f.x, "X"));
  EXPECT_TRUE(graph.renameNode(f.one, "One"));
  EXPECT_TRUE(graph.renameNode(f.ten, "Ten"));
  EXPECT_TRUE(graph.renameNode(f.cond, "Cond"));
  EXPECT_TRUE(graph.renameNode(f.then_add, "Then"));
  EXPECT_TRUE(graph.renameNode(f.else_add, "Else"));

  EXPECT_TRUE(graph.connect(f.x->outputPort(kOutOnly),
                            f.then_add->inputPort(kLhs)));
  EXPECT_TRUE(graph.connect(f.one->outputPort(kOutOnly),
                            f.then_add->inputPort(kRhs)));
  EXPECT_TRUE(graph.connect(f.x->outputPort(kOutOnly),
                            f.else_add->inputPort(kLhs)));
  EXPECT_TRUE(graph.connect(f.ten->outputPort(kOutOnly),
                            f.else_add->inputPort(kRhs)));
  // Start 是唯一入口，扇出到三个控制根。
  EXPECT_TRUE(graph.connectControl(start, f.x));
  EXPECT_TRUE(graph.connectControl(start, f.one));
  EXPECT_TRUE(graph.connectControl(start, f.ten));
  // 生产者先于条件运行；分支体只经条件分支进入，保持惰性。
  EXPECT_TRUE(graph.connectControl(f.x, f.cond));
  EXPECT_TRUE(graph.connectControl(f.one, f.cond));
  EXPECT_TRUE(graph.connectControl(f.ten, f.cond));
  EXPECT_TRUE(graph.connectControl(f.cond->then_out, f.then_add));
  EXPECT_TRUE(graph.connectControl(f.cond->else_out, f.else_add));

  // 默认谓词 true。
  EXPECT_TRUE(f.cond->setProperty<tg::BoolData>(f.cond->inport.predicate, true));
  return f;
}

// 循环图：显式 Start → For Loop →(then) 累加器 → For Loop，else 接 sink。
struct CycleFixture {
  std::shared_ptr<tg::StartNode> start;
  std::shared_ptr<tg::ForLoopNode> condition;
  std::shared_ptr<SumNode> accumulator;
  std::shared_ptr<PassNode> sink;
};

CycleFixture BuildForLoopCycle(tg::Graph& graph, int iterations) {
  constexpr int kBodyValue = 1;
  CycleFixture f;
  f.start = graph.createNode<tg::StartNode>();
  f.condition = graph.createNode<tg::ForLoopNode>();
  f.accumulator = graph.createNode<SumNode>();
  f.sink = graph.createNode<PassNode>();
  f.condition->setIterations(iterations);
  EXPECT_TRUE(f.accumulator->setProperty<TestIntData>(f.accumulator->inport.value,
                                                      kBodyValue));

  EXPECT_TRUE(graph.connect(f.accumulator->outport.sum, f.sink->inport.in));

  EXPECT_TRUE(graph.connectControl(f.start, f.condition));
  EXPECT_TRUE(graph.connectControl(f.condition->then_out, f.accumulator));
  EXPECT_TRUE(graph.connectControl(f.accumulator, f.condition));
  EXPECT_TRUE(graph.connectControl(f.condition->else_out, f.sink));
  return f;
}

void RegisterTypes(tg::Controller& controller) {
  controller.registerNodeType<IntSourceNode>();
  controller.registerNodeType<RecordingAddNode>();
  controller.registerNodeType<tg::BranchNode>();
  controller.registerNodeType<tg::StartNode>();
  controller.registerNodeType<tg::ForLoopNode>();
  controller.registerNodeType<tg::WhileLoopNode>();
  controller.registerNodeType<TransformNode>();
  controller.registerNodeType<SumNode>();
  controller.registerNodeType<PassNode>();
}

template <typename DataT>
void ExpectCompareCase(double input, double threshold, int op, bool expected) {
  auto compare = std::make_shared<tg::Compare<DataT>>();
  auto input_data = std::make_shared<DataT>(
      static_cast<typename DataT::Payload>(input));
  compare->setInPortData(tg::Compare<DataT>::kInValue, input_data);
  auto threshold_property =
      FindProperty(*compare, tg::Compare<DataT>::kThresholdProperty);
  auto operator_property =
      FindProperty(*compare, tg::Compare<DataT>::kOperatorProperty);
  ASSERT_NE(threshold_property, nullptr);
  ASSERT_NE(operator_property, nullptr);
  threshold_property->value = threshold;
  operator_property->value = op;
  compare->compute();
  const auto result = std::dynamic_pointer_cast<tg::BoolData>(
      compare->getOutPortData(tg::Compare<DataT>::kOutResult));
  ASSERT_NE(result, nullptr);
  EXPECT_EQ(result->data(), expected)
      << "input=" << input << " threshold=" << threshold << " op=" << op;
}

template <typename DataT>
void ExpectAllCompareCases() {
  constexpr std::array<double, 3> kInputs{3.0, 2.0, 1.0};
  constexpr double kThreshold = 2.0;
  constexpr std::array<std::array<bool, 6>, 3> kExpected{{
      {false, false, false, true, true, true},
      {false, true, true, false, true, false},
      {true, true, false, true, false, false},
  }};
  constexpr std::array<int, 6> kOps{
      tg::Compare<DataT>::kOpLess,         tg::Compare<DataT>::kOpLessEqual,
      tg::Compare<DataT>::kOpEqual,        tg::Compare<DataT>::kOpNotEqual,
      tg::Compare<DataT>::kOpGreaterEqual, tg::Compare<DataT>::kOpGreater};
  for (std::size_t row = 0; row < kInputs.size(); ++row) {
    for (std::size_t column = 0; column < kOps.size(); ++column) {
      ExpectCompareCase<DataT>(kInputs[row], kThreshold, kOps[column],
                               kExpected[row][column]);
    }
  }
}

std::filesystem::path MakeTempRoot(const char* leaf) {
  const std::filesystem::path root =
      std::filesystem::temp_directory_path() / leaf;
  std::error_code error;
  std::filesystem::remove_all(root, error);
  std::filesystem::create_directories(root, error);
  EXPECT_FALSE(error) << "create temp project root";
  return root;
}

}  // namespace

TEST(ControlFlow, DataEdgeWithoutControlPathFails) {
  tg::Graph graph("NoControl");
  auto source = graph.createNode<IntSourceNode>();
  source->set_value(3);
  auto transform = graph.createNode<TransformNode>();
  EXPECT_TRUE(graph.renameNode(source, "Source"));
  EXPECT_TRUE(graph.renameNode(transform, "Transform"));
  ASSERT_TRUE(graph.connect(source->outputPort(kOutOnly),
                            transform->inputPort(0)))
      << "数据边本身应能连上";

  tg::Controller controller;
  const auto error = controller.tryRun(graph);
  ASSERT_TRUE(error.has_value()) << "缺少控制路径应报错";
  EXPECT_NE(error->find("no control path"), std::string::npos);
  EXPECT_NE(error->find("Source"), std::string::npos);
  EXPECT_NE(error->find("Transform"), std::string::npos);
  EXPECT_NE(error->find("NoControl"), std::string::npos);
}

TEST(ControlFlow, ControlAndDataPullsUpstreamOutput) {
  tg::Graph graph;
  auto start = graph.createNode<tg::StartNode>();
  auto source = graph.createNode<IntSourceNode>();
  source->set_value(21);
  auto transform = graph.createNode<TransformNode>();
  ASSERT_TRUE(graph.connectControl(start, source));
  ASSERT_TRUE(graph.connect(source->outputPort(kOutOnly),
                            transform->inputPort(0)));
  ASSERT_TRUE(graph.connectControl(source, transform));

  tg::Controller controller;
  controller.run(graph);
  EXPECT_EQ(ReadIntOutput(*transform), 42) << "下游应 pull 到上游输出后计算";
}

TEST(ControlFlow, LazyIfConditionTrueTakesThen) {
  tg::Graph graph;
  const IfFixture f = BuildIf(graph);

  tg::Controller controller;
  controller.run(graph);

  EXPECT_EQ(ReadIntOutput(*f.then_add), 2) << "cond=true -> x+1";
  EXPECT_TRUE(f.then_add->computed) << "then 分支应执行";
  EXPECT_FALSE(f.else_add->computed) << "else 分支应被惰性跳过";
}

TEST(ControlFlow, LazyIfConditionFalseTakesElse) {
  tg::Graph graph;
  const IfFixture f = BuildIf(graph);
  EXPECT_TRUE(f.cond->setProperty<tg::BoolData>(f.cond->inport.predicate, false));

  tg::Controller controller;
  controller.run(graph);

  EXPECT_EQ(ReadIntOutput(*f.else_add), 11) << "cond=false -> x+10";
  EXPECT_FALSE(f.then_add->computed) << "then 分支应被惰性跳过";
  EXPECT_TRUE(f.else_add->computed) << "else 分支应执行";
}

TEST(ControlFlow, RerunAfterPredicateChangeTakesOtherBranch) {
  tg::Graph graph;
  const IfFixture f = BuildIf(graph);

  tg::Controller controller;
  controller.run(graph);
  EXPECT_EQ(ReadIntOutput(*f.then_add), 2);

  f.then_add->computed = false;
  f.else_add->computed = false;
  EXPECT_TRUE(f.cond->setProperty<tg::BoolData>(f.cond->inport.predicate, false));
  controller.run(graph);
  EXPECT_EQ(ReadIntOutput(*f.else_add), 11);
  EXPECT_FALSE(f.then_add->computed);
  EXPECT_TRUE(f.else_add->computed);
}

TEST(ControlFlow, ForLoopCyclesAndResets) {
  tg::Graph graph("ForLoop");
  const CycleFixture f = BuildForLoopCycle(graph, 5);

  tg::Controller controller;
  for (int run = 0; run < 2; ++run) {
    controller.run(graph);
    const int sum = ReadIntOutput(*f.accumulator);
    EXPECT_EQ(sum, 5) << "5 次迭代、每次 +1 应在第 " << run + 1 << " 次 run 得到 5";
    EXPECT_EQ(ReadIntOutput(*f.sink), 5) << "else 出口应读到最终累加值";
  }
}

TEST(ControlFlow, RootlessCycleWithoutStartRejected) {
  tg::Graph graph("Rootless");
  auto condition = graph.createNode<tg::ForLoopNode>();
  auto accumulator = graph.createNode<SumNode>();
  auto sink = graph.createNode<PassNode>();
  condition->setIterations(2);
  EXPECT_TRUE(accumulator->setProperty<TestIntData>(accumulator->inport.value, 1));

  EXPECT_TRUE(graph.connect(accumulator->outport.sum, sink->inport.in));
  EXPECT_TRUE(graph.connectControl(condition->then_out, accumulator));
  EXPECT_TRUE(graph.connectControl(accumulator, condition));
  EXPECT_TRUE(graph.connectControl(condition->else_out, sink));

  tg::Controller controller;
  const auto error = controller.tryRun(graph);
  ASSERT_TRUE(error.has_value()) << "无 Start 的循环应报错";
  EXPECT_NE(error->find("Start"), std::string::npos);
}

TEST(ControlFlow, StartNodeValidation) {
  tg::Graph graph;
  auto start = graph.createNode<tg::StartNode>();
  auto a = graph.createNode<PassNode>();
  auto b = graph.createNode<PassNode>();

  EXPECT_FALSE(graph.connectControl(a, start)) << "Start 不允许入控制边";
  EXPECT_FALSE(graph.connectControl(tg::Node::ExecOut{start.get(), 0}, a))
      << "Start 不是条件分支源，ExecOut 重载拒绝";

  EXPECT_TRUE(graph.connectControl(start, a)) << "普通重载建立第一条出边";
  EXPECT_TRUE(graph.connectControl(start, b)) << "Start 允许扇出多条出边";
  EXPECT_FALSE(graph.connectControl(start, b)) << "重复边仍拒绝";
  EXPECT_EQ(graph.controlEdges().size(), std::size_t{2});

  EXPECT_TRUE(graph.disconnectControl(start, a));
  EXPECT_EQ(graph.controlEdges().size(), std::size_t{1});
  EXPECT_TRUE(graph.connectControl(start, a)) << "断开后可重连";
  EXPECT_EQ(graph.controlEdges().size(), std::size_t{2});
}

TEST(ControlFlow, ExecutableGraphRequiresExactlyOneStart) {
  tg::Graph graph;
  auto pass = graph.createNode<PassNode>();
  tg::Controller controller;
  auto error = controller.tryRun(graph);
  ASSERT_TRUE(error.has_value());
  EXPECT_NE(error->find("exactly one Start"), std::string::npos) << *error;

  auto start = graph.createNode<tg::StartNode>();
  ASSERT_TRUE(graph.connectControl(start, pass));
  EXPECT_FALSE(controller.tryRun(graph)) << "one Start makes the graph runnable";

  auto second = graph.createNode<tg::StartNode>();
  ASSERT_TRUE(graph.connectControl(second, pass));
  error = controller.tryRun(graph);
  ASSERT_TRUE(error.has_value());
  EXPECT_NE(error->find("exactly one Start"), std::string::npos) << *error;
}

TEST(ControlFlow, StartFanOutRunsMultipleRoots) {
  tg::Graph graph;
  auto start = graph.createNode<tg::StartNode>();
  auto left = graph.createNode<IntSourceNode>();
  auto right = graph.createNode<IntSourceNode>();
  left->set_value(3);
  right->set_value(4);
  ASSERT_TRUE(graph.connectControl(start, left));
  ASSERT_TRUE(graph.connectControl(start, right));

  tg::Controller controller;
  controller.run(graph);
  EXPECT_EQ(ReadIntOutput(*left), 3);
  EXPECT_EQ(ReadIntOutput(*right), 4);
}

TEST(ControlFlow, EdgeStrengthMakesAllOrAnyJoin) {
  tg::Graph graph;
  auto start = graph.createNode<tg::StartNode>();
  auto branch = graph.createNode<tg::BranchNode>();
  auto a = graph.createNode<IntSourceNode>();
  auto b = graph.createNode<IntSourceNode>();
  auto c = graph.createNode<IntSourceNode>();
  a->set_value(1);
  b->set_value(2);
  c->set_value(7);
  ASSERT_TRUE(branch->setProperty<tg::BoolData>(branch->inport.predicate,
                                                true));
  ASSERT_TRUE(graph.renameNode(a, "A"));
  ASSERT_TRUE(graph.renameNode(b, "B"));
  ASSERT_TRUE(graph.renameNode(c, "C"));

  ASSERT_TRUE(graph.connectControl(start, branch));
  ASSERT_TRUE(graph.connectControl(branch->then_out, a));
  ASSERT_TRUE(graph.connectControl(branch->else_out, b));
  ASSERT_TRUE(graph.connectControl(a, c));
  ASSERT_TRUE(graph.connectControl(b, c));

  tg::Controller controller;
  auto error = controller.tryRun(graph);
  ASSERT_TRUE(error.has_value()) << "two ordinary arms into All must be caught";
  EXPECT_NE(error->find("mutually exclusive"), std::string::npos) << *error;

  ASSERT_TRUE(graph.setControlStrength(a.get(), c.get(), 0,
                                       tg::ControlStrength::Weak));
  ASSERT_TRUE(graph.setControlStrength(b.get(), c.get(), 0,
                                       tg::ControlStrength::Weak));
  EXPECT_EQ(graph.controlJoinState(c.get()), tg::ControlJoinState::Any);

  controller.run(graph);
  EXPECT_EQ(ReadIntOutput(*c), 7) << "A -> C weak relay should run C";
}

TEST(ControlFlow, MixedControlStrengthRejected) {
  tg::Graph graph;
  auto start = graph.createNode<tg::StartNode>();
  auto a = graph.createNode<PassNode>();
  auto b = graph.createNode<PassNode>();
  auto c = graph.createNode<PassNode>();
  ASSERT_TRUE(graph.connectControl(start, a));
  ASSERT_TRUE(graph.connectControl(start, b));
  ASSERT_TRUE(graph.connectControl(a, c));
  ASSERT_TRUE(graph.connectControl(b, c));
  ASSERT_TRUE(graph.setControlStrength(a.get(), c.get(), 0,
                                       tg::ControlStrength::Weak));

  tg::Controller controller;
  const auto error = controller.tryRun(graph);
  ASSERT_TRUE(error.has_value());
  EXPECT_NE(error->find("mixed control strength"), std::string::npos) << *error;
}

TEST(ControlFlow, UnreachableExecutableNodeRejected) {
  tg::Graph graph;
  auto start = graph.createNode<tg::StartNode>();
  auto reachable = graph.createNode<PassNode>();
  auto lonely = graph.createNode<PassNode>();
  ASSERT_TRUE(graph.renameNode(reachable, "Reachable"));
  ASSERT_TRUE(graph.renameNode(lonely, "Lonely"));
  ASSERT_TRUE(graph.connectControl(start, reachable));

  tg::Controller controller;
  const auto error = controller.tryRun(graph);
  ASSERT_TRUE(error.has_value());
  EXPECT_NE(error->find("not reachable from Start"), std::string::npos) << *error;
  EXPECT_NE(error->find("Lonely"), std::string::npos) << *error;
}

TEST(ControlFlow, StartSuccessorWithOutsidePredecessorRejected) {
  tg::Graph graph;
  auto start = graph.createNode<tg::StartNode>();
  auto first = graph.createNode<PassNode>();
  auto second = graph.createNode<PassNode>();
  ASSERT_TRUE(graph.renameNode(first, "First"));
  ASSERT_TRUE(graph.renameNode(second, "Second"));
  ASSERT_TRUE(graph.connectControl(start, first));
  ASSERT_TRUE(graph.connectControl(start, second));
  ASSERT_TRUE(graph.connectControl(first, second));

  tg::Controller controller;
  const auto error = controller.tryRun(graph);
  ASSERT_TRUE(error.has_value());
  EXPECT_NE(error->find("outside its cycle"), std::string::npos) << *error;
  EXPECT_NE(error->find("Second"), std::string::npos) << *error;
}

TEST(ControlFlow, CycleWithoutWeakEntryRejected) {
  tg::Graph graph;
  auto start = graph.createNode<tg::StartNode>();
  auto entry = graph.createNode<PassNode>();
  auto condition = graph.createNode<tg::BranchNode>();
  auto body = graph.createNode<PassNode>();
  ASSERT_TRUE(graph.renameNode(condition, "LoopHead"));
  ASSERT_TRUE(graph.renameNode(body, "LoopBody"));
  ASSERT_TRUE(graph.connectControl(start, entry));
  ASSERT_TRUE(graph.connectControl(entry, condition));
  ASSERT_TRUE(graph.connectControl(condition->then_out, body));
  ASSERT_TRUE(graph.connectControl(body, condition));

  tg::Controller controller;
  const auto error = controller.tryRun(graph);
  ASSERT_TRUE(error.has_value());
  EXPECT_NE(error->find("weak entry"), std::string::npos) << *error;
}

TEST(ControlFlow, CanConnectControlMirrorsConnectRules) {
  tg::Graph graph;
  auto start = graph.createNode<tg::StartNode>();
  auto a = graph.createNode<PassNode>();
  auto b = graph.createNode<PassNode>();
  auto cond = graph.createNode<tg::BranchNode>();

  EXPECT_FALSE(graph.canConnectControl(a.get(), start.get(), 0))
      << "Start 不允许入控制边";
  EXPECT_TRUE(graph.canConnectControl(start.get(), a.get(), 0));
  EXPECT_FALSE(graph.canConnectControl(start.get(), a.get(), 1))
      << "Start 只允许普通 0 分支";
  EXPECT_FALSE(graph.canConnectControl(a.get(), cond.get(), 1))
      << "普通源只接受 0";
  EXPECT_FALSE(graph.canConnectControl(cond.get(), a.get(), 2))
      << "条件源只接受 then/else";
  EXPECT_TRUE(graph.canConnectControl(cond.get(), a.get(), 0));
  EXPECT_TRUE(graph.canConnectControl(cond.get(), b.get(), 1));
  EXPECT_FALSE(graph.canConnectControl(a.get(), a.get(), 0)) << "自环拒绝";

  PassNode foreign;
  EXPECT_FALSE(graph.canConnectControl(&foreign, a.get(), 0))
      << "源不在本图";
  EXPECT_FALSE(graph.canConnectControl(a.get(), &foreign, 0))
      << "目标不在本图";

  ASSERT_TRUE(graph.connectControl(start, a));
  EXPECT_TRUE(graph.canConnectControl(start.get(), b.get(), 0))
      << "Start 允许扇出到另一个根";
  ASSERT_TRUE(graph.connectControl(start, cond));
  ASSERT_TRUE(graph.connectControl(cond->then_out, b));
  EXPECT_FALSE(graph.canConnectControl(cond.get(), a.get(), 0))
      << "同一 then 分支第二目标拒绝";
  EXPECT_FALSE(graph.canConnectControl(cond.get(), b.get(), 0))
      << "重复控制边拒绝";
  EXPECT_TRUE(graph.canConnectControl(cond.get(), a.get(), 1))
      << "另一分支仍可连接";

  graph.prepareRun();
  ASSERT_TRUE(graph.isRunning());
  EXPECT_FALSE(graph.canConnectControl(a.get(), b.get(), 0))
      << "运行中拒绝新的控制边";
}

TEST(ControlFlow, PureControlCycleRejected) {
  tg::Graph graph("Cycle");
  auto a = graph.createNode<PassNode>();
  auto b = graph.createNode<PassNode>();
  ASSERT_TRUE(graph.connectControl(a, b));
  ASSERT_TRUE(graph.connectControl(b, a));

  tg::Controller controller;
  const auto error = controller.tryRun(graph);
  ASSERT_TRUE(error.has_value());
  EXPECT_NE(error->find("control cycle"), std::string::npos);
}

TEST(ControlFlow, CompareAllOperatorsIntAndDouble) {
  ExpectAllCompareCases<TestIntData>();
  ExpectAllCompareCases<TestDoubleData>();
}

TEST(ControlFlow, ComparePropertyInputAndLiteralPredicate) {
  auto compare = std::make_shared<tg::Compare<TestIntData>>();
  EXPECT_TRUE(compare->setProperty<TestIntData>(compare->inport.value, 3));
  EXPECT_TRUE(compare->isInputShownAsProperty(
      tg::Compare<TestIntData>::kInValue));
  FindProperty(*compare, tg::Compare<TestIntData>::kThresholdProperty)->value =
      2.0;
  FindProperty(*compare, tg::Compare<TestIntData>::kOperatorProperty)->value =
      tg::Compare<TestIntData>::kOpGreater;
  compare->compute();
  const auto result = std::dynamic_pointer_cast<tg::BoolData>(
      compare->getOutPortData(tg::Compare<TestIntData>::kOutResult));
  ASSERT_NE(result, nullptr);
  EXPECT_TRUE(result->data()) << "属性字面量 3 > 2";

  tg::BranchNode cond;
  EXPECT_TRUE(cond.setProperty<tg::BoolData>(cond.inport.predicate, true));
  EXPECT_EQ(cond.conditionIndex(), tg::BranchNode::kThenBranch);
  EXPECT_TRUE(cond.setProperty<tg::BoolData>(cond.inport.predicate, false));
  EXPECT_EQ(cond.conditionIndex(), tg::BranchNode::kElseBranch);
}

TEST(ControlFlow, ConditionPredicateWithoutDataThrows) {
  tg::BranchNode cond;
  EXPECT_THROW(cond.conditionIndex(), tg::NodeError)
      << "端口谓词没有数据时应抛错，而不是静默 false";
}

TEST(ControlFlow, WhileLoopBranchesByPredicate) {
  tg::WhileLoopNode loop;
  EXPECT_EQ(loop.typeId(), std::string(tg::WhileLoopNode::kTypeId));
  EXPECT_EQ(loop.fixedPortId(tg::PortType::In, 0), std::string("condition"));
  EXPECT_EQ(loop.fixedPortCaption(tg::PortType::In, 0),
            std::string("condition"));

  EXPECT_TRUE(loop.setProperty<tg::BoolData>(loop.inport.predicate, true));
  EXPECT_EQ(loop.conditionIndex(), tg::WhileLoopNode::kThenBranch);
  EXPECT_EQ(loop.loop_body_out().branch, tg::WhileLoopNode::kThenBranch);
  EXPECT_EQ(loop.completed_out().branch, tg::WhileLoopNode::kElseBranch);
  EXPECT_STREQ(loop.execOutputCaption(tg::WhileLoopNode::kThenBranch),
               "Loop Body");
  EXPECT_STREQ(loop.execOutputCaption(tg::WhileLoopNode::kElseBranch),
               "Completed");

  EXPECT_TRUE(loop.setProperty<tg::BoolData>(loop.inport.predicate, false));
  EXPECT_EQ(loop.conditionIndex(), tg::WhileLoopNode::kElseBranch);
}

TEST(ControlFlow, RegisteredWhileLoopCanBeCreated) {
  tg::Controller controller;
  RegisterTypes(controller);
  auto node = controller.createNode(tg::WhileLoopNode::kTypeId);
  ASSERT_NE(node, nullptr);
  EXPECT_TRUE(node->isConditionNode());
  EXPECT_EQ(node->typeId(), std::string(tg::WhileLoopNode::kTypeId));
}

TEST(ControlFlow, ConnectControlValidationAndDedup) {
  tg::Graph graph;
  auto cond = std::make_shared<tg::BranchNode>();
  auto a = std::make_shared<PassNode>();
  auto b = std::make_shared<PassNode>();
  graph.addNode(cond);
  graph.addNode(a);
  graph.addNode(b);

  EXPECT_FALSE(graph.connectControl(cond, a))
      << "普通重载拒绝条件源，必须用 ExecOut";
  EXPECT_FALSE(graph.connectControl(tg::Node::ExecOut{}, a));
  EXPECT_FALSE(graph.connectControl(tg::Node::ExecOut{cond.get(), -1}, a));
  EXPECT_FALSE(graph.connectControl(tg::Node::ExecOut{cond.get(), 2}, a));
  EXPECT_FALSE(graph.connectControl(tg::Node::ExecOut{cond.get(), 0}, cond))
      << "自环拒绝";

  EXPECT_TRUE(graph.connectControl(cond->then_out, a));
  EXPECT_FALSE(graph.connectControl(cond->then_out, a)) << "重复控制边拒绝";
  EXPECT_FALSE(graph.connectControl(cond->then_out, b))
      << "同一分支第二目标拒绝";
  EXPECT_TRUE(graph.connectControl(cond->else_out, b));
  EXPECT_EQ(graph.controlEdges().size(), std::size_t{2});

  EXPECT_TRUE(graph.connectControl(a, b)) << "普通控制边允许";
  EXPECT_FALSE(graph.connectControl(a, b)) << "重复普通控制边拒绝";
  EXPECT_EQ(graph.controlEdges().size(), std::size_t{3});

  EXPECT_TRUE(graph.disconnectControl(cond->then_out, a));
  EXPECT_FALSE(graph.disconnectControl(cond->then_out, a)) << "已经删掉";
  EXPECT_TRUE(graph.disconnectControl(a, b));
  EXPECT_FALSE(graph.disconnectControl(a, b)) << "已经删掉";
  EXPECT_EQ(graph.controlEdges().size(), std::size_t{1});
}

TEST(ControlFlow, ConnectControlRejectsForeignNode) {
  tg::Graph graph;
  auto cond = std::make_shared<tg::BranchNode>();
  graph.addNode(cond);
  auto foreign = std::make_shared<PassNode>();
  EXPECT_FALSE(graph.connectControl(cond->then_out, foreign));
  EXPECT_FALSE(graph.connectControl(foreign, cond));
  EXPECT_TRUE(graph.controlEdges().empty());
}

TEST(ControlFlow, RemoveNodeDropsControlEdges) {
  tg::Graph graph;
  auto a = std::make_shared<PassNode>();
  auto b = std::make_shared<PassNode>();
  auto cond = std::make_shared<tg::BranchNode>();
  graph.addNode(a);
  graph.addNode(b);
  graph.addNode(cond);
  ASSERT_TRUE(graph.connectControl(cond->then_out, a));
  ASSERT_TRUE(graph.connectControl(cond->else_out, b));
  ASSERT_TRUE(graph.connectControl(a, cond));
  EXPECT_EQ(graph.controlEdges().size(), std::size_t{3});
  graph.removeNode(a);
  EXPECT_EQ(graph.controlEdges().size(), std::size_t{1})
      << "引用被删节点的控制边应一并删除";
}

TEST(ControlFlow, SaveLoadRunConsistent) {
  const std::filesystem::path root =
      MakeTempRoot("taskgraph-control-flow-test");
  std::error_code error;

  {
    tg::Controller writer;
    RegisterTypes(writer);
    auto graph = std::make_shared<tg::Graph>("If");
    BuildIf(*graph);
    writer.addGraph(graph);
    EXPECT_TRUE(writer.saveProjectAs(root)) << "保存控制流工程";
  }

  tg::Controller reader;
  RegisterTypes(reader);
  EXPECT_TRUE(reader.openProject(root)) << "重新打开控制流工程";
  ASSERT_EQ(reader.getGraphs().size(), std::size_t{1});
  auto& graph = *reader.getGraphs().front();
  EXPECT_EQ(graph.controlEdges().size(), std::size_t{8})
      << "控制边应完整往返";

  std::shared_ptr<tg::Node> then_node;
  std::shared_ptr<tg::Node> else_node;
  for (const auto& node : graph.getNodes()) {
    if (node->getName() == "Then") {
      then_node = node;
    } else if (node->getName() == "Else") {
      else_node = node;
    }
  }
  ASSERT_NE(then_node, nullptr) << "then 节点应恢复";
  ASSERT_NE(else_node, nullptr) << "else 节点应恢复";

  reader.run(graph);
  EXPECT_EQ(ReadIntOutput(*then_node), 2) << "载入后运行结果一致（cond=true）";
  auto then_add = std::dynamic_pointer_cast<RecordingAddNode>(then_node);
  auto else_add = std::dynamic_pointer_cast<RecordingAddNode>(else_node);
  ASSERT_NE(then_add, nullptr);
  ASSERT_NE(else_add, nullptr);
  EXPECT_TRUE(then_add->computed);
  EXPECT_FALSE(else_add->computed);

  std::filesystem::remove_all(root, error);
}

TEST(ControlFlow, SaveLoadCycleWithBackEdge) {
  const std::filesystem::path root =
      MakeTempRoot("taskgraph-control-flow-cycle-test");
  std::error_code error;

  {
    tg::Controller writer;
    RegisterTypes(writer);
    auto graph = std::make_shared<tg::Graph>("ForLoop");
    BuildForLoopCycle(*graph, 4);
    writer.addGraph(graph);
    EXPECT_TRUE(writer.saveProjectAs(root)) << "保存带回跳的循环工程";
  }

  tg::Controller reader;
  RegisterTypes(reader);
  EXPECT_TRUE(reader.openProject(root)) << "重新打开循环工程";
  auto& graph = *reader.getGraphs().front();
  EXPECT_EQ(graph.controlEdges().size(), std::size_t{4})
      << "含 Start 出边的控制边应完整往返";

  reader.run(graph);
  std::shared_ptr<tg::Node> accumulator;
  for (const auto& node : graph.getNodes()) {
    if (node->typeId() == SumNode::kTypeId) {
      accumulator = node;
    }
  }
  ASSERT_NE(accumulator, nullptr);
  EXPECT_EQ(ReadIntOutput(*accumulator), 4) << "4 次迭代、每次 +1";

  std::filesystem::remove_all(root, error);
}
