#pragma once

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Node Catalog 主侧栏：上方 Available 全量来源，下方可编辑的 My Catalog。
inline constexpr float kCatalogAvailableHeightRatio = 0.42f;
inline constexpr float kCatalogMinPaneHeightEpx = 96.0f;
inline constexpr float kCatalogDropInsertBeforeRatio = 0.5f;
inline constexpr float kCatalogHintCenterRatio = 0.5f;
inline constexpr const char* kCatalogDragHintArrow = "\xE2\x86\x93";
inline constexpr const char* kCatalogDragPayload = "NodeCatalogItem";
inline constexpr const char* kCatalogNewFolderName = "New Folder";
inline constexpr int kCatalogFolderNameMaxAttempts = 1000;
inline constexpr const char* kCatalogDescriptionPopupIdSuffix =
    "###CatalogEditDescription";
inline constexpr float kCatalogDescriptionPopupWidthEpx = 420.0f;
inline constexpr int kCatalogDescriptionLineCount = 6;
inline constexpr std::size_t kCatalogDescriptionMinCapacity = 256;

inline void Ui::PersistNodeCatalog() {
  if (!_catalog.Save()) {
    tg::logError("Save node catalog failed: {}",
                 NodeCatalog::filePath().string());
  }
}

inline void Ui::PersistTypeDescriptions() {
  if (!_type_descriptions.Save()) {
    tg::logError("Save node type descriptions failed: {}",
                 NodeTypeDescriptions::filePath().string());
  }
}

inline void Ui::ShowNodeCatalogSideBar() {
  const float ui_scale = UiScale();
  const float margin = kSurfaceTextMarginEpx * ui_scale;
  const auto& types = _controller.nodeTypes();

  const auto selected_folder = [this]() {
    return _catalog.IsFolder(_catalog_selected_folder)
               ? _catalog_selected_folder
               : NodeCatalogPath{};
  };
  const auto path_is_prefix = [](const NodeCatalogPath& prefix,
                                 const NodeCatalogPath& path) {
    if (prefix.size() > path.size()) {
      return false;
    }
    return std::equal(prefix.begin(), prefix.end(), path.begin());
  };
  const auto text_is_blank = [](const std::string& text) {
    return std::all_of(text.begin(), text.end(), [](unsigned char ch) {
      return std::isspace(ch) != 0;
    });
  };
  const auto set_drop_target = [this](const NodeCatalogPath& parent,
                                      std::size_t insert_index) {
    if (!ImGui::BeginDragDropTarget()) {
      return;
    }
    // 目录内的拖动只记请求，扫完树之后再改容器。
    if (ImGui::AcceptDragDropPayload(kCatalogDragPayload) != nullptr &&
        _catalog_drag.active) {
      _catalog_pending_move.active = true;
      _catalog_pending_move.from_available = _catalog_drag.from_available;
      _catalog_pending_move.type_id = _catalog_drag.type_id;
      _catalog_pending_move.source = _catalog_drag.path;
      _catalog_pending_move.parent = parent;
      _catalog_pending_move.insert_index = insert_index;
    }
    ImGui::EndDragDropTarget();
  };
  const auto begin_available_drag = [this](const tg::NodeTypeInfo& kind) {
    if (!ImGui::BeginDragDropSource()) {
      return;
    }
    _catalog_drag.active = true;
    _catalog_drag.from_available = true;
    _catalog_drag.type_id = kind.type_id;
    _catalog_drag.path.clear();
    const unsigned char token = 0;
    ImGui::SetDragDropPayload(kCatalogDragPayload, &token, sizeof(token));
    ImGui::TextUnformatted(kind.caption.c_str());
    ImGui::EndDragDropSource();
  };
  const auto begin_catalog_drag = [this](const CatalogItem& item,
                                         const NodeCatalogPath& path) {
    if (!ImGui::BeginDragDropSource()) {
      return;
    }
    _catalog_drag.active = true;
    _catalog_drag.from_available = false;
    _catalog_drag.type_id = item.type_id;
    _catalog_drag.path = path;
    const unsigned char token = 0;
    ImGui::SetDragDropPayload(kCatalogDragPayload, &token, sizeof(token));
    if (item.kind == CatalogItem::Kind::Folder) {
      ImGui::TextUnformatted(
          tg::ui::NodeCatalogFolderLabel(item.name, _controller.nodeTypes())
              .c_str());
    } else {
      const tg::NodeTypeInfo* kind =
          ResolveCatalogNode(item, _controller.nodeTypes());
      ImGui::TextUnformatted(kind != nullptr ? kind->caption.c_str()
                                            : item.type_id.c_str());
    }
    ImGui::EndDragDropSource();
  };
  const auto start_rename = [this](const NodeCatalogPath& path,
                                   const std::string& name) {
    _catalog_rename_active = true;
    _catalog_rename_path = path;
    _catalog_rename_buffer = name;
    _catalog_rename_focus = true;
  };
  const auto cancel_rename = [this]() {
    _catalog_rename_active = false;
    _catalog_rename_path.clear();
    _catalog_rename_buffer.clear();
    _catalog_rename_focus = false;
  };
  const auto commit_rename = [this, &cancel_rename]() {
    if (!_catalog.RenameFolder(_catalog_rename_path, _catalog_rename_buffer)) {
      _catalog_rename_focus = true;
      return false;
    }
    cancel_rename();
    PersistNodeCatalog();
    return true;
  };
  // 目标文件夹被删除或移动后，改名状态不能继续指向旧路径。
  if (_catalog_rename_active && !_catalog.IsFolder(_catalog_rename_path)) {
    cancel_rename();
  }

  const ImVec2 start = ImGui::GetCursorScreenPos();
  const ImVec2 avail = ImGui::GetContentRegionAvail();
  const float min_available_height =
      (std::min)(kCatalogMinPaneHeightEpx * ui_scale, avail.y);
  const float available_height =
      (std::max)(min_available_height, avail.y * kCatalogAvailableHeightRatio);

  // Begin / End：Available 全量来源，只读，可搜索、拖到 My Catalog。
  ImGui::BeginChild("##CatalogAvailable", ImVec2(0.0f, available_height),
                    true);
  ImGui::SetCursorScreenPos(ImVec2(start.x + margin, start.y + margin));
  ImGui::TextUnformatted(tg::ui::Tr("Available"));
  if (_catalog_filter.capacity() < kFilterMinCapacity) {
    _catalog_filter.reserve(kFilterMinCapacity);
  }
  const std::size_t filter_buffer_size =
      _catalog_filter.capacity() + kTextTerminatorSize;
  ImGui::SetNextItemWidth(-FLT_MIN);
  ImGui::InputTextWithHint("##CatalogFilter", tg::ui::Tr("Type to filter"),
                           _catalog_filter.data(), filter_buffer_size,
                           ImGuiInputTextFlags_CallbackResize,
                           ResizePropertyText, &_catalog_filter);
  const std::vector<CatalogAvailableRow> available_rows =
      CollectAvailableRows(types, _catalog_filter);
  if (available_rows.empty()) {
    ImGui::TextDisabled("%s", tg::ui::Tr("No matching kinds"));
  }
  for (const CatalogAvailableRow& row : available_rows) {
    if (row.header) {
      ImGui::TextDisabled("%s",
                          tg::ui::Tr(tg::ui::NodeCategoryLabel(*row.kind)).c_str());
      continue;
    }
    if (row.kind == nullptr) {
      continue;
    }
    ImGui::PushID(row.kind->type_id.c_str());
    ImGui::Selectable(row.kind->caption.c_str(), false,
                      ImGuiSelectableFlags_SpanAllColumns);
    if (ImGui::IsItemHovered()) {
      const std::string_view description =
          tg::ui::NodeDescriptionText(*row.kind, _type_descriptions);
      // 覆盖为空且内置说明也为空时，不画空 tooltip。
      if (!description.empty()) {
        ImGui::SetTooltip("%s", std::string(description).c_str());
      }
    }
    begin_available_drag(*row.kind);
    // 右键加入当前选中文件夹；没有选中就加到根。
    if (ImGui::BeginPopupContextItem("CatalogAvailableContext")) {
      if (ImGui::MenuItem(tg::ui::Tr("Add to My Catalog"))) {
        const NodeCatalogPath parent = selected_folder();
        if (_catalog.AddNode(parent, row.kind->type_id)) {
          _catalog_collapsed.erase(NodeCatalogPathKey(parent));
          PersistNodeCatalog();
        }
      }
      ImGui::EndPopup();
    }
    ImGui::PopID();
  }
  ImGui::EndChild();

  ImGui::Spacing();
  const std::string drag_hint =
      std::string(kCatalogDragHintArrow) + "  " +
      tg::ui::Tr("Drag into My Catalog");
  const float hint_width = ImGui::CalcTextSize(drag_hint.c_str()).x;
  const float hint_avail = ImGui::GetContentRegionAvail().x;
  // 宽度允许时居中；窄侧栏保持左对齐，避免提示被裁掉。
  if (hint_avail > hint_width) {
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() +
                         (hint_avail - hint_width) * kCatalogHintCenterRatio);
  }
  ImGui::TextDisabled("%s", drag_hint.c_str());
  ImGui::Separator();
  ImGui::Spacing();

  // Begin / End：My Catalog 树，支持文件夹、条目、拖动排序和右键菜单。
  ImGui::BeginChild("##CatalogMy", ImVec2(0.0f, 0.0f), true);
  if (ImGui::Selectable(tg::ui::Tr("My Catalog"))) {
    _catalog_selected_folder.clear();
  }
  set_drop_target({}, _catalog.items().size());
  if (ImGui::BeginPopupContextItem("CatalogRootContext")) {
    if (ImGui::MenuItem(tg::ui::Tr("+ Folder"))) {
      _catalog_pending_folder.active = true;
      _catalog_pending_folder.parent.clear();
    }
    ImGui::EndPopup();
  }

  std::function<void(const std::vector<CatalogItem>&, const NodeCatalogPath&,
                     int)>
      draw_items;
  draw_items = [&](const std::vector<CatalogItem>& items,
                   const NodeCatalogPath& parent_path, int depth) {
    for (std::size_t index = 0; index < items.size(); ++index) {
      const CatalogItem& item = items[index];
      NodeCatalogPath path = parent_path;
      path.push_back(index);
      const std::string path_key = NodeCatalogPathKey(path);
      ImGui::PushID(path_key.c_str());

      if (item.kind == CatalogItem::Kind::Folder) {
        // 正在改名的文件夹画输入框，其它动作等提交后再走。
        if (_catalog_rename_active && _catalog_rename_path == path) {
          const float indent =
              (kExplorerTreeBasePaddingEpx +
               static_cast<float>(depth) * kExplorerTreeIndentEpx) *
              ui_scale;
          ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);
          ImGui::SetNextItemWidth(-FLT_MIN);
          if (_catalog_rename_focus) {
            ImGui::SetKeyboardFocusHere();
            _catalog_rename_focus = false;
          }
          const std::size_t text_buffer_size =
              _catalog_rename_buffer.capacity() + kTextTerminatorSize;
          PushExplorerRenameStyle();
          const bool enter_pressed = ImGui::InputText(
              "##CatalogRename", _catalog_rename_buffer.data(),
              text_buffer_size,
              ImGuiInputTextFlags_CallbackResize |
                  ImGuiInputTextFlags_EnterReturnsTrue |
                  ImGuiInputTextFlags_AutoSelectAll,
              ResizePropertyText, &_catalog_rename_buffer);
          const bool item_focused = ImGui::IsItemFocused();
          const bool item_hovered = ImGui::IsItemHovered();
          PopExplorerRenameStyle();
          // Esc 取消，不改文件夹名。
          if (item_focused && ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            cancel_rename();
          } else if (enter_pressed) {
            if (text_is_blank(_catalog_rename_buffer)) {
              _catalog_rename_focus = true;
            } else if (!commit_rename() && (item_hovered || item_focused)) {
              ImGui::SetTooltip(
                  "%s", tg::ui::Tr("Name already exists in this folder"));
            }
          } else if (ImGui::IsItemDeactivatedAfterEdit()) {
            if (!commit_rename()) {
              cancel_rename();
            }
          }
          ImGui::PopID();
          continue;
        }

        const bool open =
            _catalog_collapsed.find(path_key) == _catalog_collapsed.end();
        const std::string folder_label =
            tg::ui::NodeCatalogFolderLabel(item.name, types);
        const ExplorerRowAction action = ShowExplorerRow(
            "##CatalogFolderRow", folder_label.c_str(), depth,
            _catalog_selected_folder == path, true, open);
        // 点箭头只展开/收起，点行名选中文件夹。
        if (action == ExplorerRowAction::Toggle) {
          if (open) {
            _catalog_collapsed.insert(path_key);
          } else {
            _catalog_collapsed.erase(path_key);
          }
        } else if (action == ExplorerRowAction::Activate) {
          _catalog_selected_folder = path;
        }
        begin_catalog_drag(item, path);
        // 上半行插入到文件夹前面，下半行放进文件夹里。
        const ImVec2 row_min = ImGui::GetItemRectMin();
        const ImVec2 row_max = ImGui::GetItemRectMax();
        const bool insert_before =
            ImGui::GetIO().MousePos.y <
            (row_min.y + row_max.y) * kCatalogDropInsertBeforeRatio;
        set_drop_target(insert_before ? parent_path : path,
                        insert_before ? index : item.items.size());
        if (ImGui::BeginPopupContextItem("CatalogFolderContext")) {
          if (ImGui::MenuItem(tg::ui::Tr("+ Folder"))) {
            _catalog_pending_folder.active = true;
            _catalog_pending_folder.parent = path;
            _catalog_collapsed.erase(path_key);
          }
          if (ImGui::MenuItem(tg::ui::Tr("Rename"))) {
            start_rename(path, item.name);
          }
          if (ImGui::MenuItem(tg::ui::Tr("Delete"))) {
            _catalog_pending_remove = path;
          }
          ImGui::EndPopup();
        }
        if (open) {
          draw_items(item.items, path, depth + 1);
        }
        ImGui::PopID();
        continue;
      }

      const tg::NodeTypeInfo* kind = ResolveCatalogNode(item, types);
      std::string label =
          kind != nullptr
              ? kind->caption
              : item.type_id + " (" + tg::ui::Tr("Missing kind") + ")";
      ShowExplorerRow("##CatalogNodeRow", label.c_str(), depth, false, false,
                      false);
      // 选中节点条目时，后续添加落到它所在的文件夹。
      if (ImGui::IsItemClicked(ImGuiMouseButton_Left)) {
        _catalog_selected_folder = parent_path;
      }
      if (kind != nullptr && ImGui::IsItemHovered()) {
        const std::string_view description =
            tg::ui::NodeDescriptionText(*kind, _type_descriptions);
        // 没有说明文字时不画空 tooltip。
        if (!description.empty()) {
          ImGui::SetTooltip("%s", std::string(description).c_str());
        }
      }
      begin_catalog_drag(item, path);
      const ImVec2 row_min = ImGui::GetItemRectMin();
      const ImVec2 row_max = ImGui::GetItemRectMax();
      const bool insert_before =
          ImGui::GetIO().MousePos.y <
          (row_min.y + row_max.y) * kCatalogDropInsertBeforeRatio;
      set_drop_target(parent_path, insert_before ? index : index + 1);
      if (ImGui::BeginPopupContextItem("CatalogNodeContext")) {
        // 只有已注册种类才有内置说明可覆盖。
        if (kind != nullptr &&
            ImGui::MenuItem(tg::ui::Tr("Edit Description"))) {
          const std::string_view description =
              tg::ui::NodeDescriptionText(*kind, _type_descriptions);
          _type_description_edit.active = true;
          _type_description_edit.open_requested = true;
          _type_description_edit.type_id = kind->type_id;
          _type_description_edit.buffer = std::string(description);
          _type_description_edit.focus = true;
        }
        if (ImGui::MenuItem(tg::ui::Tr("Delete"))) {
          _catalog_pending_remove = path;
        }
        ImGui::EndPopup();
      }
      ImGui::PopID();
    }
  };
  draw_items(_catalog.items(), {}, 1);

  if (_catalog.items().empty()) {
    ImGui::TextDisabled("%s", tg::ui::Tr("My Catalog is empty"));
    ImGui::TextDisabled("%s", tg::ui::Tr("Add node kinds in Node Catalog"));
  }
  ImGui::EndChild();

  bool catalog_changed = false;
  if (_catalog_pending_folder.active) {
    NodeCatalogPath parent = _catalog_pending_folder.parent;
    // 目标文件夹可能已被本轮删除，失效就退回根。
    if (!parent.empty() && !_catalog.IsFolder(parent)) {
      parent.clear();
    }
    std::string name = kCatalogNewFolderName;
    bool added = false;
    for (int suffix = 1; suffix <= kCatalogFolderNameMaxAttempts; ++suffix) {
      if (_catalog.AddFolder(parent, name)) {
        added = true;
        break;
      }
      name = std::string(kCatalogNewFolderName) + " " +
             std::to_string(suffix + 1);
    }
    if (added) {
      NodeCatalogPath new_path = parent;
      if (parent.empty()) {
        new_path.push_back(_catalog.items().size() - 1u);
      } else {
        const CatalogItem* parent_item = _catalog.ItemAt(parent);
        new_path.push_back(parent_item->items.size() - 1u);
      }
      _catalog_selected_folder = new_path;
      _catalog_collapsed.erase(NodeCatalogPathKey(parent));
      _catalog_collapsed.erase(NodeCatalogPathKey(new_path));
      start_rename(new_path, name);
      catalog_changed = true;
    }
    _catalog_pending_folder = CatalogPendingFolder{};
  }
  if (_catalog_pending_move.active) {
    NodeCatalogPath parent = _catalog_pending_move.parent;
    if (!parent.empty() && !_catalog.IsFolder(parent)) {
      parent.clear();
    }
    if (_catalog_pending_move.from_available) {
      if (_catalog.AddNode(parent, _catalog_pending_move.type_id)) {
        catalog_changed = true;
      }
    } else if (_catalog.MoveItem(_catalog_pending_move.source, parent,
                                 _catalog_pending_move.insert_index)) {
      catalog_changed = true;
    }
    if (catalog_changed) {
      _catalog_collapsed.erase(NodeCatalogPathKey(parent));
    }
    _catalog_pending_move = CatalogPendingMove{};
  }
  if (_catalog_pending_remove.has_value()) {
    const NodeCatalogPath path = *_catalog_pending_remove;
    const CatalogItem* item = _catalog.ItemAt(path);
    if (item != nullptr) {
      const bool removed =
          item->kind == CatalogItem::Kind::Folder
              ? _catalog.RemoveFolder(path)
              : _catalog.RemoveNode(item->type_id);
      if (removed) {
        catalog_changed = true;
        // 选中的文件夹在删除范围内时退回根。
        if (path_is_prefix(path, _catalog_selected_folder)) {
          _catalog_selected_folder.clear();
        }
        _catalog_collapsed.erase(NodeCatalogPathKey(path));
      }
    }
    _catalog_pending_remove.reset();
  }
  if (!_catalog.IsFolder(_catalog_selected_folder)) {
    _catalog_selected_folder.clear();
  }
  if (catalog_changed) {
    PersistNodeCatalog();
  }

  const std::string description_popup =
      std::string(tg::ui::Tr("Edit Description")) +
      kCatalogDescriptionPopupIdSuffix;
  // 右键菜单只登记请求；弹窗在树画完之后打开，避免嵌在菜单 popup 里。
  if (_type_description_edit.open_requested) {
    ImGui::OpenPopup(description_popup.c_str());
    _type_description_edit.open_requested = false;
  }
  // Begin / End：My Catalog 的类型说明编辑弹窗，保存到用户配置。
  if (_type_description_edit.active) {
    const float ui_scale = UiScale();
    const float popup_width = kCatalogDescriptionPopupWidthEpx * ui_scale;
    ImGui::SetNextWindowSizeConstraints(ImVec2(popup_width, 0.0f),
                                        ImVec2(popup_width, FLT_MAX));
    if (ImGui::BeginPopupModal(description_popup.c_str(),
                               &_type_description_edit.active,
                               ImGuiWindowFlags_AlwaysAutoResize)) {
      const tg::NodeTypeInfo* edited_kind =
          tg::ui::FindNodeType(_controller, _type_description_edit.type_id);
      // 种类已从注册表移除时仍允许保存覆盖，按 type_id 保留。
      if (edited_kind != nullptr) {
        ImGui::TextUnformatted(edited_kind->caption.c_str());
        ImGui::TextDisabled("%s", edited_kind->type_id.c_str());
      } else {
        ImGui::TextDisabled("%s", _type_description_edit.type_id.c_str());
      }
      if (_type_description_edit.buffer.capacity() <
          kCatalogDescriptionMinCapacity) {
        _type_description_edit.buffer.reserve(kCatalogDescriptionMinCapacity);
      }
      const std::size_t description_buffer_size =
          _type_description_edit.buffer.capacity() + kTextTerminatorSize;
      if (_type_description_edit.focus) {
        ImGui::SetKeyboardFocusHere();
        _type_description_edit.focus = false;
      }
      ImGui::InputTextMultiline(
          "##TypeDescription", _type_description_edit.buffer.data(),
          description_buffer_size,
          ImVec2(-FLT_MIN,
                 ImGui::GetTextLineHeight() *
                     static_cast<float>(kCatalogDescriptionLineCount)),
          ImGuiInputTextFlags_CallbackResize, ResizePropertyText,
          &_type_description_edit.buffer);
      const bool save_pressed =
          Button(tg::ui::Tr("Save"), ButtonKind::Primary);
      ImGui::SameLine();
      const bool reset_pressed = Button(tg::ui::Tr("Reset to Default"));
      ImGui::SameLine();
      const bool cancel_pressed = Button(tg::ui::Tr("Cancel"));
      // 空白文本等于删除覆盖，回到注册表内置说明。
      if (save_pressed) {
        _type_descriptions.Set(_type_description_edit.type_id,
                               _type_description_edit.buffer);
        PersistTypeDescriptions();
        _type_description_edit.active = false;
        ImGui::CloseCurrentPopup();
      } else if (reset_pressed) {
        _type_descriptions.Remove(_type_description_edit.type_id);
        PersistTypeDescriptions();
        _type_description_edit.active = false;
        ImGui::CloseCurrentPopup();
      } else if (cancel_pressed) {
        _type_description_edit.active = false;
        ImGui::CloseCurrentPopup();
      }
      ImGui::EndPopup();
    } else {
      // 弹窗被 Esc 或右上角关闭时清掉编辑状态，避免下一帧继续尝试打开。
      _type_description_edit.active = false;
    }
  }

  // 松开左键后清掉拖拽来源；落点已在同一帧处理完。
  if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
    _catalog_drag.active = false;
  }
}
