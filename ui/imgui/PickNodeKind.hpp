#pragma once

#include "I18n.hpp"
#include "NodeHelp.hpp"
#include "ThemeStyle.hpp"
#include "UiScale.hpp"

#include <algorithm>
#include <string>

// 节点种类弹窗。在主侧栏窗口的 ID 栈里 BeginPopup。

// 节点种类选择浮层：过滤框与紧凑整行 Selectable；悬停行只记录说明，
// 真正的浮窗在 PostRender 里画，避免嵌进主侧栏或 popup 栈。
inline void Ui::ShowPickNodeKindPopup(
    const std::vector<std::shared_ptr<tg::Graph>>& graphs) {
  const float ui_scale = UiScale();
  // 每帧先清空；下面命中悬停再写回。
  _pick_description_open = false;
  ImGui::SetNextWindowSizeConstraints(
      ImVec2(kPickNodeKindMinWidthEpx * ui_scale, 0.0f),
      ImVec2(FLT_MAX, FLT_MAX));

  // 悬停说明与 Quick Pick 的矩形要留给 PostRender。
  bool hovered = false;
  std::string hovered_caption;
  std::string hovered_description;
  ImVec2 hovered_row_min{};
  ImVec2 popup_pos{};
  ImVec2 popup_size{};
  const ImGuiViewport* popup_viewport = nullptr;

  PushQuickPickStyle();
  const bool popup_open = ImGui::BeginPopup(kPickNodeKindPopupId);
  if (popup_open) {
    if (_focus.pick_filter_focus()) {
      ImGui::SetKeyboardFocusHere();
      _focus.pick_filter_focus() = false;
    }
    constexpr std::size_t kTextTerminatorSize = 1;
    if (_focus.pick_filter().capacity() < kPickNodeKindFilterMinCapacity) {
      _focus.pick_filter().reserve(kPickNodeKindFilterMinCapacity);
    }
    const std::size_t filter_buffer_size =
        _focus.pick_filter().capacity() + kTextTerminatorSize;
    ImGui::SetNextItemWidth(-FLT_MIN);
    ImGui::InputTextWithHint(
        "##PickNodeKindFilter", tg::ui::Tr(kPickNodeKindFilterHint),
        _focus.pick_filter().data(), filter_buffer_size,
        ImGuiInputTextFlags_CallbackResize, ResizePropertyText,
        &_focus.pick_filter());
    ImGui::Separator();
    int visible_count = 0;
    const auto& node_types = _controller.nodeTypes();
    // 先按首次出现顺序收集规范类别，再逐组输出；同类别可交错注册。
    std::vector<std::string> categories;
    for (const tg::NodeTypeInfo& kind : node_types) {
      if (std::find(categories.begin(), categories.end(), kind.category) ==
          categories.end()) {
        categories.push_back(kind.category);
      }
    }
    // 过滤同时匹配英文 caption 和本地化分类名。
    const auto matches = [this](const tg::NodeTypeInfo& kind) {
      return LabelMatchesFilter(kind.caption, _focus.pick_filter()) ||
             LabelMatchesFilter(std::string(tg::ui::NodeCategoryLabel(kind)),
                                _focus.pick_filter());
    };
    for (const std::string& category : categories) {
      int group_matches = 0;
      for (const tg::NodeTypeInfo& kind : node_types) {
        if (kind.category == category && matches(kind)) {
          ++group_matches;
        }
      }
      // 过滤后为空的组连标题都不画。
      if (group_matches == 0) {
        continue;
      }
      // 空类别是默认组，不画标题。
      if (!category.empty()) {
        std::string group_label = category;
        // 分类中文名来自注册表的 category_zh；没有则沿用英文规范键。
        for (const tg::NodeTypeInfo& kind : node_types) {
          if (kind.category == category) {
            group_label = std::string(tg::ui::NodeCategoryLabel(kind));
            break;
          }
        }
        ImGui::TextDisabled("%s", tg::ui::Tr(group_label).c_str());
      }
      for (const tg::NodeTypeInfo& kind : node_types) {
        if (kind.category != category) {
          continue;
        }
        if (!matches(kind)) {
          continue;
        }
        ++visible_count;
        if (!ImGui::Selectable(kind.caption.c_str(), false,
                               ImGuiSelectableFlags_SpanAllColumns)) {
          // 过滤框持有 ActiveId，IsItemHovered 会把它当阻塞；
          // 这里只判断鼠标是否在本行矩形内，弹窗本身已是最上层。
          const ImVec2 row_min = ImGui::GetItemRectMin();
          const ImVec2 row_max = ImGui::GetItemRectMax();
          if (ImGui::IsMouseHoveringRect(row_min, row_max)) {
            hovered = true;
            hovered_caption = kind.caption;
            hovered_description =
                std::string(tg::ui::NodeDescriptionText(kind));
            hovered_row_min = row_min;
          }
          continue;
        }
        if (ArmPickedNodeKind(graphs, _focus, kind.type_id, kind.caption)) {
          _armed_placement_waits_for_release = true;
        }
        ImGui::CloseCurrentPopup();
      }
    }
    if (visible_count == 0) {
      ImGui::TextDisabled("%s", tg::ui::Tr(kPickNodeKindEmptyLabel));
    }
    popup_pos = ImGui::GetWindowPos();
    popup_size = ImGui::GetWindowSize();
    popup_viewport = ImGui::GetWindowViewport();
    ImGui::EndPopup();
  }
  PopQuickPickStyle();

  // 离开列表行或 Quick Pick 关闭时都不留下说明。
  if (!popup_open || !hovered || popup_viewport == nullptr) {
    return;
  }
  _pick_description_open = true;
  _pick_description_frame = ImGui::GetFrameCount();
  _pick_description_caption = std::move(hovered_caption);
  _pick_description_text = std::move(hovered_description);
  _pick_description_row_min = hovered_row_min;
  _pick_description_popup_pos = popup_pos;
  _pick_description_popup_size = popup_size;
  _pick_description_work_pos = popup_viewport->WorkPos;
  _pick_description_work_size = popup_viewport->WorkSize;
  _pick_description_viewport_id = popup_viewport->ID;
}

// 由 PostRender 在最外层调用：Quick Pick 行右侧的只读说明浮窗。
inline void Ui::ShowPickNodeDescriptionWindow() {
  if (!_pick_description_open ||
      _pick_description_frame != ImGui::GetFrameCount()) {
    return;
  }
  const float ui_scale = UiScale();
  const ImGuiStyle& style = ImGui::GetStyle();
  const ImVec2 work_pos = _pick_description_work_pos;
  const ImVec2 work_size = _pick_description_work_size;
  const float gap = kPickNodeKindDescriptionGapEpx * ui_scale;
  const float width =
      (std::min)(kPickNodeKindDescriptionWidthEpx * ui_scale, work_size.x);
  const std::string wrap_text =
      _pick_description_text.empty()
          ? std::string(tg::ui::Tr("No description available"))
          : _pick_description_text;
  const float wrap_width = width - style.WindowPadding.x * 2.0f;
  const float description_height =
      ImGui::CalcTextSize(wrap_text.c_str(), nullptr, false, wrap_width).y;
  const float estimated_height = description_height +
                                 style.WindowPadding.y * 2.0f +
                                 ImGui::GetTextLineHeight() +
                                 style.ItemSpacing.y * 2.0f + 1.0f;

  // 右侧放不下就翻到左边，再夹进工作区。
  float x = _pick_description_popup_pos.x + _pick_description_popup_size.x + gap;
  if (x + width > work_pos.x + work_size.x) {
    x = _pick_description_popup_pos.x - gap - width;
  }
  const float max_x = (std::max)(work_pos.x, work_pos.x + work_size.x - width);
  x = std::clamp(x, work_pos.x, max_x);
  const float max_y =
      (std::max)(work_pos.y, work_pos.y + work_size.y - estimated_height);
  const float y =
      std::clamp(_pick_description_row_min.y, work_pos.y, max_y);

  if (_pick_description_viewport_id != 0) {
    ImGui::SetNextWindowViewport(_pick_description_viewport_id);
  }
  ImGui::SetNextWindowPos(ImVec2(x, y), ImGuiCond_Always);
  ImGui::SetNextWindowSizeConstraints(ImVec2(width, 0.0f),
                                      ImVec2(width, FLT_MAX));
  // NoInputs / NoFocusOnAppearing / NoNav 已保证不抢焦点；
  // 不能加 NoBringToFrontOnFocus，那会把窗口 push_front 画在最底层。
  const ImGuiWindowFlags flags =
      ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoInputs |
      ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
      ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking |
      ImGuiWindowFlags_AlwaysAutoResize;
  PushQuickPickStyle();
  ImGui::PushStyleColor(ImGuiCol_WindowBg,
                        ImGui::GetStyleColorVec4(ImGuiCol_PopupBg));
  ImGui::PushStyleColor(
      ImGuiCol_Border,
      ToImVec4(theme_detail::CurrentTokens().menu_border));
  ImGui::PushStyleColor(
      ImGuiCol_Text,
      ToImVec4(theme_detail::CurrentTokens().description_foreground));
  // Begin / End：Quick Pick 右侧只读说明浮窗；稳定 ID 固定。
  if (ImGui::Begin("###PickNodeKindDescription", nullptr, flags)) {
    ImGui::TextUnformatted(_pick_description_caption.c_str());
    ImGui::Separator();
    ImGui::TextWrapped("%s", wrap_text.c_str());
  }
  ImGui::End();
  ImGui::PopStyleColor(3);
  PopQuickPickStyle();
}
