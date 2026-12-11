#pragma once

#include "I18n.hpp"
#include "NodeHelp.hpp"

// 辅助侧栏上半：Properties 属性表（说明在下方 Description 窗格）。

inline void Ui::ShowSecondarySideBar(
    const std::vector<std::shared_ptr<tg::Graph>>& graphs,
    const std::shared_ptr<tg::Graph>& selected_graph,
    const std::shared_ptr<tg::Node>& selected_node) {
  // Begin / End：辅助侧栏上半的 Properties 窗格（属性表 / 连线表 / 控制边表）。
  // 最大化 Output 时让位；关闭这个窗格只隐藏它，Description 仍可显示。
  if (_parts.secondary_sidebar_visible && _parts.properties_visible &&
      _maximized_view != MaximizedView::Output) {
    const std::string properties_window = tg::ui::PropertiesWindowName();
    ShowDockTab(properties_window.c_str());
    PushPropertiesPanelStyle();
    bool properties_open = true;
    const bool content_visible =
        ImGui::Begin(properties_window.c_str(), &properties_open);
    if (!properties_open) {
      SetPropertiesVisible(false);
    }
    if (content_visible) {
      constexpr int kPropertyTableColumnCount = 3;
      constexpr float kFillColumnWidth = -FLT_MIN;
      constexpr float kPropertyNameColumnRatio = 0.34f;
      constexpr float kPropertyTypeColumnRatio = 0.22f;
      constexpr float kPropertyValueColumnRatio =
          1.0f - kPropertyNameColumnRatio - kPropertyTypeColumnRatio;
      PushPropertiesContentStyle();
      const theme_detail::ThemeTokens& property_tokens =
          theme_detail::CurrentTokens();
      std::shared_ptr<tg::Node> link_source;
      const tg::ConnectionInfo* const selected_link = _focus.selected_link();
      const bool show_link =
          selected_link != nullptr && !graphs.empty() &&
          FindOutgoingConnection(*graphs[_focus.selected_graph_index()],
                                 selected_link, link_source);
      if (selected_link != nullptr && !show_link) {
        _focus.ClearSelectedLink();
      }
      // 控制边选中：边已随节点/删除失效时清掉选中，否则只显示只读信息。
      const tg::ControlConnection* const selected_control =
          _focus.selected_control_edge();
      const bool show_control =
          selected_control != nullptr && !graphs.empty() &&
          selected_control->from != nullptr && selected_control->to != nullptr &&
          FindControlEdge(*graphs[_focus.selected_graph_index()],
                          selected_control);
      if (selected_control != nullptr && !show_control) {
        _focus.ClearSelectedControlEdge();
      }
      // 选中控制边时显示只读的两端与分支；否则按数据连线 / 节点显示。
      if (show_control) {
        constexpr int kControlEdgeColumnCount = 2;
        constexpr float kControlEdgeValueColumnRatio =
            1.0f - kPropertyTypeColumnRatio;
        if (ImGui::BeginTable(
                "control_edge", kControlEdgeColumnCount,
                ImGuiTableFlags_SizingStretchProp |
                    ImGuiTableFlags_BordersInnerH |
                    ImGuiTableFlags_NoPadOuterX)) {
          ImGui::TableSetupColumn(tg::ui::Tr("Type"),
                                  ImGuiTableColumnFlags_WidthStretch,
                                  kPropertyTypeColumnRatio);
          ImGui::TableSetupColumn(tg::ui::Tr("Value"),
                                  ImGuiTableColumnFlags_WidthStretch,
                                  kControlEdgeValueColumnRatio);
          ImGui::TableHeadersRow();
          ImGui::TableNextRow();
          ImGui::TableSetColumnIndex(0);
          ImGui::AlignTextToFramePadding();
          ImGui::PushStyleColor(ImGuiCol_Text,
                                ToImVec4(property_tokens.editor_type_foreground));
          ImGui::TextUnformatted(ControlPinCaption(
              ControlPinSourceRole(*selected_control->from,
                                   selected_control->branch),
              *selected_control->from));
          ImGui::PopStyleColor();
          ImGui::TableSetColumnIndex(1);
          ImGui::AlignTextToFramePadding();
          ImGui::PushStyleColor(ImGuiCol_Text,
                                ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
          ImGui::Text("%s -> %s", selected_control->from->getName().c_str(),
                      selected_control->to->getName().c_str());
          ImGui::PopStyleColor();
          ImGui::TableNextRow();
          ImGui::TableSetColumnIndex(0);
          ImGui::AlignTextToFramePadding();
          ImGui::TextUnformatted(tg::ui::Tr("Join Strength"));
          ImGui::TableSetColumnIndex(1);
          const bool locked =
              selected_control->from->isStartNode() ||
              selected_control->from->isConditionNode();
          const tg::ControlStrength current = selected_control->strength;
          if (locked) {
            ImGui::TextDisabled("%s", tg::ui::Tr("Weak (locked)"));
          } else {
            const char* const current_label =
                current == tg::ControlStrength::Weak ? tg::ui::Tr("Weak")
                                                     : tg::ui::Tr("Strong");
            ImGui::SetNextItemWidth(kFillColumnWidth);
            const ThemedComboState strength_combo =
                BeginThemedCombo("##join_strength", current_label);
            if (strength_combo.open) {
              const bool strong_selected =
                  current == tg::ControlStrength::Strong;
              if (ImGui::Selectable(tg::ui::Tr("Strong"), strong_selected)) {
                SetControlStrengthFromUi(graphs[_focus.selected_graph_index()],
                                         selected_control,
                                         tg::ControlStrength::Strong);
              }
              if (strong_selected) {
                ImGui::SetItemDefaultFocus();
              }
              const bool weak_selected =
                  current == tg::ControlStrength::Weak;
              if (ImGui::Selectable(tg::ui::Tr("Weak"), weak_selected)) {
                SetControlStrengthFromUi(graphs[_focus.selected_graph_index()],
                                         selected_control,
                                         tg::ControlStrength::Weak);
              }
              if (weak_selected) {
                ImGui::SetItemDefaultFocus();
              }
            }
            EndThemedCombo(strength_combo);
          }
          ImGui::EndTable();
        }
      } else if (show_link) {
        const tg::Node::Port* const output =
            link_source->outputPort(selected_link->port_out);
        const std::shared_ptr<tg::NodeData> data =
            graphs[_focus.selected_graph_index()]->visibleOutput(
                *link_source, selected_link->port_out);
        const LinkVariableFields fields =
            DescribeLinkVariable(output, data.get());
        constexpr int kLinkVariableColumnCount = 2;
        constexpr float kLinkVariableValueColumnRatio =
            1.0f - kPropertyTypeColumnRatio;
        if (ImGui::BeginTable(
                "link_variable", kLinkVariableColumnCount,
                ImGuiTableFlags_SizingStretchProp |
                    ImGuiTableFlags_BordersInnerH |
                    ImGuiTableFlags_NoPadOuterX)) {
          ImGui::TableSetupColumn(tg::ui::Tr("Type"),
                                  ImGuiTableColumnFlags_WidthStretch,
                                  kPropertyTypeColumnRatio);
          ImGui::TableSetupColumn(tg::ui::Tr("Value"),
                                  ImGuiTableColumnFlags_WidthStretch,
                                  kLinkVariableValueColumnRatio);
          ImGui::TableHeadersRow();
          ImGui::TableNextRow();
          ImGui::TableSetColumnIndex(0);
          ImGui::AlignTextToFramePadding();
          ImGui::PushStyleColor(ImGuiCol_Text,
                                ToImVec4(property_tokens.editor_type_foreground));
          ImGui::TextUnformatted(fields.type_name.c_str());
          ImGui::PopStyleColor();
          ImGui::TableSetColumnIndex(1);
          ImGui::AlignTextToFramePadding();
          ImGui::PushStyleColor(ImGuiCol_Text,
                                ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
          if (fields.has_value) {
            if (const auto* number = std::get_if<int>(&fields.value)) {
              ImGui::Text("%d", *number);
            } else if (const auto* text =
                           std::get_if<std::string>(&fields.value)) {
              ImGui::TextUnformatted(text->c_str());
            } else if (const auto* flag = std::get_if<bool>(&fields.value)) {
              ImGui::TextUnformatted(*flag ? "true" : "false");
            }
          }
          ImGui::PopStyleColor();
          ImGui::EndTable();
        }
      } else if (selected_node != nullptr) {
        ImGui::PushID(selected_node.get());
        // 属性提交后刷新端口类型；类型变化会断开不兼容的边。
        const auto commit_property_edit = [&]() {
          if (!graphs.empty()) {
            graphs[_focus.selected_graph_index()]->refreshPortTypes(
                selected_node);
          }
          _controller.markDirty();
        };
        // 立即生效的控件（勾选、枚举、Browse）先回旧值再交给命令写新值。
        const auto record_property_edit = [&](int property_index,
                                              const tg::PropertyValue& before) {
          if (graphs.empty()) {
            commit_property_edit();
            return;
          }
          const auto properties = selected_node->getEditableProperties();
          if (property_index < 0 ||
              property_index >= static_cast<int>(properties.size())) {
            return;
          }
          RecordPropertyEdit(
              *graphs[_focus.selected_graph_index()], selected_node,
              property_index, before,
              properties[static_cast<std::size_t>(property_index)]->value);
        };
        // 文本/数字框失焦；旧值在 IsItemActivated 时已记进 _property_edit。
        const auto finish_property_edit = [&]() {
          if (graphs.empty()) {
            _property_edit = ImGuiPropertyEditState{};
            return;
          }
          FinishPropertyEdit(graphs[_focus.selected_graph_index()]);
        };
        // 换了选中节点，上一条未提交的编辑快照作废。
        if (_property_edit.active &&
            _property_edit.node != selected_node.get()) {
          _property_edit = ImGuiPropertyEditState{};
        }
        // 表头 + 行间发丝线；列含 Name / Type / Value。
        if (ImGui::BeginTable(
                "node_properties", kPropertyTableColumnCount,
                ImGuiTableFlags_SizingStretchProp |
                    ImGuiTableFlags_BordersInnerH |
                    ImGuiTableFlags_NoPadOuterX)) {
          ImGui::TableSetupColumn(tg::ui::Tr("Name"),
                                  ImGuiTableColumnFlags_WidthStretch,
                                  kPropertyNameColumnRatio);
          ImGui::TableSetupColumn(tg::ui::Tr("Type"),
                                  ImGuiTableColumnFlags_WidthStretch,
                                  kPropertyTypeColumnRatio);
          ImGui::TableSetupColumn(tg::ui::Tr("Value"),
                                  ImGuiTableColumnFlags_WidthStretch,
                                  kPropertyValueColumnRatio);
          ImGui::TableHeadersRow();
          // 悬停属性名显示作者声明的说明；用右侧浮动预览（Properties 靠右时翻左）。
          const auto property_type_label =
              [selected_node](
                  const tg::Node::Property& property) -> std::string {
            if (property.hints.editor == tg::PropertyEditor::Enum) {
              return tg::ui::Tr("enum");
            }
            if (property.bound_input_index !=
                tg::Node::kNativePropertyInputIndex) {
              const tg::Node::Port* port = selected_node->inputPort(
                  static_cast<unsigned int>(property.bound_input_index));
              if (port != nullptr) {
                return port->data_type.name;
              }
            }
            switch (property.hints.editor) {
              case tg::PropertyEditor::Integer:
                return "int";
              case tg::PropertyEditor::Double:
                return "double";
              case tg::PropertyEditor::Text:
                return "string";
              case tg::PropertyEditor::File:
                return tg::ui::Tr("file");
              case tg::PropertyEditor::Directory:
                return tg::ui::Tr("directory");
              default:
                break;
            }
            if (std::holds_alternative<int>(property.value)) {
              return "int";
            }
            if (std::holds_alternative<double>(property.value)) {
              return "double";
            }
            if (std::holds_alternative<std::string>(property.value)) {
              return "string";
            }
            if (std::holds_alternative<bool>(property.value)) {
              return "bool";
            }
            return {};
          };
          const auto show_property_description =
              [&property_type_label](const tg::Node::Property& property) {
                if (!ImGui::IsItemHovered()) {
                  return;
                }
                const ImVec2 view_min = ImGui::GetWindowPos();
                const ImVec2 view_size = ImGui::GetWindowSize();
                const ImVec2 view_max(view_min.x + view_size.x,
                                      view_min.y + view_size.y);
                ShowHoverPreview(
                    property.name, property_type_label(property),
                    tg::ui::PropertyDescriptionText(property.hints),
                    ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), view_min,
                    view_max);
              };
          int property_index = 0;
          // 原生属性 + 全部输入槽：口模式只读，属性模式可改。
          for (const auto& property : selected_node->getEditableProperties()) {
            // 端口类型选择器不进属性表。
            if (property->hints.placement == tg::PropertyPlacement::Port) {
              ++property_index;
              continue;
            }
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::AlignTextToFramePadding();
            ImGui::PushStyleColor(ImGuiCol_Text,
                                  ToImVec4(property_tokens.editor_foreground));
            ImGui::TextUnformatted(property->name.c_str());
            ImGui::PopStyleColor();
            show_property_description(*property);
            const bool bound_input =
                property->bound_input_index !=
                tg::Node::kNativePropertyInputIndex;
            const bool input_as_port =
                bound_input &&
                selected_node->isInputShownAsPort(
                    static_cast<unsigned int>(property->bound_input_index));
            ImGui::TableSetColumnIndex(1);
            ImGui::AlignTextToFramePadding();
            ImGui::PushStyleColor(ImGuiCol_Text,
                                  ToImVec4(property_tokens.editor_type_foreground));
            // Enum 优先；原生属性按 hints.editor，其余回退存储/端口类型。
            if (property->hints.editor == tg::PropertyEditor::Enum) {
              ImGui::TextUnformatted(tg::ui::Tr("enum"));
            } else if (bound_input) {
              const tg::Node::Port* port = selected_node->inputPort(
                  static_cast<unsigned int>(property->bound_input_index));
              if (port != nullptr) {
                ImGui::TextUnformatted(port->data_type.name.c_str());
              }
            } else if (property->hints.editor ==
                       tg::PropertyEditor::Integer) {
              ImGui::TextUnformatted("int");
            } else if (property->hints.editor ==
                       tg::PropertyEditor::Double) {
              ImGui::TextUnformatted("double");
            } else if (property->hints.editor == tg::PropertyEditor::Text) {
              ImGui::TextUnformatted("string");
            } else if (property->hints.editor == tg::PropertyEditor::File) {
              ImGui::TextUnformatted(tg::ui::Tr("file"));
            } else if (property->hints.editor ==
                       tg::PropertyEditor::Directory) {
              ImGui::TextUnformatted(tg::ui::Tr("directory"));
            } else if (std::holds_alternative<int>(property->value)) {
              ImGui::TextUnformatted("int");
            } else if (std::holds_alternative<double>(property->value)) {
              ImGui::TextUnformatted("double");
            } else if (std::holds_alternative<std::string>(property->value)) {
              ImGui::TextUnformatted("string");
            } else if (std::holds_alternative<bool>(property->value)) {
              ImGui::TextUnformatted("bool");
            }
            ImGui::PopStyleColor();
            ImGui::TableSetColumnIndex(2);
            ImGui::PushID(property_index);
            // 端口露面或这张图正在跑：属性表仍列出，但不可改。
            const bool graph_running =
                !graphs.empty() &&
                graphs[_focus.selected_graph_index()]->isRunning();
            if (input_as_port || graph_running) {
              ImGui::AlignTextToFramePadding();
              ImGui::PushStyleColor(
                  ImGuiCol_Text,
                  ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
              if (const auto* number = std::get_if<int>(&property->value)) {
                ImGui::Text("%d", *number);
              } else if (const auto* real =
                             std::get_if<double>(&property->value)) {
                ImGui::Text("%g", *real);
              } else if (const auto* text =
                             std::get_if<std::string>(&property->value)) {
                ImGui::TextUnformatted(text->c_str());
              } else if (const auto* flag =
                             std::get_if<bool>(&property->value)) {
                ImGui::TextUnformatted(*flag ? "true" : "false");
              }
              ImGui::PopStyleColor();
            } else if (auto* number = std::get_if<int>(&property->value)) {
              const tg::PropertyHints& hints = property->hints;
              const bool is_enum =
                  hints.editor == tg::PropertyEditor::Enum &&
                  !hints.choices.empty();
              // 枚举：choices 拉成组合框，值仍以 int 下标存储。
              if (is_enum) {
                const int choice_count =
                    static_cast<int>(hints.choices.size());
                const char* preview =
                    (*number >= 0 && *number < choice_count)
                        ? hints.choices[static_cast<std::size_t>(*number)]
                              .c_str()
                        : "";
                ImGui::SetNextItemWidth(kFillColumnWidth);
                const ThemedComboState value_combo =
                    BeginThemedCombo("##value", preview);
                if (value_combo.open) {
                  for (int choice = 0; choice < choice_count; ++choice) {
                    const bool selected = choice == *number;
                    if (ImGui::Selectable(
                            hints.choices[static_cast<std::size_t>(choice)]
                                .c_str(),
                            selected)) {
                      const tg::PropertyValue before = property->value;
                      *number = choice;
                      record_property_edit(property_index, before);
                    }
                    if (selected) {
                      ImGui::SetItemDefaultFocus();
                    }
                  }
                }
                EndThemedCombo(value_combo);
              } else {
                // 整数：无 +/- 步进按钮。
                constexpr int kIntInputNoStep = 0;
                ImGui::SetNextItemWidth(kFillColumnWidth);
                ImGui::InputInt("##value", number, kIntInputNoStep);
                // 进入编辑时记下旧值，失焦后提交给撤销栈。
                if (ImGui::IsItemActivated()) {
                  _property_edit.node = selected_node.get();
                  _property_edit.property_index = property_index;
                  _property_edit.old_value = property->value;
                  _property_edit.active = true;
                }
                if (ImGui::IsItemDeactivatedAfterEdit()) {
                  finish_property_edit();
                }
              }
            } else if (auto* real = std::get_if<double>(&property->value)) {
              const tg::PropertyHints& hints = property->hints;
              // 0 = 不画步进按钮；数字框只有输入。
              constexpr double kDoubleNoStep = 0.0;
              constexpr int kDoubleFormatCapacity = 32;
              constexpr const char* kDoubleAutoFormat = "%g";
              // decimals >= 0 时用定点格式，否则沿用 %g。
              char format[kDoubleFormatCapacity];
              if (hints.decimals >= 0) {
                std::snprintf(format, sizeof(format), "%%.%df",
                              hints.decimals);
              } else {
                std::snprintf(format, sizeof(format), "%s",
                              kDoubleAutoFormat);
              }
              ImGui::SetNextItemWidth(kFillColumnWidth);
              ImGui::InputDouble("##value", real, kDoubleNoStep,
                                 kDoubleNoStep, format);
              // 进入编辑时记下旧值，失焦后提交给撤销栈。
              if (ImGui::IsItemActivated()) {
                _property_edit.node = selected_node.get();
                _property_edit.property_index = property_index;
                _property_edit.old_value = property->value;
                _property_edit.active = true;
              }
              if (ImGui::IsItemDeactivatedAfterEdit()) {
                // 只有给了正区间（max > min）时才夹到提示范围。
                if (hints.max > hints.min) {
                  *real = std::clamp(*real, hints.min, hints.max);
                }
                finish_property_edit();
              }
            } else if (auto* text = std::get_if<std::string>(&property->value)) {
              // 变量 Get/Set 的 variable 属性：下拉列出当前图的变量表。
              const bool is_variable_name =
                  property->name == tg::kVariableNameProperty &&
                  (selected_node->isVariableReader() ||
                   selected_node->isVariableWriter());
              if (is_variable_name && !graphs.empty()) {
                const auto& graph_variables =
                    graphs[_focus.selected_graph_index()]->graphVariables();
                ImGui::SetNextItemWidth(kFillColumnWidth);
                const ThemedComboState variable_combo =
                    BeginThemedCombo("##variable", text->c_str());
                if (variable_combo.open) {
                  for (const tg::GraphVariable& variable : graph_variables) {
                    const bool selected = variable.name == *text;
                    if (ImGui::Selectable(variable.name.c_str(), selected)) {
                      const tg::PropertyValue before = property->value;
                      *text = variable.name;
                      record_property_edit(property_index, before);
                    }
                    if (selected) {
                      ImGui::SetItemDefaultFocus();
                    }
                  }
                }
                EndThemedCombo(variable_combo);
              } else {
              // 字符串：Text 不显示 Browse；File/Directory/Auto 可按提示浏览。
              const tg::PropertyHints& hints = property->hints;
              const bool allow_browse =
                  hints.editor != tg::PropertyEditor::Text;
              const bool pick_directory =
                  hints.editor == tg::PropertyEditor::Directory;
              constexpr std::size_t kTextTerminatorSize = 1;
              const std::size_t text_buffer_size =
                  text->capacity() + kTextTerminatorSize;
              // 路径框独占值列，不让同行按钮把它压窄。
              ImGui::SetNextItemWidth(kFillColumnWidth);
              ImGui::InputText("##value", text->data(), text_buffer_size,
                               ImGuiInputTextFlags_CallbackResize,
                               ResizePropertyText, text);
              // 进入编辑时记下旧值，失焦后提交给撤销栈。
              if (ImGui::IsItemActivated()) {
                _property_edit.node = selected_node.get();
                _property_edit.property_index = property_index;
                _property_edit.old_value = property->value;
                _property_edit.active = true;
              }
              if (ImGui::IsItemDeactivatedAfterEdit()) {
                finish_property_edit();
              }
              if (allow_browse) {
                // 浏览按钮换到下一行右对齐，窄侧栏下也留得下完整路径框。
                const std::string browse_label = tg::ui::Tr(kBrowseActionLabel);
                const float button_width = ButtonWidth(browse_label.c_str());
                const float cell_x = ImGui::GetCursorPosX();
                const float right_x = cell_x +
                                      ImGui::GetContentRegionAvail().x -
                                      button_width;
                ImGui::SetCursorPosX((std::max)(right_x, cell_x));
                if (Button(browse_label.c_str())) {
                  const tg::PropertyValue before = property->value;
                  std::string context = *text;
                  if (context.empty() && _controller.hasProjectRoot()) {
                    context = _controller.projectRoot().string();
                  }
                  const std::string default_path =
                      NativePathDialog::resolveDefaultPath(
                          context, _session.last_browse_dir);
                  const std::optional<std::string> picked =
                      pick_directory
                          ? NativePathDialog::pickDirectory(
                                tg::ui::Tr(kPickPropertyDirectoryTitle),
                                default_path)
                          : NativePathDialog::pickOpenFile(
                                tg::ui::Tr(kPickPropertyFileTitle),
                                default_path);
                  if (NativePathDialog::applyPickedPath(*text, picked)) {
                    RememberBrowseDir(*picked);
                    record_property_edit(property_index, before);
                  }
                }
              }
              }
            } else if (auto* flag = std::get_if<bool>(&property->value)) {
              const tg::PropertyValue before = property->value;
              if (Checkbox("##value", "", flag, kCheckboxMetrics)) {
                record_property_edit(property_index, before);
              }
            }
            // 绑定输入槽：口模式右键改为属性，属性模式右键改为端口。
            if (bound_input && !graph_running &&
                ImGui::BeginPopupContextItem("input_presentation_menu")) {
              if (input_as_port) {
                const bool can_convert =
                    selected_node->allowsPropertyPresentation(
                        static_cast<unsigned int>(property->bound_input_index));
                // 菜单文案跟随界面语言。
                if (can_convert &&
                    ImGui::MenuItem(tg::ui::Tr("Convert to Property")) &&
                    !graphs.empty()) {
                  ConvertInputPresentation(
                      graphs[_focus.selected_graph_index()], selected_node,
                      static_cast<unsigned int>(property->bound_input_index),
                      tg::InputPresentation::Property);
                }
              } else if (ImGui::MenuItem(tg::ui::Tr("Convert to Port")) &&
                         !graphs.empty()) {
                ConvertInputPresentation(
                    graphs[_focus.selected_graph_index()], selected_node,
                    static_cast<unsigned int>(property->bound_input_index),
                    tg::InputPresentation::Port);
              }
              ImGui::EndPopup();
            }
            ImGui::PopID();
            ++property_index;
          }
          ImGui::EndTable();
        }
        ImGui::PopID();
      }
      // 连线选中时只显示连线表；图或未选中时在这里给提示（节点属性表已在上方）。
      if (!show_control && !show_link && selected_node == nullptr) {
        if (selected_graph != nullptr) {
          ImGui::TextDisabled("%s", tg::ui::Tr("No editable properties."));
        } else {
          ImGui::TextDisabled(
              "%s", tg::ui::Tr("Select a node or graph to inspect."));
        }
      }
      PopPropertiesContentStyle();
    }
    ImGui::End();
    PopPropertiesPanelStyle();
  }
}
