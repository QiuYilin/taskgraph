#pragma once

#include "I18n.hpp"
#include "NodeHelp.hpp"

#include <memory>
#include <string>
#include <string_view>

// 辅助侧栏：节点说明。跟随当前选中节点，不保存单独的浮窗状态。
inline void Ui::ShowNodeDescriptionPanel(
    const std::shared_ptr<tg::Node>& selected_node) {
  const std::string window = tg::ui::NodeDescriptionWindowName();
  ShowDockTab(window.c_str());
  PushPropertiesPanelStyle();
  const bool content_visible = ImGui::Begin(window.c_str(), nullptr);
  if (content_visible) {
    PushPropertiesContentStyle();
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
        ImGui::TextUnformatted(kind->caption.c_str());
        ImGui::TextDisabled("%s", kind->type_id.c_str());
        const std::string_view category = tg::ui::NodeCategoryLabel(*kind);
        // 空分类是默认组，不占一行。
        if (!category.empty()) {
          ImGui::TextDisabled("%s", tg::ui::Tr(category).c_str());
        }
        ImGui::Separator();
        const std::string_view description = tg::ui::NodeDescriptionText(*kind);
        // 两种语言都空时给出明确占位。
        if (description.empty()) {
          ImGui::TextWrapped("%s", tg::ui::Tr("No description available"));
        } else {
          ImGui::TextWrapped("%s", std::string(description).c_str());
        }
        // 有外链才显示打开按钮，URL 原样交给系统 shell。
        if (!kind->text.documentation_url.empty()) {
          ImGui::Separator();
          ImGui::TextLinkOpenURL(tg::ui::Tr("Open Documentation"),
                                 kind->text.documentation_url.c_str());
        }
      }
    }
    PopPropertiesContentStyle();
  }
  ImGui::End();
  PopPropertiesPanelStyle();
}
