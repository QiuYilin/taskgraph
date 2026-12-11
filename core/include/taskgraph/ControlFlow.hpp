#pragma once
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>

#include "taskgraph/Error.hpp"
#include "taskgraph/Node.hpp"

namespace tg {

/** \brief 控制流专用标量类型：bool 谓词。 */
inline constexpr char kBoolDataId[] = "BoolData";
inline constexpr char kBoolDataName[] = "Bool";

/** \brief bool 数据；可映成属性值，供「输入端口即属性」的 Observer 同步。 */
class BoolData : public NodeData_<bool, kBoolDataId, kBoolDataName> {
 public:
  using Base = NodeData_<bool, kBoolDataId, kBoolDataName>;
  using Base::Base;

  bool tryAsPropertyValue(PropertyValue& out) const override {
    out = data();
    return true;
  }
};

/** \brief 分支下标契约：then=0、else=1，与 BranchNode::ExecOut 一致。 */
inline constexpr int kThenBranchIndex = 0;
inline constexpr int kElseBranchIndex = 1;

namespace detail {

/** \brief 读 bool 输入：属性模式读绑定属性，端口模式读上游 BoolData。
 *
 *  端口模式没有数据（上游未跑或未连）时抛 NodeError，不静默按 false；
 *  这样 pull 模型下缺数据仍是显式运行期错误。
 */
inline bool ReadBoolInput(const Node* node, unsigned int index,
                          const std::weak_ptr<NodeData>& weak) {
  if (node->isInputShownAsProperty(index)) {
    const auto property = node->inputProperty(index);
    if (property != nullptr) {
      if (const auto* value = std::get_if<bool>(&property->value)) {
        return *value;
      }
    }
    throw NodeError("Node '" + node->getName() + "' input " +
                    std::to_string(index) + " property is not a bool");
  }
  const auto data = weak.lock();
  if (data == nullptr) {
    throw NodeError("Node '" + node->getName() + "' input " +
                    std::to_string(index) + " has no data");
  }
  const auto typed = std::dynamic_pointer_cast<BoolData>(data);
  if (typed == nullptr) {
    throw NodeError("Node '" + node->getName() + "' input " +
                    std::to_string(index) + " expects \"BoolData\"");
  }
  return typed->data();
}

/** \brief 把 int/double 属性值读成 double；其余类型返回 false。 */
inline bool TryReadNumeric(const PropertyValue& value, double& out) {
  if (const auto* integer = std::get_if<int>(&value)) {
    out = static_cast<double>(*integer);
    return true;
  }
  if (const auto* number = std::get_if<double>(&value)) {
    out = *number;
    return true;
  }
  return false;
}

inline constexpr double kCompareThresholdMin = -1e9;
inline constexpr double kCompareThresholdMax = 1e9;
inline constexpr double kCompareThresholdStep = 0.1;
inline constexpr int kCompareThresholdDecimals = 3;

}  // namespace detail

/** \brief 图唯一控制入口：0 数据端口，零入控制边、可有多条出控制边。
 *
 *  lower 把它降成条件任务（多后继时返回全部下标）。这样它指向的普通控制边
 *  在 taskflow 里是弱依赖：负责启动图里的根与循环入口，不参与回跳后 join
 *  counter 复位。它本身不是分支源，isConditionNode 保持 false，因此走
 *  Graph::connectControl 的普通重载。
 */
class StartNode : public Node {
 public:
  static constexpr const char* kTypeId = "StartNode";

  StartNode() { setTypeId(kTypeId); }

  unsigned int nFixedPorts(PortType) const override { return 0; }

  NodeDataType fixedDataType(PortType, unsigned int) const override { return {}; }

  const char* fixedPortId(PortType, unsigned int) const override { return ""; }

  const char* fixedPortCaption(PortType, unsigned int) const override {
    return "";
  }

  bool isStartNode() const override { return true; }

  void compute() override {}

  void onSetInPortData(unsigned int, std::shared_ptr<NodeData>) override {}

  std::shared_ptr<NodeData> getOutPortData(unsigned int) override {
    return nullptr;
  }
};

/** \brief 计数循环节点（UE For Loop）：内置 iterations，每次 compute 自增。
 *
 *  0 输入、0 输出，不输出 index。loop_body_out / completed_out 由
 *  Graph::connectControl 建立控制边。onRunStart 把迭代计数归零，保证连续 run
 *  结果一致。
 */
class ForLoopNode : public Node {
 public:
  static constexpr const char* kTypeId = "ForLoopNode";
  static constexpr const char* kIterationsProperty = "iterations";
  static constexpr int kDefaultIterations = 1;
  static constexpr int kThenBranch = kThenBranchIndex;
  static constexpr int kElseBranch = kElseBranchIndex;

  ForLoopNode()
      : then_out{this, kThenBranch}, else_out{this, kElseBranch} {
    setTypeId(kTypeId);
    PropertyHints iteration_hints;
    iteration_hints.text.description_en =
        "Number of loop body iterations.";
    iteration_hints.text.description_zh = "循环体执行的次数。";
    _iterations =
        addProperty(kIterationsProperty, kDefaultIterations, iteration_hints);
  }

  unsigned int nFixedPorts(PortType) const override { return 0; }

  NodeDataType fixedDataType(PortType, unsigned int) const override { return {}; }

  const char* fixedPortId(PortType, unsigned int) const override { return ""; }

  const char* fixedPortCaption(PortType, unsigned int) const override {
    return "";
  }

  bool isConditionNode() const override { return true; }

  const char* execOutputCaption(int branch) const override {
    return branch == kElseBranch ? "Completed" : "Loop Body";
  }

  const char* execOutputTooltip(int branch) const override {
    return branch == kElseBranch ? "Completed" : "Loop Body";
  }

  void onRunStart() override { _iteration = 0; }

  void compute() override { ++_iteration; }

  int conditionIndex() const override {
    return _iteration <= iterations() ? kThenBranch : kElseBranch;
  }

  void onSetInPortData(unsigned int, std::shared_ptr<NodeData>) override {}

  std::shared_ptr<NodeData> getOutPortData(unsigned int) override {
    return nullptr;
  }

  void setIterations(int iterations) { _iterations->value = iterations; }

  ExecOut& loop_body_out() { return then_out; }
  const ExecOut& loop_body_out() const { return then_out; }
  ExecOut& completed_out() { return else_out; }
  const ExecOut& completed_out() const { return else_out; }

  ExecOut then_out;
  ExecOut else_out;

 private:
  int iterations() const { return std::get<int>(_iterations->value); }

  int _iteration = 0;
  std::shared_ptr<Property> _iterations;
};

/** \brief 分支节点（UE Branch）：读 bool 谓词，lower 成 taskflow 条件任务。
 *
 *  predicate 默认以端口露面，可改为属性写字面量。then_out / else_out 是执行
 *  出口，由 Graph::connectControl 建立控制边；本节点没有数据输出。
 */
class BranchNode : public Node {
 public:
  static constexpr const char* kTypeId = "BranchNode";
  static constexpr unsigned int kInPredicate = 0;
  static constexpr unsigned int kInputCount = 1;
  static constexpr unsigned int kOutputCount = 0;
  static constexpr int kThenBranch = kThenBranchIndex;
  static constexpr int kElseBranch = kElseBranchIndex;

  struct InPort {
    In<BoolData> predicate;
  };

  BranchNode()
      : inport{In<BoolData>{this, kInPredicate}},
        then_out{this, kThenBranch},
        else_out{this, kElseBranch} {
    setTypeId(kTypeId);
  }

  unsigned int nFixedPorts(PortType port_type) const override {
    switch (port_type) {
      case PortType::In:
        return kInputCount;
      case PortType::Out:
        return kOutputCount;
    }
    return 0;
  }

  NodeDataType fixedDataType(PortType port_type, unsigned int) const override {
    if (port_type == PortType::In) {
      return BoolData{}.type();
    }
    return {};
  }

  const char* fixedPortId(PortType port_type, unsigned int index) const override {
    if (port_type == PortType::In && index == kInPredicate) {
      return "predicate";
    }
    return "";
  }

  const char* fixedPortCaption(PortType port_type,
                               unsigned int index) const override {
    return fixedPortId(port_type, index);
  }

  bool isConditionNode() const override { return true; }

  int conditionIndex() const override {
    return predicateValue() ? kThenBranch : kElseBranch;
  }

  void compute() override {}

  void onSetInPortData(unsigned int index,
                       std::shared_ptr<NodeData> data) override {
    if (index == kInPredicate) {
      _predicate = std::move(data);
    }
  }

  std::shared_ptr<NodeData> getOutPortData(unsigned int) override {
    return nullptr;
  }

  InPort inport;
  ExecOut then_out;
  ExecOut else_out;

 private:
  bool predicateValue() const {
    return detail::ReadBoolInput(this, kInPredicate, _predicate);
  }

  std::weak_ptr<NodeData> _predicate;
};

/** \brief 前测循环节点（UE While Loop）：复用 Branch 的 bool 谓词与两分支。
 *
 *  谓词为真走 loop_body_out，为假走 completed_out；回边仍由用户连回 exec 输入。
 *  输入端口 id/caption 为 condition，和 Branch 的 predicate 区分。
 */
class WhileLoopNode : public BranchNode {
 public:
  static constexpr const char* kTypeId = "WhileLoopNode";
  static constexpr const char* kConditionPortId = "condition";

  WhileLoopNode() { setTypeId(kTypeId); }

  const char* fixedPortId(PortType port_type, unsigned int index) const override {
    if (port_type == PortType::In && index == kInPredicate) {
      return kConditionPortId;
    }
    return BranchNode::fixedPortId(port_type, index);
  }

  const char* fixedPortCaption(PortType port_type,
                               unsigned int index) const override {
    return fixedPortId(port_type, index);
  }

  const char* execOutputCaption(int branch) const override {
    return branch == kElseBranch ? "Completed" : "Loop Body";
  }

  const char* execOutputTooltip(int branch) const override {
    return branch == kElseBranch ? "Completed" : "Loop Body";
  }

  ExecOut& loop_body_out() { return then_out; }
  const ExecOut& loop_body_out() const { return then_out; }
  ExecOut& completed_out() { return else_out; }
  const ExecOut& completed_out() const { return else_out; }
};

/** \brief 数值比较节点：按 operator 比较输入与 threshold，输出 bool。
 *
 *  \tparam DataT 输入数据类型；必须是可默认构造的 NodeData 派生类型。
 *
 *  输入默认以端口露面，可改为属性。数值经 NodeData::tryAsPropertyValue
 *  读取（int→double、double→double）；不能映射或端口无数据时抛 NodeError。
 */
template <typename DataT>
class Compare : public Node {
 public:
  static constexpr const char* kTypeId = "Compare";
  static constexpr unsigned int kInValue = 0;
  static constexpr unsigned int kOutResult = 0;
  static constexpr unsigned int kInputCount = 1;
  static constexpr unsigned int kOutputCount = 1;
  static constexpr const char* kOperatorProperty = "operator";
  static constexpr const char* kThresholdProperty = "threshold";
  static constexpr int kOpLess = 0;
  static constexpr int kOpLessEqual = 1;
  static constexpr int kOpEqual = 2;
  static constexpr int kOpNotEqual = 3;
  static constexpr int kOpGreaterEqual = 4;
  static constexpr int kOpGreater = 5;

  struct InPort {
    In<DataT> value;
  };
  struct OutPort {
    Out<BoolData> result;
  };

  Compare()
      : inport{In<DataT>{this, kInValue}},
        outport{Out<BoolData>{this, kOutResult}} {
    setTypeId(kTypeId);

    PropertyHints threshold_hints;
    threshold_hints.editor = PropertyEditor::Double;
    threshold_hints.min = detail::kCompareThresholdMin;
    threshold_hints.max = detail::kCompareThresholdMax;
    threshold_hints.step = detail::kCompareThresholdStep;
    threshold_hints.decimals = detail::kCompareThresholdDecimals;
    threshold_hints.text.description_en =
        "Value the input integer is compared against.";
    threshold_hints.text.description_zh = "整数输入参与比较的阈值。";
    _threshold = addProperty(kThresholdProperty, 0.0, threshold_hints);

    PropertyHints operator_hints;
    operator_hints.editor = PropertyEditor::Enum;
    operator_hints.choices = {"<", "<=", "==", "!=", ">=", ">"};
    operator_hints.choice_ids = {"lt", "le", "eq", "ne", "ge", "gt"};
    operator_hints.text.description_en =
        "Comparison operator applied to the input and threshold.";
    operator_hints.text.description_zh = "输入与阈值之间的比较运算符。";
    _compare_op = addProperty(kOperatorProperty, kOpEqual, operator_hints);
  }

  unsigned int nFixedPorts(PortType port_type) const override {
    switch (port_type) {
      case PortType::In:
        return kInputCount;
      case PortType::Out:
        return kOutputCount;
    }
    return 0;
  }

  NodeDataType fixedDataType(PortType port_type, unsigned int) const override {
    if (port_type == PortType::In) {
      return DataT{}.type();
    }
    return BoolData{}.type();
  }

  const char* fixedPortId(PortType port_type, unsigned int index) const override {
    if (port_type == PortType::In && index == kInValue) {
      return "value";
    }
    if (port_type == PortType::Out && index == kOutResult) {
      return "result";
    }
    return "";
  }

  const char* fixedPortCaption(PortType port_type,
                               unsigned int index) const override {
    return fixedPortId(port_type, index);
  }

  /** \brief 属性露面的默认值按 DataT 的载荷类型给 int/double。 */
  PropertyValue defaultInputPropertyValue(unsigned int index) const override {
    if (index == kInValue) {
      using Payload = typename DataT::Payload;
      if constexpr (std::is_same_v<Payload, int>) {
        return 0;
      } else if constexpr (std::is_same_v<Payload, double>) {
        return 0.0;
      }
    }
    return Node::defaultInputPropertyValue(index);
  }

  void compute() override {
    double value = 0.0;
    bool mapped = false;
    if (isInputShownAsProperty(kInValue)) {
      const auto property = inputProperty(kInValue);
      if (property != nullptr) {
        mapped = detail::TryReadNumeric(property->value, value);
      }
    } else {
      const auto data = _in.lock();
      if (data == nullptr) {
        throw NodeError("Node '" + getName() + "' value input has no data");
      }
      PropertyValue property_value;
      if (data->tryAsPropertyValue(property_value)) {
        mapped = detail::TryReadNumeric(property_value, value);
      }
    }
    if (!mapped) {
      throw NodeError("Node '" + getName() +
                      "' value input is not a numeric value");
    }
    const double threshold = std::get<double>(_threshold->value);
    const int op = std::get<int>(_compare_op->value);
    _out = std::make_shared<BoolData>(ApplyCompare(value, threshold, op));
  }

  void onSetInPortData(unsigned int index,
                       std::shared_ptr<NodeData> data) override {
    if (index == kInValue) {
      _in = std::move(data);
    }
  }

  std::shared_ptr<NodeData> getOutPortData(unsigned int index) override {
    return index == kOutResult ? _out : nullptr;
  }

  InPort inport;
  OutPort outport;

 private:
  static bool ApplyCompare(double value, double threshold, int op) {
    switch (op) {
      case kOpLess:
        return value < threshold;
      case kOpLessEqual:
        return value <= threshold;
      case kOpEqual:
        return value == threshold;
      case kOpNotEqual:
        return value != threshold;
      case kOpGreaterEqual:
        return value >= threshold;
      case kOpGreater:
        return value > threshold;
    }
    return false;
  }

  std::weak_ptr<NodeData> _in;
  std::shared_ptr<NodeData> _out;
  std::shared_ptr<Property> _threshold;
  std::shared_ptr<Property> _compare_op;
};

/** \brief 谓词原语：两个 bool 端口输入求逻辑与。 */
class BoolAnd : public Node {
 public:
  static constexpr const char* kTypeId = "BoolAnd";
  static constexpr unsigned int kInLhs = 0;
  static constexpr unsigned int kInRhs = 1;
  static constexpr unsigned int kOutResult = 0;
  static constexpr unsigned int kInputCount = 2;
  static constexpr unsigned int kOutputCount = 1;

  struct InPort {
    In<BoolData> lhs;
    In<BoolData> rhs;
  };
  struct OutPort {
    Out<BoolData> result;
  };

  BoolAnd()
      : inport{In<BoolData>{this, kInLhs}, In<BoolData>{this, kInRhs}},
        outport{Out<BoolData>{this, kOutResult}} {
    setTypeId(kTypeId);
  }

  unsigned int nFixedPorts(PortType port_type) const override {
    switch (port_type) {
      case PortType::In:
        return kInputCount;
      case PortType::Out:
        return kOutputCount;
    }
    return 0;
  }

  NodeDataType fixedDataType(PortType, unsigned int) const override {
    return BoolData{}.type();
  }

  const char* fixedPortId(PortType port_type, unsigned int index) const override {
    if (port_type == PortType::In && index == kInLhs) {
      return "lhs";
    }
    if (port_type == PortType::In && index == kInRhs) {
      return "rhs";
    }
    if (port_type == PortType::Out && index == kOutResult) {
      return "result";
    }
    return "";
  }

  const char* fixedPortCaption(PortType port_type,
                               unsigned int index) const override {
    return fixedPortId(port_type, index);
  }

  void compute() override {
    const bool lhs = detail::ReadBoolInput(this, kInLhs, _lhs);
    const bool rhs = detail::ReadBoolInput(this, kInRhs, _rhs);
    _out = std::make_shared<BoolData>(lhs && rhs);
  }

  void onSetInPortData(unsigned int index,
                       std::shared_ptr<NodeData> data) override {
    if (index == kInLhs) {
      _lhs = std::move(data);
    } else if (index == kInRhs) {
      _rhs = std::move(data);
    }
  }

  std::shared_ptr<NodeData> getOutPortData(unsigned int index) override {
    return index == kOutResult ? _out : nullptr;
  }

  InPort inport;
  OutPort outport;

 private:
  std::weak_ptr<NodeData> _lhs;
  std::weak_ptr<NodeData> _rhs;
  std::shared_ptr<NodeData> _out;
};

/** \brief 谓词原语：两个 bool 端口输入求逻辑或。 */
class BoolOr : public Node {
 public:
  static constexpr const char* kTypeId = "BoolOr";
  static constexpr unsigned int kInLhs = 0;
  static constexpr unsigned int kInRhs = 1;
  static constexpr unsigned int kOutResult = 0;
  static constexpr unsigned int kInputCount = 2;
  static constexpr unsigned int kOutputCount = 1;

  struct InPort {
    In<BoolData> lhs;
    In<BoolData> rhs;
  };
  struct OutPort {
    Out<BoolData> result;
  };

  BoolOr()
      : inport{In<BoolData>{this, kInLhs}, In<BoolData>{this, kInRhs}},
        outport{Out<BoolData>{this, kOutResult}} {
    setTypeId(kTypeId);
  }

  unsigned int nFixedPorts(PortType port_type) const override {
    switch (port_type) {
      case PortType::In:
        return kInputCount;
      case PortType::Out:
        return kOutputCount;
    }
    return 0;
  }

  NodeDataType fixedDataType(PortType, unsigned int) const override {
    return BoolData{}.type();
  }

  const char* fixedPortId(PortType port_type, unsigned int index) const override {
    if (port_type == PortType::In && index == kInLhs) {
      return "lhs";
    }
    if (port_type == PortType::In && index == kInRhs) {
      return "rhs";
    }
    if (port_type == PortType::Out && index == kOutResult) {
      return "result";
    }
    return "";
  }

  const char* fixedPortCaption(PortType port_type,
                               unsigned int index) const override {
    return fixedPortId(port_type, index);
  }

  void compute() override {
    const bool lhs = detail::ReadBoolInput(this, kInLhs, _lhs);
    const bool rhs = detail::ReadBoolInput(this, kInRhs, _rhs);
    _out = std::make_shared<BoolData>(lhs || rhs);
  }

  void onSetInPortData(unsigned int index,
                       std::shared_ptr<NodeData> data) override {
    if (index == kInLhs) {
      _lhs = std::move(data);
    } else if (index == kInRhs) {
      _rhs = std::move(data);
    }
  }

  std::shared_ptr<NodeData> getOutPortData(unsigned int index) override {
    return index == kOutResult ? _out : nullptr;
  }

  InPort inport;
  OutPort outport;

 private:
  std::weak_ptr<NodeData> _lhs;
  std::weak_ptr<NodeData> _rhs;
  std::shared_ptr<NodeData> _out;
};

/** \brief 谓词原语：单个 bool 端口输入求逻辑非。 */
class BoolNot : public Node {
 public:
  static constexpr const char* kTypeId = "BoolNot";
  static constexpr unsigned int kInValue = 0;
  static constexpr unsigned int kOutResult = 0;
  static constexpr unsigned int kInputCount = 1;
  static constexpr unsigned int kOutputCount = 1;

  struct InPort {
    In<BoolData> value;
  };
  struct OutPort {
    Out<BoolData> result;
  };

  BoolNot()
      : inport{In<BoolData>{this, kInValue}},
        outport{Out<BoolData>{this, kOutResult}} {
    setTypeId(kTypeId);
  }

  unsigned int nFixedPorts(PortType port_type) const override {
    switch (port_type) {
      case PortType::In:
        return kInputCount;
      case PortType::Out:
        return kOutputCount;
    }
    return 0;
  }

  NodeDataType fixedDataType(PortType, unsigned int) const override {
    return BoolData{}.type();
  }

  const char* fixedPortId(PortType port_type, unsigned int index) const override {
    if (port_type == PortType::In && index == kInValue) {
      return "value";
    }
    if (port_type == PortType::Out && index == kOutResult) {
      return "result";
    }
    return "";
  }

  const char* fixedPortCaption(PortType port_type,
                               unsigned int index) const override {
    return fixedPortId(port_type, index);
  }

  void compute() override {
    const bool value = detail::ReadBoolInput(this, kInValue, _in);
    _out = std::make_shared<BoolData>(!value);
  }

  void onSetInPortData(unsigned int index,
                       std::shared_ptr<NodeData> data) override {
    if (index == kInValue) {
      _in = std::move(data);
    }
  }

  std::shared_ptr<NodeData> getOutPortData(unsigned int index) override {
    return index == kOutResult ? _out : nullptr;
  }

  InPort inport;
  OutPort outport;

 private:
  std::weak_ptr<NodeData> _in;
  std::shared_ptr<NodeData> _out;
};

// 旧名过渡：源码里仍可用旧类名，新代码用 UE 命名。
using ConditionNode = BranchNode;
using CountedConditionNode = ForLoopNode;

}  // namespace tg
