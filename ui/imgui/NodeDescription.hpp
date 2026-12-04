#pragma once

#include "I18n.hpp"
#include "NodeHelp.hpp"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>

inline constexpr int kNodeNoteLineCount = 4;
inline constexpr std::size_t kNodeNoteMinCapacity = 128;
inline constexpr float kDescriptionTitleFontScale = 1.25f;
inline constexpr float kDescriptionMetaGapEpx = 4.0f;
inline constexpr float kDescriptionBodyGapEpx = 12.0f;
inline constexpr float kDescriptionSectionGapEpx = 16.0f;
inline constexpr float kDescriptionNoteGapEpx = 8.0f;

// 辅助侧栏：节点说明。跟随当前选中节点，不保存单独的浮窗状态。
inline void Ui::ShowNodeDescriptionPanel(
    const std::shared_ptr<tg::Node>& selected_node) {
  // 最大化 Output 时说明页让位；Description 页签可单独关闭。
  if (!_parts.secondary_sidebar_visible || !_parts.description_visible ||
      _maximized_view == MaximizedView::Output) {
    return;
  }
  const std::string window = tg::ui::NodeDescriptionWindowName();
  ShowDockTab(window.c_str());
  PushPropertiesPanelStyle();
  bool description_open = true;
  // Begin / End：辅助侧栏节点说明，与 Properties 共用停靠区。
  const bool content_visible = ImGui::Begin(window.c_str(), &description_open);
  if (!description_open) {
    SetDescriptionVisible(false);
  }
  if (content_visible) {
    const float ui_scale = UiScale();
    const theme_detail::ThemeTokens& tokens = theme_detail::CurrentTokens();
    // 选中变化时退出编辑；未点 Save 的文本直接丢弃。
    if (_remark_edit.node != selected_node.get()) {
      _remark_editing = false;
      _remark_edit_focus = false;
      _remark_edit = ImGuiNodeRemarkEditState{};
      _remark_buffer.clear();
      if (selected_node != nullptr) {
        _remark_edit.node = selected_node.get();
      }
    }
    // 没有选中节点时给出提示；选中断线也按未选中处理。
    if (selected_node == nullptr) {
      ImGui::TextDisabled(
          "%s", tg::ui::Tr("Select a node to see its description."));
    } else {
      const tg::NodeTypeInfo* kind =
          tg::ui::FindNodeType(_controller, selected_node->typeId());
      // 种类已从注册表移除时按 typeId 查不到说明。
      if (kind == nullptr) {
        ImGui::TextDisabled("%s", tg::ui::Tr("Unknown node kind"));
      } else {
        ImGui::PushFont(
            nullptr,
            ImGui::GetStyle().FontSizeBase * kDescriptionTitleFontScale);
        ImGui::PushStyleColor(ImGuiCol_Text,
                              ToImVec4(tokens.sidebar_title_foreground));
        ImGui::TextWrapped("%s", kind->caption.c_str());
        ImGui::PopStyleColor();
        ImGui::PopFont();
        ImGui::Dummy(ImVec2(0.0f, kDescriptionMetaGapEpx * ui_scale));
        std::string meta = kind->type_id;
        const std::string_view category = tg::ui::NodeCategoryLabel(*kind);
        // 空分类是默认组，不拼进元信息行。
        if (!category.empty()) {
          meta += " · ";
          meta += tg::ui::Tr(category);
        }
        ImGui::PushStyleColor(ImGuiCol_Text,
                              ToImVec4(tokens.description_foreground));
        ImGui::TextWrapped("%s", meta.c_str());
        ImGui::PopStyleColor();
        ImGui::Dummy(ImVec2(0.0f, kDescriptionBodyGapEpx * ui_scale));
        const std::string_view description =
            tg::ui::NodeDescriptionText(*kind, _type_descriptions);
        // 覆盖和内置说明都空时给出明确占位。
        if (description.empty()) {
          ImGui::TextDisabled("%s",
                              tg::ui::Tr("No description available"));
        } else {
          ImGui::TextWrapped("%s", std::string(description).c_str());
        }
        // 有外链才显示打开按钮，URL 原样交给系统 shell。
        if (!kind->text.documentation_url.empty()) {
          ImGui::Dummy(ImVec2(0.0f, kDescriptionMetaGapEpx * ui_scale));
          ImGui::TextLinkOpenURL(tg::ui::Tr("Open Documentation"),
                                 kind->text.documentation_url.c_str());
        }
      }
      ImGui::Dummy(ImVec2(0.0f, kDescriptionSectionGapEpx * ui_scale));
      ImGui::Separator();
      ImGui::Dummy(ImVec2(0.0f, kDescriptionNoteGapEpx * ui_scale));
      const std::string note_label = tg::ui::Tr("NOTE");
      const std::string edit_label = tg::ui::Tr("Edit");
      const float edit_width = ButtonWidth(edit_label.c_str());
      const float action_gap = ImGui::GetStyle().ItemSpacing.x;
      ImGui::AlignTextToFramePadding();
      ImGui::PushStyleColor(ImGuiCol_Text,
                            ToImVec4(tokens.description_foreground));
      ImGui::TextUnformatted(note_label.c_str());
      ImGui::PopStyleColor();
      const float label_end_offset =
          ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x +
          ImGui::GetScrollX();
      const float action_offset =
          ImGui::GetContentRegionMax().x - edit_width;
      // 编辑态已经有 Save / Cancel，标题行不再重复放 Edit。
      if (!_remark_editing) {
        // 标题和 Edit 放得下就右对齐同一行，否则让 Edit 落到下一行。
        if (action_offset > label_end_offset + action_gap) {
          ImGui::SameLine(action_offset);
        } else {
          ImGui::SetCursorPosX((std::max)(action_offset, 0.0f));
        }
        // 进入编辑态；buffer 与旧值都从节点当前备注取。
        if (TextAction(edit_label.c_str(), WidgetMetrics{0.0f, 0.0f, false})) {
          _remark_editing = true;
          _remark_edit_focus = true;
          _remark_edit.node = selected_node.get();
          _remark_edit.before = selected_node->remark();
          _remark_buffer = selected_node->remark();
        }
      }
      ImGui::Dummy(ImVec2(0.0f, kDescriptionNoteGapEpx * ui_scale));
      if (_remark_editing) {
        if (_remark_buffer.capacity() < kNodeNoteMinCapacity) {
          _remark_buffer.reserve(kNodeNoteMinCapacity);
        }
        const std::size_t remark_buffer_size =
            _remark_buffer.capacity() + kTextTerminatorSize;
        if (_remark_edit_focus) {
          ImGui::SetKeyboardFocusHere();
          _remark_edit_focus = false;
        }
        ImGui::InputTextMultiline(
            "##NodeNote", _remark_buffer.data(), remark_buffer_size,
            ImVec2(-FLT_MIN,
                   ImGui::GetTextLineHeight() *
                       static_cast<float>(kNodeNoteLineCount)),
            ImGuiInputTextFlags_CallbackResize, ResizePropertyText,
            &_remark_buffer);
        const std::string save_label = tg::ui::Tr("Save");
        const std::string cancel_label = tg::ui::Tr("Cancel");
        const float save_width = ButtonWidth(save_label.c_str());
        const float cancel_width = ButtonWidth(cancel_label.c_str());
        const float button_gap = ImGui::GetStyle().ItemSpacing.x;
        const float start_x = ImGui::GetCursorPosX();
        const float right_x = ImGui::GetContentRegionMax().x - save_width -
                              cancel_width - button_gap;
        ImGui::SetCursorPosX((std::max)(right_x, start_x));
        const bool cancel_pressed = Button(cancel_label.c_str());
        ImGui::SameLine();
        const bool save_pressed =
            Button(save_label.c_str(), ButtonKind::Primary);
        // SaveCurrentProject 会先提交编辑中的 Note，再保存当前工程。
        if (save_pressed) {
          SaveCurrentProject();
        } else if (cancel_pressed) {
          _remark_editing = false;
          _remark_edit_focus = false;
          _remark_edit = ImGuiNodeRemarkEditState{};
          _remark_buffer.clear();
        }
      } else {
        const std::string& note = selected_node->remark();
        // 空备注给占位，和只读正文区分开。
        if (note.empty()) {
          ImGui::TextDisabled("%s", tg::ui::Tr("No note"));
        } else {
          ImGui::TextWrapped("%s", note.c_str());
        }
      }
    }
  }
  ImGui::End();
  PopPropertiesPanelStyle();
}
