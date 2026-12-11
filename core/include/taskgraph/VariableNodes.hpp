#pragma once
#include <memory>
#include <string>
#include <variant>

#include "taskgraph/Error.hpp"
#include "taskgraph/Graph.hpp"
#include "taskgraph/Node.hpp"

namespace tg {

/** \brief Get/Set 引用变量名所用的原生属性名。 */
inline constexpr const char* kVariableNameProperty = "variable";

/** \brief 通用变量读取节点（类型擦除）。
 *
 *  纯数据源：不 lower、没有 exec 引脚，pull 时直接读所属图的运行期变量存储。
 *  输出端口类型由变量表的 NodeDataType 推导，应用不需要为每种数据类型派生。
 */
class VariableGetNode : public Node {
 public:
  static constexpr const char* kTypeId = "VariableGetNode";
  static constexpr unsigned int kOutValue = 0;
  static constexpr unsigned int kOutputCount = 1;
  static constexpr const char* kOutValueId = "value";

  VariableGetNode() {
    setTypeId(kTypeId);
    // 变量名是图内标识符，不是工程相对路径。
    PropertyHints hints;
    hints.editor = PropertyEditor::Text;
    hints.is_project_path = false;
    hints.text.description_en = "Graph variable read by this node.";
    hints.text.description_zh = "本节点读取的图级变量。";
    _variable = addProperty(kVariableNameProperty, std::string{}, hints);
  }

  unsigned int nFixedPorts(PortType port_type) const override {
    return port_type == PortType::Out ? kOutputCount : 0;
  }

  NodeDataType fixedDataType(PortType port_type,
                             unsigned int index) const override {
    if (port_type != PortType::Out || index != kOutValue) {
      return {};
    }
    const Graph* const graph = owningGraph();
    if (graph == nullptr) {
      return {};
    }
    const GraphVariable* const variable =
        graph->findGraphVariable(variableName());
    return variable != nullptr ? variable->type : NodeDataType{};
  }

  const char* fixedPortId(PortType port_type,
                          unsigned int index) const override {
    return port_type == PortType::Out && index == kOutValue ? kOutValueId : "";
  }

  const char* fixedPortCaption(PortType port_type,
                               unsigned int index) const override {
    return fixedPortId(port_type, index);
  }

  bool isPureDataSource() const override { return true; }

  bool isVariableReader() const override { return true; }

  std::string variableName() const override {
    const auto* const text = std::get_if<std::string>(&_variable->value);
    return text != nullptr ? *text : std::string{};
  }

  /** \brief 设置引用的变量名；界面与工程载入都走这里。 */
  void setVariable(std::string name) { _variable->value = std::move(name); }

  void setVariableName(std::string name) override {
    setVariable(std::move(name));
  }

  void compute() override {}

  void onSetInPortData(unsigned int, std::shared_ptr<NodeData>) override {}

  std::shared_ptr<NodeData> getOutPortData(unsigned int index) override {
    if (index != kOutValue) {
      return nullptr;
    }
    Graph* const graph = owningGraph();
    if (graph == nullptr) {
      return nullptr;
    }
    return graph->readGraphVariable(variableName());
  }

 private:
  std::shared_ptr<Property> _variable;
};

/** \brief 通用变量写入节点（类型擦除）。
 *
 *  普通 task：compute 把输入 NodeData 写进所属图的运行期存储。输入端口固定为
 *  端口露面（写属性需要类型提供者把 PropertyValue 转回 NodeData，核心不假设）。
 *  多个写者按控制顺序执行时最后一次写入生效。
 */
class VariableSetNode : public Node {
 public:
  static constexpr const char* kTypeId = "VariableSetNode";
  static constexpr unsigned int kInValue = 0;
  static constexpr unsigned int kInputCount = 1;
  static constexpr const char* kInValueId = "value";

  VariableSetNode() {
    setTypeId(kTypeId);
    // 变量名是图内标识符，不是工程相对路径。
    PropertyHints hints;
    hints.editor = PropertyEditor::Text;
    hints.is_project_path = false;
    hints.text.description_en = "Graph variable written by this node.";
    hints.text.description_zh = "本节点写入的图级变量。";
    _variable = addProperty(kVariableNameProperty, std::string{}, hints);
  }

  unsigned int nFixedPorts(PortType port_type) const override {
    return port_type == PortType::In ? kInputCount : 0;
  }

  NodeDataType fixedDataType(PortType port_type,
                             unsigned int index) const override {
    if (port_type != PortType::In || index != kInValue) {
      return {};
    }
    Graph* const graph = owningGraph();
    if (graph == nullptr) {
      return {};
    }
    const GraphVariable* const variable =
        graph->findGraphVariable(variableName());
    return variable != nullptr ? variable->type : NodeDataType{};
  }

  const char* fixedPortId(PortType port_type,
                          unsigned int index) const override {
    return port_type == PortType::In && index == kInValue ? kInValueId : "";
  }

  const char* fixedPortCaption(PortType port_type,
                               unsigned int index) const override {
    return fixedPortId(port_type, index);
  }

  bool isVariableWriter() const override { return true; }

  // 写入需要 NodeData；属性露面的 PropertyValue 无法在核心转成具体类型。
  bool allowsPropertyPresentation(unsigned int) const override { return false; }

  std::string variableName() const override {
    const auto* const text = std::get_if<std::string>(&_variable->value);
    return text != nullptr ? *text : std::string{};
  }

  /** \brief 设置引用的变量名；界面与工程载入都走这里。 */
  void setVariable(std::string name) { _variable->value = std::move(name); }

  void setVariableName(std::string name) override {
    setVariable(std::move(name));
  }

  void compute() override {
    Graph* const graph = owningGraph();
    if (graph == nullptr) {
      throw NodeError("Node '" + getName() + "' is not attached to a graph");
    }
    const auto data = _in.lock();
    if (data == nullptr) {
      throw NodeError("Node '" + getName() + "' input has no data");
    }
    if (!graph->writeGraphVariable(variableName(), data)) {
      throw NodeError("Node '" + getName() + "' cannot write variable '" +
                      variableName() + "'");
    }
  }

  void onSetInPortData(unsigned int index,
                       std::shared_ptr<NodeData> data) override {
    if (index == kInValue) {
      _in = std::move(data);
    }
  }

  std::shared_ptr<NodeData> getOutPortData(unsigned int) override {
    return nullptr;
  }

 private:
  std::shared_ptr<Property> _variable;
  std::weak_ptr<NodeData> _in;
};

}  // namespace tg
