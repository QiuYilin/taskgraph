#pragma once

#include "PortPin.hpp"
#include "ThemeStyle.hpp"
#include <imgui.h>
#include <imgui-node-editor/imgui_node_editor.h>

#include <algorithm>

#include "taskgraph/taskgraph.hpp"

// 画布节点角色外形：入口、条件与变量 Get/Set 的角色色、边框与标题色带。

enum class FlowNodeChromeRole { Normal, Entry, Condition, Variable };

struct FlowNodeChrome {
  FlowNodeChromeRole role = FlowNodeChromeRole::Normal;
  bool has_accent = false;
  ImVec4 accent;
  float rounding_epx = 0.0f;
};

// 入口优先、条件其次、变量再次，其余是普通节点。
inline FlowNodeChromeRole FlowNodeChromeRoleOf(const tg::Node& node) {
  if (node.isStartNode()) {
    return FlowNodeChromeRole::Entry;
  }
  if (node.isConditionNode()) {
    return FlowNodeChromeRole::Condition;
  }
  if (node.isVariableReader() || node.isVariableWriter()) {
    return FlowNodeChromeRole::Variable;
  }
  return FlowNodeChromeRole::Normal;
}

// 变量 Get 读输出类型，Set 读输入类型；其它节点没有类型。
inline tg::NodeDataType FlowNodeChromeVariableType(const tg::Node& node) {
  constexpr unsigned int kVariableValuePort = 0;
  if (node.isVariableReader()) {
    return node.fixedDataType(tg::PortType::Out, kVariableValuePort);
  }
  if (node.isVariableWriter()) {
    return node.fixedDataType(tg::PortType::In, kVariableValuePort);
  }
  return {};
}

// 入口 / 条件用控制色，变量用数据类型色；类型为空退回次要文字色。
inline ImVec4 FlowNodeChromeAccent(const tg::Node& node) {
  if (node.isStartNode() || node.isConditionNode()) {
    return ToImVec4(theme_detail::CurrentTokens().control_edge);
  }
  if (!node.isVariableReader() && !node.isVariableWriter()) {
    return ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
  }
  const tg::NodeDataType type = FlowNodeChromeVariableType(node);
  if (type.id.empty()) {
    return ToImVec4(theme_detail::CurrentTokens().description_foreground);
  }
  return ColorForPortType(type);
}

// 按角色填标题色带、边框色和圆角；普通节点不给强调。
inline FlowNodeChrome FlowNodeChromeFor(const tg::Node& node,
                                        [[maybe_unused]] float ui_scale) {
  FlowNodeChrome chrome;
  chrome.role = FlowNodeChromeRoleOf(node);
  switch (chrome.role) {
    case FlowNodeChromeRole::Entry:
      chrome.has_accent = true;
      chrome.accent = FlowNodeChromeAccent(node);
      chrome.rounding_epx = kFlowControlNodeRoundingEpx;
      break;
    case FlowNodeChromeRole::Condition:
      chrome.has_accent = true;
      chrome.accent = FlowNodeChromeAccent(node);
      chrome.rounding_epx = kFlowControlNodeRoundingEpx;
      break;
    case FlowNodeChromeRole::Variable:
      chrome.has_accent = true;
      chrome.accent = FlowNodeChromeAccent(node);
      chrome.rounding_epx = kFlowVariableNodeRoundingEpx;
      break;
    case FlowNodeChromeRole::Normal:
    default:
      chrome.rounding_epx = kControlCornerRadiusEpx;
      break;
  }
  return chrome;
}

// 在节点背景层画顶部标题色带，坐标是画布局部坐标。
inline void DrawFlowNodeHeaderBand(ax::NodeEditor::NodeId node_id,
                                   const ImVec4& accent, float rounding_epx,
                                   float ui_scale,
                                   float header_bottom_canvas_y) {
  if (!ImGui::IsItemVisible()) {
    return;
  }
  ImDrawList* const draw_list =
      ax::NodeEditor::GetNodeBackgroundDrawList(node_id);
  if (draw_list == nullptr) {
    return;
  }
  const ImVec2 size = ax::NodeEditor::GetNodeSize(node_id);
  if (size.x <= 0.0f || size.y <= 0.0f) {
    return;
  }
  const ImVec2 position = ax::NodeEditor::GetNodePosition(node_id);
  const float bottom =
      (std::min)(header_bottom_canvas_y, position.y + size.y);
  if (bottom <= position.y) {
    return;
  }
  const ImU32 fill = ImGui::ColorConvertFloat4ToU32(
      ImVec4(accent.x, accent.y, accent.z, kFlowNodeHeaderAlpha));
  draw_list->AddRectFilled(
      position, ImVec2(position.x + size.x, bottom), fill,
      rounding_epx * ui_scale, ImDrawFlags_RoundCornersTop);
}
