#pragma once

#include "I18n.hpp"
#include "UiWidgets.hpp"

#include <algorithm>
#include <cfloat>
#include <memory>
#include <string>

// 生成图内未占用的变量名：var、var2、var3…
inline std::string UniqueVariableName(const tg::Graph& graph) {
  const std::string base = "var";
  if (graph.findGraphVariable(base) == nullptr) {
    return base;
  }
  for (int suffix = 2;; ++suffix) {
    const std::string candidate = base + std::to_string(suffix);
    if (graph.findGraphVariable(candidate) == nullptr) {
      return candidate;
    }
  }
}

// 图级变量表：Name / Type / Initial 三列，外加一个删除动作。
// 新增、删除、改名、改类型、改初值都进当前图的撤销栈。
inline void Ui::ShowVariablesPanel() {
  const auto& graphs = _controller.getGraphs();
  if (graphs.empty()) {
    ImGui::TextUnformatted(tg::ui::Tr("No graph open"));
    return;
  }
  const int index = std::clamp(_focus.selected_graph_index(), 0,
                               static_cast<int>(graphs.size()) - 1);
  tg::Graph& graph = *graphs[static_cast<std::size_t>(index)];
  const bool running = graph.isRunning();
  const auto& types = _controller.variableTypes();

  // 换图时清掉上一张图的编辑状态和提示。
  if (_variables_graph != &graph) {
    _variables_graph = &graph;
    _variable_initial_edit = ImGuiVariableInitialEditState{};
    _variable_rename_name.clear();
    _variables_status.clear();
  }

  // Begin / End：新建变量按钮与状态提示。
  ImGui::BeginDisabled(running || types.empty());
  if (Button(tg::ui::Tr("Add Variable"))) {
    const tg::VariableTypeInfo& first = types.front();
    std::string initial;
    if (first.create_default && first.serialize) {
      const auto data = first.create_default();
      if (data != nullptr) {
        initial = first.serialize(*data);
      }
    }
    const std::string name = UniqueVariableName(graph);
    const std::size_t before_count = graph.graphVariables().size();
    ui::VariableSnapshot snapshot{name, first.type.id, initial};
    _variables_status.clear();
    PushUndo(graph,
             std::make_unique<ui::AddVariableCommand>(std::move(snapshot)),
             false);
    if (graph.graphVariables().size() == before_count) {
      _variables_status = "Add variable failed";
    }
  }
  ImGui::EndDisabled();
  if (!_variables_status.empty()) {
    ImGui::SameLine();
    ImGui::TextDisabled("%s", _variables_status.c_str());
  }
  ImGui::Separator();

  // 删除动作：被 Get/Set 引用时阻止，其余交给撤销栈。
  const auto delete_variable = [&](const tg::GraphVariable& variable) {
    if (graph.isGraphVariableReferenced(variable.name)) {
      _variables_status = "Variable is used by a Get/Set node";
      return;
    }
    ui::VariableSnapshot snapshot{variable.name, variable.type.id,
                                  variable.initial_serialized};
    _variables_status.clear();
    PushUndo(graph,
             std::make_unique<ui::RemoveVariableCommand>(std::move(snapshot)),
             false);
    if (graph.findGraphVariable(variable.name) != nullptr) {
      _variables_status = "Remove variable failed";
    }
  };

  constexpr int kVariableColumnCount = 4;
  constexpr float kNameRatio = 0.32f;
  constexpr float kTypeRatio = 0.22f;
  constexpr float kInitialRatio = 0.38f;
  constexpr float kActionRatio =
      1.0f - kNameRatio - kTypeRatio - kInitialRatio;
  // Begin / End：变量表；行内编辑只改界面缓冲，提交时走撤销命令。
  if (ImGui::BeginTable("graph_variables", kVariableColumnCount,
                        ImGuiTableFlags_SizingStretchProp |
                            ImGuiTableFlags_BordersInnerH |
                            ImGuiTableFlags_NoPadOuterX)) {
    ImGui::TableSetupColumn(tg::ui::Tr("Name"),
                            ImGuiTableColumnFlags_WidthStretch, kNameRatio);
    ImGui::TableSetupColumn(tg::ui::Tr("Type"),
                            ImGuiTableColumnFlags_WidthStretch, kTypeRatio);
    ImGui::TableSetupColumn(tg::ui::Tr("Initial"),
                            ImGuiTableColumnFlags_WidthStretch, kInitialRatio);
    ImGui::TableSetupColumn("##actions", ImGuiTableColumnFlags_WidthStretch,
                            kActionRatio);
    ImGui::TableHeadersRow();

    // 复制一份表：行内操作会改图里的变量表，不能边遍历边改。
    const std::vector<tg::GraphVariable> variables = graph.graphVariables();
    for (const tg::GraphVariable& variable : variables) {
      ImGui::TableNextRow();
      ImGui::PushID(variable.name.c_str());

      // Name：双击或右键改名；改名成功时由模型同步引用节点。
      ImGui::TableSetColumnIndex(0);
      if (_variable_rename_name == variable.name) {
        ImGui::SetNextItemWidth(-FLT_MIN);
        const std::size_t capacity = _variable_rename_buffer.capacity() + 1;
        if (_variable_rename_focus) {
          ImGui::SetKeyboardFocusHere();
          _variable_rename_focus = false;
        }
        ImGui::InputText("##varname", _variable_rename_buffer.data(), capacity,
                         ImGuiInputTextFlags_CallbackResize,
                         ResizePropertyText, &_variable_rename_buffer);
        if (ImGui::IsItemDeactivatedAfterEdit()) {
          const std::string after = _variable_rename_buffer;
          _variable_rename_name.clear();
          if (after != variable.name) {
            _variables_status.clear();
            PushUndo(graph,
                     std::make_unique<ui::RenameVariableCommand>(
                         variable.name, after),
                     false);
            if (graph.findGraphVariable(variable.name) != nullptr ||
                graph.findGraphVariable(after) == nullptr) {
              _variables_status = "Rename rejected (empty or duplicate)";
            }
          }
        } else if (ImGui::IsItemDeactivated()) {
          _variable_rename_name.clear();
        }
      } else {
        ImGui::AlignTextToFramePadding();
        ImGui::Selectable(variable.name.c_str());
        // 双击或右键进入改名；运行中只显示名字。
        if (!running && ImGui::IsItemHovered() &&
            ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
          _variable_rename_name = variable.name;
          _variable_rename_buffer = variable.name;
          _variable_rename_focus = true;
        }
        if (!running && ImGui::BeginPopupContextItem("##varmenu")) {
          if (ImGui::MenuItem(tg::ui::Tr("Rename"))) {
            _variable_rename_name = variable.name;
            _variable_rename_buffer = variable.name;
            _variable_rename_focus = true;
          }
          if (ImGui::MenuItem(tg::ui::Tr("Delete"))) {
            delete_variable(variable);
          }
          ImGui::EndPopup();
        }
      }

      // Type：下拉来自应用注册的变量类型。
      ImGui::TableSetColumnIndex(1);
      const tg::VariableTypeInfo* const current_type =
          _controller.variableType(variable.type.id);
      const char* const type_preview =
          current_type != nullptr && !current_type->caption.empty()
              ? current_type->caption.c_str()
              : variable.type.name.c_str();
      if (running) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(type_preview);
      } else {
        ImGui::SetNextItemWidth(-FLT_MIN);
        const ThemedComboState type_combo =
            BeginThemedCombo("##vartype", type_preview);
        if (type_combo.open) {
          for (const tg::VariableTypeInfo& info : types) {
            const bool selected = info.type.id == variable.type.id;
            const char* const caption =
                info.caption.empty() ? info.type.name.c_str()
                                     : info.caption.c_str();
            if (ImGui::Selectable(caption, selected) && !selected) {
              // 换类型时把初值重置为新类型的默认值，避免旧初值按新类型解析。
              std::string new_initial;
              if (info.create_default && info.serialize) {
                const auto data = info.create_default();
                if (data != nullptr) {
                  new_initial = info.serialize(*data);
                }
              }
              const ui::VariableSnapshot before{
                  variable.name, variable.type.id,
                  variable.initial_serialized};
              const ui::VariableSnapshot after{variable.name, info.type.id,
                                               new_initial};
              _variables_status.clear();
              PushUndo(graph,
                       std::make_unique<ui::SetVariableDefinitionCommand>(
                           before, after, "Change Variable Type"),
                       false);
              const tg::GraphVariable* const updated =
                  graph.findGraphVariable(variable.name);
              if (updated == nullptr || updated->type.id != info.type.id ||
                  updated->initial_serialized != new_initial) {
                _variables_status = "Change type failed";
              }
            }
            if (selected) {
              ImGui::SetItemDefaultFocus();
            }
          }
        }
        EndThemedCombo(type_combo);
      }

      // Initial：优先用应用注册的编辑器，没有时退回序列化字符串文本框。
      ImGui::TableSetColumnIndex(2);
      if (running) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(variable.initial_serialized.c_str());
      } else {
        const bool editing_this = _variable_initial_edit.active &&
                                  _variable_initial_edit.name == variable.name;
        std::string local_buffer;
        std::string* const buffer =
            editing_this ? &_variable_initial_edit.buffer : &local_buffer;
        if (!editing_this) {
          local_buffer = variable.initial_serialized;
        }
        ImGui::SetNextItemWidth(-FLT_MIN);
        const auto editor = _variable_initial_editors.find(variable.type.id);
        if (editor != _variable_initial_editors.end()) {
          editor->second(*buffer);
        } else {
          const std::size_t capacity = buffer->capacity() + 1;
          ImGui::InputText("##varinitial", buffer->data(), capacity,
                           ImGuiInputTextFlags_CallbackResize,
                           ResizePropertyText, buffer);
        }
        if (ImGui::IsItemActivated()) {
          _variable_initial_edit.active = true;
          _variable_initial_edit.name = variable.name;
          _variable_initial_edit.before = variable.initial_serialized;
          _variable_initial_edit.buffer = *buffer;
        } else if (editing_this && ImGui::IsItemDeactivatedAfterEdit()) {
          const std::string after = *buffer;
          const std::string before = _variable_initial_edit.before;
          _variable_initial_edit = ImGuiVariableInitialEditState{};
          if (after != before) {
            const ui::VariableSnapshot before_snapshot{
                variable.name, variable.type.id, before};
            const ui::VariableSnapshot after_snapshot{
                variable.name, variable.type.id, after};
            _variables_status.clear();
            PushUndo(graph,
                     std::make_unique<ui::SetVariableDefinitionCommand>(
                         before_snapshot, after_snapshot,
                         "Edit Variable Initial"),
                     false);
            const tg::GraphVariable* const updated =
                graph.findGraphVariable(variable.name);
            if (updated == nullptr ||
                updated->initial_serialized != after) {
              _variables_status = "Initial value rejected";
            }
          }
        } else if (editing_this && ImGui::IsItemDeactivated()) {
          _variable_initial_edit = ImGuiVariableInitialEditState{};
        }
      }

      // 删除动作；被引用时由 delete_variable 给出提示。
      ImGui::TableSetColumnIndex(3);
      ImGui::BeginDisabled(running);
      if (ImGui::SmallButton(tg::ui::Tr("x"))) {
        delete_variable(variable);
      }
      ImGui::EndDisabled();
      if (ImGui::IsItemHovered() && !running) {
        ShowItemTooltip(tg::ui::Tr("Delete Variable"),
                        kDescriptionTooltipWrapWidthEpx);
      }

      ImGui::PopID();
    }
    ImGui::EndTable();
  }
}
