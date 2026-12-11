#pragma once

#include "DockTab.hpp"
#include "I18n.hpp"
#include "NodeHelp.hpp"
#include "ThemeStyle.hpp"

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

// 辅助侧栏下方的 Description 窗格：节点种类说明 / 图信息块 + Note。
inline void Ui::ShowNodeDescriptionPanel(
    const std::shared_ptr<tg::Graph>& selected_graph,
    const std::shared_ptr<tg::Node>& selected_node) {
  const std::string description_window = tg::ui::NodeDescriptionWindowName();
  ShowDockTab(description_window.c_str());
  PushPropertiesPanelStyle();
  bool description_open = true;
  const bool content_visible =
      ImGui::Begin(description_window.c_str(), &description_open);
  if (!description_open) {
    SetDescriptionVisible(false);
  }
  if (content_visible) {
    PushPropertiesContentStyle();
    const float ui_scale = UiScale();
    const theme_detail::ThemeTokens& tokens = theme_detail::CurrentTokens();
    // 选中目标变化时退出编辑；未点 Save 的文本直接丢弃。
    if (_remark_edit.node != selected_node.get() ||
        _remark_edit.graph != selected_graph.get()) {
      DiscardRemarkEdit();
      if (selected_node != nullptr) {
        _remark_edit.node = selected_node.get();
      } else if (selected_graph != nullptr) {
        _remark_edit.graph = selected_graph.get();
      }
    }
    const bool has_node = selected_node != nullptr;
    const bool has_graph = selected_graph != nullptr;
    // 图和节点都没选中时给出提示；选中断线时由调用方传入空目标。
    if (!has_node && !has_graph) {
      ImGui::TextDisabled("%s",
                          tg::ui::Tr("Select a node or graph to inspect."));
    } else if (has_node) {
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
          ImGui::TextDisabled("%s", tg::ui::Tr("No description available"));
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
    } else {
      // 图用独立信息块：图名大标题 + Graph 元信息。
      ImGui::PushFont(
          nullptr,
          ImGui::GetStyle().FontSizeBase * kDescriptionTitleFontScale);
      ImGui::PushStyleColor(ImGuiCol_Text,
                            ToImVec4(tokens.sidebar_title_foreground));
      ImGui::TextWrapped("%s", selected_graph->getName().c_str());
      ImGui::PopStyleColor();
      ImGui::PopFont();
      ImGui::Dummy(ImVec2(0.0f, kDescriptionMetaGapEpx * ui_scale));
      std::string meta = tg::ui::Tr("Graph");
      meta += " · ";
      const std::size_t node_count = selected_graph->getNodes().size();
      meta += std::to_string(node_count);
      meta += " ";
      // 一张图用单数 node，其余用 nodes；中文两种都译成「个节点」。
      meta += tg::ui::Tr(node_count == 1 ? "node" : "nodes");
      ImGui::PushStyleColor(ImGuiCol_Text,
                            ToImVec4(tokens.description_foreground));
      ImGui::TextWrapped("%s", meta.c_str());
      ImGui::PopStyleColor();
    }

    // Note 节：节点/图共用同一份只读/编辑 UI；没有选中时不画。
    if (has_node || has_graph) {
    const std::string& note = has_node ? selected_node->remark()
                                       : selected_graph->remark();
    tg::Node* const note_node = selected_node.get();
    tg::Graph* const note_graph = has_node ? nullptr : selected_graph.get();
    ImGui::Dummy(ImVec2(0.0f, kDescriptionSectionGapEpx * ui_scale));
    ImGui::Separator();
    ImGui::Dummy(ImVec2(0.0f, kDescriptionNoteGapEpx * ui_scale));
    // 标题行：Note 左、Edit 右对齐；编辑中不显示 Edit。
    ImGui::TextUnformatted(tg::ui::Tr("Note"));
    if (!_remark_editing) {
      const std::string edit_label = tg::ui::Tr("Edit");
      const float edit_width = ButtonWidth(edit_label.c_str());
      const float right_x = ImGui::GetContentRegionMax().x - edit_width;
      ImGui::SameLine();
      if (right_x > ImGui::GetCursorPosX()) {
        ImGui::SetCursorPosX(right_x);
      }
      // 进入编辑态；buffer 与旧值都从当前图/节点备注取。
      if (TextAction(edit_label.c_str(), WidgetMetrics{0.0f, 0.0f, false})) {
        _remark_editing = true;
        _remark_edit_focus = true;
        _remark_edit.node = note_node;
        _remark_edit.graph = note_graph;
        _remark_edit.before = note;
        _remark_buffer = note;
      }
    }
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
        DiscardRemarkEdit();
      }
    } else {
      ImGui::Dummy(ImVec2(0.0f, kDescriptionNoteGapEpx * ui_scale));
      // 空备注给占位，和只读正文区分开。
      if (note.empty()) {
        ImGui::TextDisabled("%s", tg::ui::Tr("No note"));
      } else {
        ImGui::TextWrapped("%s", note.c_str());
      }
    }
    }
    PopPropertiesContentStyle();
  }
  ImGui::End();
  PopPropertiesPanelStyle();
}
