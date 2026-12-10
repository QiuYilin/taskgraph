#pragma once

#include "Theme.hpp"
#include "ThemeStyle.hpp"
#include "PortPin.hpp"
#include "PortRow.hpp"
#include "UiScale.hpp"
#include "WorkbenchClipboard.hpp"
#include <imgui.h>
#include <imgui-node-editor/imgui_node_editor.h>

#include <algorithm>
#include <map>
#include <utility>
#include <vector>

#include "taskgraph/taskgraph.hpp"

// 画布 exec 引脚：普通节点一入一出，分支/循环节点分两支，Start 只有输出且可多条出边。

enum class ControlPinRole { Input, ThenOut, ElseOut, PlainOut };

// 一个控制引脚的身份：节点 + 角色。地址由注册表持有，作为 PinId 使用。
struct ControlPinKey {
  const tg::Node* node = nullptr;
  ControlPinRole role = ControlPinRole::Input;
};

inline bool ControlPinIsOutput(ControlPinRole role) {
  return role != ControlPinRole::Input;
}

// 节点是否画 exec 输入：Start 与纯数据源都没有控制输入。
inline bool ControlPinHasInput(const tg::Node& node) {
  return !node.isStartNode() && !node.isPureDataSource();
}

// 节点的 exec 输出角色：条件节点分 then/else，纯数据源没有，其余一个普通输出。
inline std::vector<ControlPinRole> ControlPinOutputRoles(const tg::Node& node) {
  if (node.isPureDataSource()) {
    return {};
  }
  if (node.isConditionNode()) {
    return {ControlPinRole::ThenOut, ControlPinRole::ElseOut};
  }
  return {ControlPinRole::PlainOut};
}

// 一条已有控制边的源引脚角色：普通源恒为 PlainOut，条件源按 branch 选。
inline ControlPinRole ControlPinSourceRole(const tg::Node& node, int branch) {
  if (!node.isConditionNode()) {
    return ControlPinRole::PlainOut;
  }
  return branch == kControlElseBranch ? ControlPinRole::ElseOut
                                      : ControlPinRole::ThenOut;
}

inline const char* ControlPinCaption(ControlPinRole role,
                                     const tg::Node& node) {
  switch (role) {
    case ControlPinRole::Input:
      return "in";
    case ControlPinRole::ThenOut:
      return node.execOutputCaption(kControlThenBranch);
    case ControlPinRole::ElseOut:
      return node.execOutputCaption(kControlElseBranch);
    case ControlPinRole::PlainOut:
      return "exec";
  }
  return "exec";
}

// 引脚悬停提示的完整角色名，替代节点内不再绘制的 in / exec 文字。
inline const char* ControlPinTooltip(ControlPinRole role,
                                     const tg::Node& node) {
  switch (role) {
    case ControlPinRole::Input:
      return "Exec input";
    case ControlPinRole::ThenOut:
      return node.execOutputTooltip(kControlThenBranch);
    case ControlPinRole::ElseOut:
      return node.execOutputTooltip(kControlElseBranch);
    case ControlPinRole::PlainOut:
      return "Exec output";
  }
  return "Exec";
}

// 控制边用当前主题的语义色，和数据边的类型色区分。
inline ImVec4 ControlEdgeColor() {
  return ToImVec4(theme_detail::CurrentTokens().control_edge);
}

// 弱控制边改用控制色的半透明版本，靠颜色和粗细和 Strong 区分。
inline ImVec4 ControlEdgeWeakColor() {
  return ToImVec4(theme_detail::CurrentTokens().control_edge_weak);
}

// 弱边仍走 node editor 原生 Link，只把线画细；命中、选择、删除都由库处理。
inline constexpr float kWeakControlLinkThickness =
    kDefaultLinkThickness * kWeakControlEdgeWidthRatio;

inline const char* ControlJoinBadgeText(tg::ControlJoinState state) {
  switch (state) {
    case tg::ControlJoinState::All:
      return "All";
    case tg::ControlJoinState::Any:
      return "Any";
    case tg::ControlJoinState::Mixed:
      return "Mixed";
    case tg::ControlJoinState::None:
      break;
  }
  return "";
}

// 控制引脚的身份缓存：地址稳定，PinId 只认这里登记过的 key。
class ControlPinRegistry {
 public:
  // 按 (node, role) 取 key；第一次出现时登记，之后复用同一地址。
  const ControlPinKey* KeyFor(const tg::Node* node, ControlPinRole role) {
    const auto found = _keys.find({node, role});
    if (found != _keys.end()) {
      return &found->second;
    }
    const auto inserted = _keys.emplace(std::make_pair(node, role),
                                        ControlPinKey{node, role});
    return &inserted.first->second;
  }

  // PinId 反查：只有登记过的地址才算控制引脚，避免把数据 Port* 误判。
  const ControlPinKey* FromPointer(const void* pointer) const {
    if (pointer == nullptr) {
      return nullptr;
    }
    for (const auto& entry : _keys) {
      if (&entry.second == pointer) {
        return &entry.second;
      }
    }
    return nullptr;
  }

  // 节点删除、换图或换工程后清空，避免地址复用让新节点继承旧身份。
  void Clear() { _keys.clear(); }

 private:
  std::map<std::pair<const tg::Node*, ControlPinRole>, ControlPinKey> _keys;
};

inline constexpr float kControlPinSlotWidthEpx = 14.0f;
inline constexpr float kControlPinSlotHeightEpx = 14.0f;
inline constexpr float kControlPinGlyphHalfEpx = 5.0f;
inline constexpr int kControlPinTriangleVertexCount = 3;

// 色形三角形的三个顶点：输入与输出统一画右向三角。
inline void ControlPinTriangleVertices(
    const ImVec2& center, float half,
    ImVec2 (&points)[kControlPinTriangleVertexCount]) {
  points[0] = ImVec2(center.x - half, center.y - half);
  points[1] = ImVec2(center.x - half, center.y + half);
  points[2] = ImVec2(center.x + half, center.y);
}

// 画一个 exec 引脚：只画三角色形，角色名改由悬停 tooltip 显示。
inline void DrawControlPinRow(ControlPinRole role, const tg::Node& node,
                              float ui_scale) {
  const float slot_width = kControlPinSlotWidthEpx * ui_scale;
  const float slot_height = kControlPinSlotHeightEpx * ui_scale;
  const ImVec2 slot_min = ImGui::GetCursorScreenPos();
  // 先放行占位，引脚矩形才算得准；再把枢轴对到色形中心。
  ImGui::Dummy(ImVec2(slot_width, slot_height));
  const ImVec2 center(slot_min.x + slot_width * 0.5f,
                      slot_min.y + slot_height * 0.5f);
  ax::NodeEditor::PinPivotRect(center, center);

  ImDrawList* const draw_list = ImGui::GetWindowDrawList();
  if (draw_list != nullptr) {
    const ImU32 fill =
        ImGui::ColorConvertFloat4ToU32(ControlEdgeColor());
    const float half = kControlPinGlyphHalfEpx * ui_scale;
    // 控制引脚统一画右向三角，和不带方向的圆形数据针脚区分。
    ImVec2 points[kControlPinTriangleVertexCount];
    ControlPinTriangleVertices(center, half, points);
    draw_list->AddConvexPolyFilled(points, kControlPinTriangleVertexCount,
                                   fill);
  }
  // 悬停引脚时说明它是输入、输出还是条件分支。
  if (ImGui::IsItemHovered()) {
    // 节点编辑器把画布坐标当布局坐标，tooltip 要锚到转换后的屏幕矩形。
    const ImVec2 item_min = ax::NodeEditor::CanvasToScreen(slot_min);
    const ImVec2 item_max = ax::NodeEditor::CanvasToScreen(
        ImVec2(slot_min.x + slot_width, slot_min.y + slot_height));
    ShowAnchoredTextTooltip(
        ControlPinTooltip(role, node), item_min, item_max, ui_scale,
        ToImVec4(theme_detail::CurrentTokens().editor_foreground));
  }
}
