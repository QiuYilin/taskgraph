#pragma once

#include <QtNodes/NodeData>

#include <QString>

#include "taskgraph/taskgraph.hpp"

// QtNodes 的 ConnectionId 没有 branch 字段：exec 端口追加在数据端口之后，
// 控制边的 then/else 由输出端口下标区分。这里是唯一映射来源。
inline constexpr const char* kControlPortDataTypeId = "exec";
inline constexpr int kExecPlainBranch = 0;
inline constexpr int kExecThenBranch = 0;
inline constexpr int kExecElseBranch = 1;

inline bool NodeHasControlInput(const tg::Node& node) {
  return !node.isStartNode() && !node.isPureDataSource();
}

inline unsigned int ControlInputCount(const tg::Node& node) {
  return NodeHasControlInput(node) ? 1u : 0u;
}

inline unsigned int ControlOutputCount(const tg::Node& node) {
  if (node.isPureDataSource()) {
    return 0;
  }
  return node.isConditionNode() ? 2u : 1u;
}

inline unsigned int ControlInputPortIndex(unsigned int visible_input_count) {
  return visible_input_count;
}

inline bool IsControlInputPort(const tg::Node& node,
                               unsigned int visible_input_count,
                               unsigned int index) {
  return NodeHasControlInput(node) && index == visible_input_count;
}

inline unsigned int ControlOutputPortIndex(const tg::Node& node, int branch) {
  const unsigned int base = node.outputPortCount();
  if (!node.isConditionNode()) {
    return base;
  }
  return base + (branch == kExecElseBranch ? 1u : 0u);
}

inline bool IsControlOutputPort(const tg::Node& node, unsigned int index) {
  const unsigned int base = node.outputPortCount();
  return index >= base && index < base + ControlOutputCount(node);
}

inline int ControlBranchForOutput(const tg::Node& node, unsigned int index) {
  if (!node.isConditionNode()) {
    return kExecPlainBranch;
  }
  return index == node.outputPortCount() ? kExecThenBranch : kExecElseBranch;
}

inline const char* ControlInputCaption() { return "exec"; }

inline const char* ControlOutputCaption(const tg::Node& node, int branch) {
  if (!node.isConditionNode()) {
    return "exec";
  }
  return node.execOutputCaption(branch);
}

inline QtNodes::NodeDataType ControlPortDataType() {
  return QtNodes::NodeDataType{QString::fromLatin1(kControlPortDataTypeId),
                               QString()};
}
