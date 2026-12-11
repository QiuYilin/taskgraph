#pragma once

#include "Theme.hpp"
#include "ThemeStyle.hpp"
#include "UiScale.hpp"

#include <imgui.h>

#include <algorithm>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// 控件高度按字号的比例表达；宽度仍可用有效像素固定。
inline constexpr float kStandardControlHeightRatio =
    static_cast<float>(kStandardControlHeightEpx) /
    static_cast<float>(kBodyFontSizeEpx);
inline constexpr float kOutputControlHeightRatio =
    static_cast<float>(kOutputToolbarHeightEpx) /
    static_cast<float>(kBodyFontSizeEpx);
inline constexpr float kCheckboxSizeRatio =
    static_cast<float>(kOutputCheckboxSizeEpx) /
    static_cast<float>(kBodyFontSizeEpx);

// 统一复选框：勾线按方框边长的比例取点，边框与勾线用有效像素。
inline constexpr float kOutputCheckboxLabelGapEpx = 4.0f;
inline constexpr float kOutputCheckboxCheckStartX = 0.22f;
inline constexpr float kOutputCheckboxCheckStartY = 0.52f;
inline constexpr float kOutputCheckboxCheckMidX = 0.42f;
inline constexpr float kOutputCheckboxCheckMidY = 0.72f;
inline constexpr float kOutputCheckboxCheckEndX = 0.78f;
inline constexpr float kOutputCheckboxCheckEndY = 0.28f;
inline constexpr float kOutputCheckboxBorderEpx = 1.0f;
inline constexpr float kOutputCheckboxLineThicknessEpx = 2.0f;
// 浮动工具窗口：离视口边留两倍边距，默认位置居中。
inline constexpr float kFloatingWindowMarginCount = 2.0f;
inline constexpr float kFloatingWindowCenterRatio = 0.5f;
inline constexpr float kFloatingWindowDefaultWidthEpx = 720.0f;
inline constexpr float kFloatingWindowDefaultHeightEpx = 540.0f;
inline constexpr float kFloatingWindowMarginEpx = 24.0f;
// 按钮：2epx 圆角、1epx 描边。
inline constexpr float kButtonCornerRadiusEpx = 2.0f;
inline constexpr float kButtonBorderSizeEpx = 1.0f;
// 下拉框 chevron：以框高中心为原点的小折线。
inline constexpr float kThemedComboChevronHalfEpx = 3.0f;
inline constexpr float kThemedComboChevronThicknessEpx = 1.5f;
// 浮动预览：标题略大，正文与元信息留白；最高占视口 40%。
inline constexpr float kHoverPreviewTitleScale = 1.25f;
inline constexpr float kHoverPreviewMetaGapEpx = 4.0f;
inline constexpr float kHoverPreviewBodyGapEpx = 12.0f;
inline constexpr float kHoverPreviewMaxHeightRatio = 0.4f;

struct WidgetMetrics {
  float height_ratio = kStandardControlHeightRatio;
  float width_epx = 0.0f;
  bool fill_width = false;
};

inline constexpr WidgetMetrics kCheckboxMetrics{kCheckboxSizeRatio, 0.0f,
                                                false};

// Push/Pop 成对绑定，析构时必定 Pop，避免中途返回漏掉颜色。
class ScopedStyle {
 public:
  ScopedStyle(void (*push)(), void (*pop)()) : _pop(pop) { push(); }
  ~ScopedStyle() { _pop(); }
  ScopedStyle(const ScopedStyle&) = delete;
  ScopedStyle& operator=(const ScopedStyle&) = delete;

 private:
  void (*_pop)();
};

// tooltip 放置：优先被悬停项左侧，其次右侧，两侧都放不下才回到默认位置（遮挡）。
enum class TooltipSide { Left, Right, Overlay };

// 纯决策：natural_width 是整块 tooltip 窗口宽（内容 + 内边距/边框）。
inline TooltipSide ChooseTooltipSide(float left_space, float right_space,
                                     float natural_width,
                                     float min_box_width) {
  if (natural_width <= left_space) {
    return TooltipSide::Left;
  }
  if (natural_width <= right_space) {
    return TooltipSide::Right;
  }
  // 两侧都放不下自然宽度：较大一侧只要还能容纳最小内容宽就收缩过去。
  const float larger = left_space > right_space ? left_space : right_space;
  if (larger >= min_box_width) {
    return left_space > right_space ? TooltipSide::Left : TooltipSide::Right;
  }
  return TooltipSide::Overlay;
}

// 最终内容换行宽：左/右取该侧可用宽减窗口 chrome；遮挡时用请求宽。
inline float TooltipWrapWidth(TooltipSide side, float left_space,
                              float right_space, float requested_wrap,
                              float chrome_x) {
  if (side == TooltipSide::Overlay) {
    return requested_wrap;
  }
  const float available = side == TooltipSide::Left ? left_space : right_space;
  const float max_content = available - chrome_x;
  return max_content < requested_wrap ? max_content : requested_wrap;
}

// 统一 hover tooltip：优先放被悬停项左侧，左侧放不下再右侧，两侧都放不下才默认位置。
// anchor_min/max 传被悬停项的屏幕矩形；wrap_width_epx 为期望内容宽。
inline void ShowTooltipAt(std::string_view text, float wrap_width_epx,
                          const ImVec2& anchor_min,
                          const ImVec2& anchor_max) {
  if (text.empty()) {
    return;
  }
  const ImGuiStyle& style = ImGui::GetStyle();
  const ImGuiViewport* const viewport = ImGui::GetWindowViewport();
  const float scale = UiScale();
  const float requested_wrap = wrap_width_epx * scale;
  const float chrome_x = style.WindowPadding.x * kFramePaddingSideCount +
                         style.WindowBorderSize * kFramePaddingSideCount;
  const float chrome_y = style.WindowPadding.y * kFramePaddingSideCount +
                         style.WindowBorderSize * kFramePaddingSideCount;
  const float gap = style.ItemSpacing.x;

  const ImVec2 text_size = ImGui::CalcTextSize(
      text.data(), text.data() + text.size(), false, requested_wrap);
  const float viewport_left = viewport->WorkPos.x;
  const float viewport_right = viewport->WorkPos.x + viewport->WorkSize.x;
  const float viewport_top = viewport->WorkPos.y;
  const float viewport_bottom = viewport->WorkPos.y + viewport->WorkSize.y;
  const float left_space = anchor_min.x - gap - viewport_left;
  const float right_space = viewport_right - (anchor_max.x + gap);
  const float min_box_width = kTooltipMinContentWidthEpx * scale + chrome_x;

  const TooltipSide side = ChooseTooltipSide(left_space, right_space,
                                             text_size.x + chrome_x,
                                             min_box_width);
  const float wrap = TooltipWrapWidth(side, left_space, right_space,
                                      requested_wrap, chrome_x);
  // 收缩时按最终换行宽重算高度，纵向 clamp 才准。
  const ImVec2 final_text =
      side == TooltipSide::Overlay
          ? text_size
          : ImGui::CalcTextSize(text.data(), text.data() + text.size(), false,
                                wrap);
  const float box_height = final_text.y + chrome_y;
  const float clamped_y =
      (std::max)(viewport_top,
                 (std::min)(anchor_min.y, viewport_bottom - box_height));

  if (side == TooltipSide::Left) {
    ImGui::SetNextWindowPos(ImVec2(anchor_min.x - gap, clamped_y),
                            ImGuiCond_Always, ImVec2(1.0f, 0.0f));
  } else if (side == TooltipSide::Right) {
    ImGui::SetNextWindowPos(ImVec2(anchor_max.x + gap, clamped_y),
                            ImGuiCond_Always, ImVec2(0.0f, 0.0f));
  }
  ImGui::BeginTooltip();
  ImGui::PushTextWrapPos(wrap);
  ImGui::TextUnformatted(text.data(), text.data() + text.size());
  ImGui::PopTextWrapPos();
  ImGui::EndTooltip();
}

// 便捷版：锚到当前最后一项（调用方通常刚判断过悬停）。
inline void ShowItemTooltip(std::string_view text, float wrap_width_epx) {
  ShowTooltipAt(text, wrap_width_epx, ImGui::GetItemRectMin(),
                ImGui::GetItemRectMax());
}

// 右侧浮动预览：标题 + 元信息 + 正文。右侧放不下翻左，两侧都不足时贴较大侧并 clamp。
// anchor_min/max 是被悬停行的屏幕矩形；view_min/max 是列表/弹窗/侧栏的屏幕矩形。
inline void ShowHoverPreview(std::string_view title, std::string_view meta,
                             std::string_view body, const ImVec2& anchor_min,
                             const ImVec2& anchor_max, const ImVec2& view_min,
                             const ImVec2& view_max) {
  // 没有说明正文就不弹，和空 tooltip 一致。
  if (body.empty()) {
    return;
  }
  const ImGuiStyle& style = ImGui::GetStyle();
  const ImGuiViewport* const viewport = ImGui::GetWindowViewport();
  const theme_detail::ThemeTokens& tokens = theme_detail::CurrentTokens();
  const float scale = UiScale();
  const float gap = style.ItemSpacing.x;
  const float wrap_width = kDescriptionTooltipWrapWidthEpx * scale;
  const float box_width =
      wrap_width + style.WindowPadding.x * kFramePaddingSideCount;
  const float chrome_y =
      style.WindowPadding.y * kFramePaddingSideCount;
  const float viewport_left = viewport->WorkPos.x;
  const float viewport_right = viewport->WorkPos.x + viewport->WorkSize.x;
  const float viewport_top = viewport->WorkPos.y;
  const float viewport_bottom = viewport->WorkPos.y + viewport->WorkSize.y;
  const float max_height =
      viewport->WorkSize.y * kHoverPreviewMaxHeightRatio;
  const float right_space = viewport_right - (view_max.x + gap);
  const float left_space = view_min.x - gap - viewport_left;

  // 右侧优先；右侧放不下再左侧；两侧都不足时贴较大侧并 clamp。
  float x = 0.0f;
  float pivot_x = 0.0f;
  if (right_space >= box_width) {
    x = view_max.x + gap;
    pivot_x = 0.0f;
  } else if (left_space >= box_width) {
    x = view_min.x - gap;
    pivot_x = 1.0f;
  } else {
    float left = right_space >= left_space ? view_max.x + gap
                                           : view_min.x - gap - box_width;
    left = (std::max)(
        viewport_left,
        (std::min)(left, viewport_right - box_width));
    x = left;
    pivot_x = 0.0f;
  }

  // 粗略高度用于纵向 clamp；窗口最终仍按内容自动调整。
  const float title_height =
      title.empty() ? 0.0f
                    : ImGui::GetTextLineHeight() * kHoverPreviewTitleScale;
  const float meta_height =
      meta.empty() ? 0.0f : ImGui::GetTextLineHeight();
  const ImVec2 body_size =
      body.empty()
          ? ImVec2(0.0f, 0.0f)
          : ImGui::CalcTextSize(body.data(), body.data() + body.size(), false,
                                wrap_width);
  const float content_height =
      title_height +
      (meta.empty() ? 0.0f : kHoverPreviewMetaGapEpx * scale) + meta_height +
      (body.empty() ? 0.0f : kHoverPreviewBodyGapEpx * scale) + body_size.y;
  const float box_height = (std::min)(content_height + chrome_y, max_height);
  const float y =
      (std::max)(viewport_top,
                 (std::min)(anchor_min.y, viewport_bottom - box_height));

  ImGui::SetNextWindowPos(ImVec2(x, y), ImGuiCond_Always,
                          ImVec2(pivot_x, 0.0f));
  ImGui::SetNextWindowSizeConstraints(ImVec2(box_width, 0.0f),
                                      ImVec2(box_width, max_height));
  ImGui::BeginTooltip();
  ImGui::PushTextWrapPos(wrap_width);
  if (!title.empty()) {
    const std::string title_text(title);
    ImGui::PushFont(
        nullptr, ImGui::GetStyle().FontSizeBase * kHoverPreviewTitleScale);
    ImGui::PushStyleColor(ImGuiCol_Text,
                          ToImVec4(tokens.sidebar_title_foreground));
    ImGui::TextWrapped("%s", title_text.c_str());
    ImGui::PopStyleColor();
    ImGui::PopFont();
  }
  if (!meta.empty()) {
    const std::string meta_text(meta);
    ImGui::Dummy(ImVec2(0.0f, kHoverPreviewMetaGapEpx * scale));
    ImGui::PushStyleColor(ImGuiCol_Text,
                          ToImVec4(tokens.description_foreground));
    ImGui::TextWrapped("%s", meta_text.c_str());
    ImGui::PopStyleColor();
  }
  if (!body.empty()) {
    const std::string body_text(body);
    ImGui::Dummy(ImVec2(0.0f, kHoverPreviewBodyGapEpx * scale));
    ImGui::TextWrapped("%s", body_text.c_str());
  }
  ImGui::PopTextWrapPos();
  ImGui::EndTooltip();
}

// 文字动作：标题栏、菜单、Output/Monitor 工具栏共用；占满当前 FrameHeight 并垂直居中。
inline bool TextAction(const char* label, const WidgetMetrics& metrics,
                       bool active = false, const char* tooltip = nullptr) {
  const float ui_scale = UiScale();
  const bool fixed_width = metrics.width_epx > 0.0f;
  const float width =
      fixed_width
          ? metrics.width_epx * ui_scale
          : ImGui::CalcTextSize(label).x +
                ImGui::GetStyle().FramePadding.x * kFramePaddingSideCount;
  const float height = ImGui::GetFrameHeight();
  ImGui::PushStyleColor(
      ImGuiCol_Button,
      active ? ImGui::GetStyleColorVec4(ImGuiCol_Header)
             : ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                        ImGui::GetStyleColorVec4(ImGuiCol_HeaderHovered));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive,
                        ImGui::GetStyleColorVec4(ImGuiCol_HeaderActive));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,
                      ImGui::GetStyle().SelectableRounding);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_ButtonTextAlign,
                      ImVec2(fixed_width ? 0.0f : 0.5f, 0.5f));
  const bool pressed = ImGui::Button(label, ImVec2(width, height));
  ImGui::PopStyleVar(3);
  ImGui::PopStyleColor(3);
  // 固定宽度会截断文字，悬停补完整内容。
  if (tooltip != nullptr && ImGui::IsItemHovered()) {
    ShowItemTooltip(tooltip, kDescriptionTooltipWrapWidthEpx);
  }
  return pressed;
}

// 算出按钮宽度，供同行扣宽和右对齐复用。
inline float ButtonWidth(const char* label) {
  return ImGui::CalcTextSize(label).x +
         ImGui::GetStyle().FramePadding.x * kFramePaddingSideCount;
}

enum class ButtonKind : unsigned char { Secondary, Primary };

// 按钮：secondary 用于 Browse / Cancel，primary 用于对话框确认。
// width_epx 为 0 时按文字宽；height_ratio 为 0 时用当前 FrameHeight，和同排输入框对齐。
inline bool Button(const char* label, ButtonKind kind = ButtonKind::Secondary,
                   float width_epx = 0.0f, float height_ratio = 0.0f) {
  const float ui_scale = UiScale();
  const theme_detail::ThemeTokens& tokens = theme_detail::CurrentTokens();
  const bool primary = kind == ButtonKind::Primary;
  const Color& background =
      primary ? tokens.button_primary_background : tokens.button_background;
  const Color& hover = primary ? tokens.button_primary_hover_background
                               : tokens.button_hover_background;
  const Color& foreground =
      primary ? tokens.button_primary_foreground : tokens.button_foreground;
  ImGui::PushStyleColor(ImGuiCol_Button, ToImVec4(background));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ToImVec4(hover));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, ToImVec4(hover));
  ImGui::PushStyleColor(ImGuiCol_Text, ToImVec4(foreground));
  ImGui::PushStyleColor(ImGuiCol_Border, ToImVec4(tokens.button_border));
  ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,
                      kButtonCornerRadiusEpx * ui_scale);
  ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize,
                      kButtonBorderSizeEpx * ui_scale);
  bool pressed = false;
  // 没给高度比例就用当前行高，避免把属性表行撑高。
  if (height_ratio > 0.0f) {
    pressed = ImGui::Button(
        label, ImVec2(width_epx * ui_scale,
                      height_ratio * kBodyFontSizeEpx * ui_scale));
  } else if (width_epx > 0.0f) {
    pressed = ImGui::Button(label, ImVec2(width_epx * ui_scale, 0.0f));
  } else {
    pressed = ImGui::Button(label);
  }
  ImGui::PopStyleVar(2);
  ImGui::PopStyleColor(5);
  return pressed;
}

// 统一紧凑复选框：Output、Properties bool、Categories popup 共用。
inline float CheckboxWidth(const char* label, const WidgetMetrics& metrics) {
  const float ui_scale = UiScale();
  const float box_size = metrics.height_ratio * kBodyFontSizeEpx * ui_scale;
  const bool has_label = label[0] != '\0';
  const float text_width = has_label ? ImGui::CalcTextSize(label).x : 0.0f;
  const float gap = has_label ? kOutputCheckboxLabelGapEpx * ui_scale : 0.0f;
  return box_size + gap + text_width;
}

inline bool Checkbox(const char* id, const char* label, bool* value,
                     const WidgetMetrics& metrics) {
  const float ui_scale = UiScale();
  const float box_size = metrics.height_ratio * kBodyFontSizeEpx * ui_scale;
  const float label_gap = kOutputCheckboxLabelGapEpx * ui_scale;
  const bool has_label = label[0] != '\0';
  const float text_width = has_label ? ImGui::CalcTextSize(label).x : 0.0f;
  const float gap = has_label ? label_gap : 0.0f;
  const float text_height = ImGui::GetTextLineHeight();
  const float row_height = (std::max)(box_size, ImGui::GetFrameHeight());
  const ImVec2 pos = ImGui::GetCursorScreenPos();
  const bool pressed = ImGui::InvisibleButton(
      id, ImVec2(CheckboxWidth(label, metrics), row_height));
  if (pressed) {
    *value = !*value;
  }
  const bool hovered = ImGui::IsItemHovered();
  const auto& tokens = theme_detail::CurrentTokens();
  ImDrawList* draw = ImGui::GetWindowDrawList();
  const ImVec2 box_min(pos.x, pos.y + (row_height - box_size) * 0.5f);
  const ImVec2 box_max(box_min.x + box_size, box_min.y + box_size);
  const ImU32 background = ImGui::GetColorU32(ToImVec4(
      hovered ? tokens.input_active_background : tokens.input_background));
  const ImU32 border = ImGui::GetColorU32(ToImVec4(tokens.input_border));
  const ImGuiStyle& style = ImGui::GetStyle();
  draw->AddRectFilled(box_min, box_max, background, style.FrameRounding);
  draw->AddRect(box_min, box_max, border, style.FrameRounding, 0,
                kControlCornerRadiusEpx * ui_scale);
  if (*value) {
    const ImU32 mark = ImGui::GetColorU32(ToImVec4(tokens.focus_border));
    const ImVec2 start(box_min.x + box_size * kOutputCheckboxCheckStartX,
                       box_min.y + box_size * kOutputCheckboxCheckStartY);
    const ImVec2 middle(box_min.x + box_size * kOutputCheckboxCheckMidX,
                        box_min.y + box_size * kOutputCheckboxCheckMidY);
    const ImVec2 end(box_min.x + box_size * kOutputCheckboxCheckEndX,
                     box_min.y + box_size * kOutputCheckboxCheckEndY);
    const float thickness = kOutputCheckboxLineThicknessEpx * ui_scale;
    draw->AddLine(start, middle, mark, thickness);
    draw->AddLine(middle, end, mark, thickness);
  }
  const ImVec2 text_pos(pos.x + box_size + gap,
                        pos.y + (row_height - text_height) * 0.5f);
  draw->AddText(ImGui::GetFont(), ImGui::GetFontSize(), text_pos,
                ImGui::GetColorU32(ImGuiCol_Text), label);
  return pressed;
}

// 工具栏降级：可伸缩项先缩短，可紧凑项再收标签，最后低优先级项进 “...” 菜单。
inline constexpr const char* kToolbarOverflowLabel = "...";
inline constexpr const char* kToolbarOverflowTooltip = "More";

enum class ToolbarItemMode { Full, Truncate, Compact };

struct ToolbarItemSpec {
  ToolbarItemMode mode = ToolbarItemMode::Full;
  float full_width = 0.0f;
  float compact_width = 0.0f;
  float min_width = 0.0f;
  float max_width = 0.0f;
  int priority = 0;
  bool can_overflow = true;
};

struct ToolbarItemLayout {
  bool visible = true;
  bool compact = false;
  bool overflow = false;
  float width = 0.0f;
};

struct ToolbarLayout {
  std::vector<ToolbarItemLayout> items;
  bool show_overflow = false;
  float overflow_width = 0.0f;
};

inline float ToolbarOverflowWidth() {
  return ImGui::CalcTextSize(kToolbarOverflowLabel).x +
         ImGui::GetStyle().FramePadding.x * kFramePaddingSideCount;
}

inline ToolbarLayout LayoutToolbarRow(
    float available_width, float gap,
    const std::vector<ToolbarItemSpec>& specs) {
  ToolbarLayout layout;
  layout.items.resize(specs.size());
  layout.overflow_width = ToolbarOverflowWidth();
  for (std::size_t i = 0; i < specs.size(); ++i) {
    layout.items[i].width =
        specs[i].mode == ToolbarItemMode::Truncate ? specs[i].max_width
                                                   : specs[i].full_width;
  }
  auto total_width = [&]() {
    float total = 0.0f;
    std::size_t count = 0;
    for (const ToolbarItemLayout& item : layout.items) {
      if (!item.visible) {
        continue;
      }
      total += item.width;
      ++count;
    }
    if (count > 1) {
      total += gap * static_cast<float>(count - 1);
    }
    if (layout.show_overflow) {
      total += layout.overflow_width + (count > 0 ? gap : 0.0f);
    }
    return total;
  };
  available_width = (std::max)(available_width, 0.0f);

  // 1) 可伸缩项按最低优先级缩到 min。
  while (total_width() > available_width) {
    std::size_t best = specs.size();
    for (std::size_t i = 0; i < specs.size(); ++i) {
      const ToolbarItemLayout& item = layout.items[i];
      if (!item.visible || specs[i].mode != ToolbarItemMode::Truncate ||
          item.width <= specs[i].min_width) {
        continue;
      }
      if (best == specs.size() || specs[i].priority < specs[best].priority) {
        best = i;
      }
    }
    if (best == specs.size()) {
      break;
    }
    const float deficit = total_width() - available_width;
    const float next =
        (std::max)(specs[best].min_width, layout.items[best].width - deficit);
    if (next >= layout.items[best].width) {
      break;
    }
    layout.items[best].width = next;
  }

  // 2) 可紧凑项按最低优先级去掉标签。
  while (total_width() > available_width) {
    std::size_t best = specs.size();
    for (std::size_t i = 0; i < specs.size(); ++i) {
      const ToolbarItemLayout& item = layout.items[i];
      if (!item.visible || item.compact ||
          specs[i].mode != ToolbarItemMode::Compact ||
          specs[i].compact_width >= item.width) {
        continue;
      }
      if (best == specs.size() || specs[i].priority < specs[best].priority) {
        best = i;
      }
    }
    if (best == specs.size()) {
      break;
    }
    layout.items[best].compact = true;
    layout.items[best].width = specs[best].compact_width;
  }

  // 3) 低优先级项收进 “...”；按钮比项还宽时第一条不划算，跳过。
  while (total_width() > available_width) {
    std::size_t best = specs.size();
    for (std::size_t i = 0; i < specs.size(); ++i) {
      const ToolbarItemLayout& item = layout.items[i];
      if (!item.visible || !specs[i].can_overflow) {
        continue;
      }
      if (!layout.show_overflow &&
          item.width <= layout.overflow_width) {
        continue;
      }
      if (best == specs.size() || specs[i].priority < specs[best].priority) {
        best = i;
      }
    }
    if (best == specs.size()) {
      break;
    }
    layout.items[best].visible = false;
    layout.items[best].overflow = true;
    layout.show_overflow = true;
  }

  // 4) 极端窄时允许可伸缩项低于 min，避免负宽和重叠。
  while (total_width() > available_width) {
    std::size_t best = specs.size();
    for (std::size_t i = 0; i < specs.size(); ++i) {
      const ToolbarItemLayout& item = layout.items[i];
      if (!item.visible || specs[i].mode != ToolbarItemMode::Truncate ||
          item.width <= 1.0f) {
        continue;
      }
      if (best == specs.size() || specs[i].priority < specs[best].priority) {
        best = i;
      }
    }
    if (best == specs.size()) {
      break;
    }
    const float deficit = total_width() - available_width;
    const float next = (std::max)(1.0f, layout.items[best].width - deficit);
    if (next >= layout.items[best].width) {
      break;
    }
    layout.items[best].width = next;
  }
  return layout;
}

// 全工作台统一下拉框：去掉 ImGui 默认灰色箭头块，只画小 chevron。
struct ThemedComboState {
  bool open = false;
  ImVec2 min;
  float width = 0.0f;
  float height = 0.0f;
};

inline void DrawThemedComboChevron(const ThemedComboState& state,
                                   float ui_scale) {
  const float half = kThemedComboChevronHalfEpx * ui_scale;
  const float center_x = state.min.x + state.width - state.height * 0.5f;
  const float center_y = state.min.y + state.height * 0.5f;
  const float direction = state.open ? -1.0f : 1.0f;
  const ImU32 color = ImGui::GetColorU32(
      ToImVec4(theme_detail::CurrentTokens().editor_foreground));
  ImDrawList* draw = ImGui::GetForegroundDrawList();
  const ImVec2 left(center_x - half, center_y - half * direction);
  const ImVec2 middle(center_x, center_y + half * direction);
  const ImVec2 right(center_x + half, center_y - half * direction);
  const float thickness = kThemedComboChevronThicknessEpx * ui_scale;
  draw->AddLine(left, middle, color, thickness);
  draw->AddLine(middle, right, color, thickness);
}

inline ThemedComboState BeginThemedCombo(const char* id,
                                         const char* preview) {
  ThemedComboState state;
  state.min = ImGui::GetCursorScreenPos();
  state.width = ImGui::CalcItemWidth();
  state.height = ImGui::GetFrameHeight();
  state.open = ImGui::BeginCombo(id, preview, ImGuiComboFlags_NoArrowButton);
  return state;
}

inline void EndThemedCombo(const ThemedComboState& state) {
  if (state.open) {
    ImGui::EndCombo();
  }
  DrawThemedComboChevron(state, UiScale());
}

// 属性字符串变长时，把输入缓冲扩到这份字符串上。
inline int ResizePropertyText(ImGuiInputTextCallbackData* data) {
  // 只处理变长请求，别的输入事件这里不改字符串。
  if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
    auto* text = static_cast<std::string*>(data->UserData);
    text->resize(static_cast<std::size_t>(data->BufTextLen));
    data->Buf = text->data();
  }
  return 0;
}

// 过滤输入：统一 buffer 扩展、focus 和高度比例。
inline constexpr std::size_t kFilterMinCapacity = 64;
inline constexpr std::size_t kTextTerminatorSize = 1;

struct FilterInputState {
  std::string* buffer = nullptr;
  bool* focus_needed = nullptr;
  std::size_t min_capacity = kFilterMinCapacity;
};

inline bool FilterInput(const char* id, const char* hint,
                        FilterInputState state, const WidgetMetrics& metrics) {
  if (state.buffer == nullptr) {
    return false;
  }
  if (state.buffer->capacity() < state.min_capacity) {
    state.buffer->reserve(state.min_capacity);
  }
  const std::size_t buffer_size =
      state.buffer->capacity() + kTextTerminatorSize;
  const ImGuiStyle& style = ImGui::GetStyle();
  const float ui_scale = UiScale();
  const float target_height =
      metrics.height_ratio * kBodyFontSizeEpx * ui_scale;
  const float padding_y =
      (std::max)((target_height - ImGui::GetFontSize()) / kFramePaddingSideCount,
                 0.0f);
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                      ImVec2(style.FramePadding.x, padding_y));
  if (metrics.fill_width) {
    ImGui::SetNextItemWidth(-FLT_MIN);
  } else if (metrics.width_epx > 0.0f) {
    ImGui::SetNextItemWidth(metrics.width_epx * ui_scale);
  }
  if (state.focus_needed != nullptr && *state.focus_needed) {
    ImGui::SetKeyboardFocusHere();
    *state.focus_needed = false;
  }
  const bool changed = ImGui::InputTextWithHint(
      id, hint, state.buffer->data(), buffer_size,
      ImGuiInputTextFlags_CallbackResize, ResizePropertyText, state.buffer);
  ImGui::PopStyleVar();
  return changed;
}

struct QuickPickSpec {
  const char* popup_id = nullptr;
  const char* filter_hint = nullptr;
  const char* empty_label = nullptr;
  float min_width_epx = 0.0f;
  std::string* filter = nullptr;
  bool* focus_needed = nullptr;
  std::function<bool()> draw_rows;
};

inline void ShowQuickPick(const QuickPickSpec& spec) {
  if (spec.popup_id == nullptr || !ImGui::IsPopupOpen(spec.popup_id)) {
    return;
  }
  ScopedStyle style(PushQuickPickStyle, PopQuickPickStyle);
  ImGui::SetNextWindowSizeConstraints(
      ImVec2(spec.min_width_epx * UiScale(), 0.0f),
      ImVec2(FLT_MAX, FLT_MAX));
  if (!ImGui::BeginPopup(spec.popup_id)) {
    return;
  }
  FilterInput("##QuickPickFilter", spec.filter_hint,
              FilterInputState{spec.filter, spec.focus_needed, 64},
              WidgetMetrics{kStandardControlHeightRatio, 0.0f, true});
  ImGui::Separator();
  const bool has_rows = spec.draw_rows ? spec.draw_rows() : false;
  if (!has_rows && spec.empty_label != nullptr) {
    ImGui::TextDisabled("%s", spec.empty_label);
  }
  ImGui::EndPopup();
}

