#pragma once

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// Node Catalog 主侧栏：上方 Available 全量来源，下方可编辑的 My Catalog。
inline constexpr float kCatalogAvailableMaxHeightRatio = 0.5f;
inline constexpr float kCatalogMinPaneHeightEpx = 96.0f;
inline constexpr float kCatalogDropInsertBeforeRatio = 0.5f;
inline constexpr float kCatalogHintCenterRatio = 0.5f;
// 分节内容左右留白与行文字缩进；行文字从节标题文字下方再缩一级。
inline constexpr float kCatalogPanePaddingEpx = 8.0f;
inline constexpr float kCatalogHintPaddingEpx = 4.0f;
// 过滤框与列表行同高，避免在窄侧栏里比树行更抢眼。
inline constexpr float kCatalogFilterHeightRatio = kOutputControlHeightRatio;
inline constexpr const char* kCatalogDragHintArrow = "\xE2\x86\x93";
inline constexpr const char* kCatalogDragPayload = "NodeCatalogItem";
inline constexpr const char* kCatalogNewCategoryName = "New Category";
inline constexpr int kCatalogCategoryNameMaxAttempts = 1000;
inline constexpr const char* kCatalogDescriptionPopupIdSuffix =
    "###CatalogEditDescription";
inline constexpr float kCatalogDescriptionPopupWidthEpx = 420.0f;
inline constexpr int kCatalogDescriptionLineCount = 6;
inline constexpr std::size_t kCatalogDescriptionMinCapacity = 256;

inline void Ui::PersistNodeCatalog() {
  const std::filesystem::path path =
      NodeCatalog::filePath(UiSession::configDirectory(_app_config_name));
  if (!_catalog.SaveTo(path)) {
    tg::logError("Save node catalog failed: {}", path.string());
  }
}

inline void Ui::PersistTypeDescriptions() {
  const std::filesystem::path path = NodeTypeDescriptions::filePath(
      UiSession::configDirectory(_app_config_name));
  if (!_type_descriptions.SaveTo(path)) {
    tg::logError("Save node type descriptions failed: {}", path.string());
  }
}

inline void Ui::ShowNodeCatalogSideBar() {
  const float ui_scale = UiScale();
  const auto& types = _controller.nodeTypes();

  // 悬停说明走右侧浮动预览；空说明不弹。
  const auto show_description_tooltip = [this](const tg::NodeTypeInfo& kind) {
    std::string meta = kind.type_id;
    const std::string_view category = tg::ui::NodeCategoryLabel(kind);
    // 空分类是默认组，不拼进元信息行。
    if (!category.empty()) {
      meta += " · ";
      meta += tg::ui::Tr(category);
    }
    const ImVec2 view_min = ImGui::GetWindowPos();
    const ImVec2 view_size = ImGui::GetWindowSize();
    const ImVec2 view_max(view_min.x + view_size.x, view_min.y + view_size.y);
    ShowHoverPreview(kind.caption, meta,
                     tg::ui::NodeDescriptionText(kind, _type_descriptions),
                     ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), view_min,
                     view_max);
  };
  const auto selected_folder = [this]() {
    return SelectedCatalogFolder(_catalog, _catalog_focus);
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
  // 目标分类被删除或移动后，改名状态不能继续指向旧路径。
  if (_catalog_rename_active && !_catalog.IsFolder(_catalog_rename_path)) {
    cancel_rename();
  }

  const ImVec2 avail = ImGui::GetContentRegionAvail();
  const float pane_padding = kCatalogPanePaddingEpx * ui_scale;
  const float row_text_indent =
      (kExplorerTreeBasePaddingEpx + kExplorerTreeChevronBoxEpx) * ui_scale;
  std::vector<CatalogAvailableRow> available_rows =
      CollectAvailableRows(types, _catalog_filter);
  // 折叠的分类只留标题，供高度计算；过滤时忽略折叠状态。
  const auto visible_available_rows =
      [this](const std::vector<CatalogAvailableRow>& rows) {
        std::vector<CatalogAvailableRow> visible;
        std::string hidden_category;
        for (const CatalogAvailableRow& row : rows) {
          if (row.kind == nullptr) {
            continue;
          }
          if (row.header) {
            const bool collapsed =
                _catalog_filter.empty() &&
                _available_collapsed.find(row.kind->category) !=
                    _available_collapsed.end();
            hidden_category = collapsed ? row.kind->category : std::string();
            visible.push_back(row);
            continue;
          }
          if (hidden_category.empty() ||
              row.kind->category != hidden_category) {
            visible.push_back(row);
          }
        }
        return visible;
      };
  std::vector<CatalogAvailableRow> visible_rows =
      visible_available_rows(available_rows);
  // 上方只按内容占高，最多占一半；剩下的高度留给可编辑的 My Catalog。
  const float min_available_height =
      (std::min)(kCatalogMinPaneHeightEpx * ui_scale, avail.y);
  const float max_available_height =
      (std::max)(min_available_height,
                 avail.y * kCatalogAvailableMaxHeightRatio);
  const float row_height = kExplorerTreeRowHeightEpx * ui_scale;
  const float filter_height =
      kCatalogFilterHeightRatio * kBodyFontSizeEpx * ui_scale;
  const float available_content_height =
      pane_padding * kFramePaddingSideCount + row_height + filter_height +
      kCatalogHintPaddingEpx * ui_scale +
      static_cast<float>(visible_rows.size()) * row_height +
      (visible_rows.empty() ? row_height : 0.0f);
  const float available_height =
      std::clamp(available_content_height, min_available_height,
                 max_available_height);

  // 分节内部不留窗口边距，标题、过滤框和树行共用同一左基准。
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                      ImVec2(0.0f, pane_padding));
  // Begin / End：Available 全量来源，只读，可搜索、拖到 My Catalog。
  ImGui::BeginChild("##CatalogAvailable", ImVec2(0.0f, available_height),
                    false);
  ShowExplorerRow("##CatalogAvailableHeader", tg::ui::Tr("AVAILABLE"), 0,
                  false, false, false);
  ImGui::SetCursorPosX(row_text_indent);
  ImGui::SetNextItemWidth(-pane_padding);
  // 过滤框在本帧更新缓冲，列表同步重算，高度下一帧再收紧。
  if (FilterInput("##CatalogFilter", tg::ui::Tr("Type to filter"),
                  FilterInputState{&_catalog_filter, nullptr,
                                   kFilterMinCapacity},
                  WidgetMetrics{kCatalogFilterHeightRatio, 0.0f, false})) {
    available_rows = CollectAvailableRows(types, _catalog_filter);
    visible_rows = visible_available_rows(available_rows);
  }
  ImGui::Dummy(ImVec2(0.0f, kCatalogHintPaddingEpx * ui_scale));
  if (visible_rows.empty()) {
    ImGui::SetCursorPosX(row_text_indent + kExplorerTreeIndentEpx * ui_scale);
    ImGui::TextDisabled("%s", tg::ui::Tr("No matching kinds"));
  }
  // 分类收起时跳过该组条目；过滤时忽略折叠，命中项始终可见。
  std::string hidden_category;
  for (const CatalogAvailableRow& row : available_rows) {
    if (row.kind == nullptr) {
      continue;
    }
    // 分组标题比条目高一级；用分组首个种类提供稳定 ID。
    if (row.header) {
      const bool filtering = !_catalog_filter.empty();
      bool open =
          filtering ||
          _available_collapsed.find(row.kind->category) ==
              _available_collapsed.end();
      ImGui::PushID(row.kind->type_id.c_str());
      const ExplorerRowAction action = ShowExplorerRow(
          "##CatalogAvailableCategory",
          tg::ui::Tr(tg::ui::NodeCategoryLabel(*row.kind)).c_str(), 1, false,
          !filtering, open);
      ImGui::PopID();
      if (!filtering && action == ExplorerRowAction::Toggle) {
        if (open) {
          _available_collapsed.insert(row.kind->category);
        } else {
          _available_collapsed.erase(row.kind->category);
        }
        open = !open;
      }
      hidden_category = open ? std::string() : row.kind->category;
      continue;
    }
    if (!hidden_category.empty() &&
        row.kind->category == hidden_category) {
      continue;
    }
    ImGui::PushID(row.kind->type_id.c_str());
    ShowExplorerRow("##CatalogAvailableRow", row.kind->caption.c_str(), 2,
                    AvailableRowSelected(_catalog_focus, row.kind->type_id),
                    false, false);
    if (ImGui::IsItemClicked(ImGuiMouseButton_Left) ||
        ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
      SelectAvailableRow(_catalog_focus, row.kind->type_id);
    }
    if (ImGui::IsItemHovered()) {
      show_description_tooltip(*row.kind);
    }
    begin_available_drag(*row.kind);
    // 右键加入当前选中分类；没有选中就加到根。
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
  ImGui::PopStyleVar();

  // 拖拽提示放在两段之间的独立带里，用上下分隔线夹住。
  ImGui::Separator();
  ImGui::Dummy(ImVec2(0.0f, kCatalogHintPaddingEpx * ui_scale));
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
  ImGui::Dummy(ImVec2(0.0f, kCatalogHintPaddingEpx * ui_scale));
  ImGui::Separator();
  ImGui::Dummy(ImVec2(0.0f, kCatalogHintPaddingEpx * ui_scale));

  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                      ImVec2(0.0f, pane_padding));
  // Begin / End：My Catalog 树，支持分类、条目、拖动排序和右键菜单。
  ImGui::BeginChild("##CatalogMy", ImVec2(0.0f, 0.0f), false);
  // 节标题同时是根行：点它清掉 MY CATALOG 选中，拖到它是加到根。
  const ExplorerRowAction root_action = ShowExplorerRow(
      "##CatalogRootRow", tg::ui::Tr("MY CATALOG"), 0, false, false, false);
  if (root_action == ExplorerRowAction::Activate) {
    ClearMyCatalogSelection(_catalog_focus);
  }
  set_drop_target({}, _catalog.items().size());
  if (ImGui::BeginPopupContextItem("CatalogRootContext")) {
    if (ImGui::MenuItem(tg::ui::Tr("+ Category"))) {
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
        // 正在改名的分类画输入框，其它动作等提交后再走。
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
          // Esc 取消，不改分类名。
          if (item_focused && ImGui::IsKeyPressed(ImGuiKey_Escape)) {
            cancel_rename();
          } else if (enter_pressed) {
            if (text_is_blank(_catalog_rename_buffer)) {
              _catalog_rename_focus = true;
            } else if (!commit_rename() && (item_hovered || item_focused)) {
              ShowItemTooltip(tg::ui::Tr("Name already exists in this category"),
                              kDescriptionTooltipWrapWidthEpx);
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
            CatalogFolderRowSelected(_catalog_focus, path), true, open);
        const bool right_clicked =
            ImGui::IsItemClicked(ImGuiMouseButton_Right);
        // 点箭头只展开/收起，点行名或右键整行选中分类。
        if (action == ExplorerRowAction::Toggle) {
          if (open) {
            _catalog_collapsed.insert(path_key);
          } else {
            _catalog_collapsed.erase(path_key);
          }
        } else if (action == ExplorerRowAction::Activate || right_clicked) {
          SelectCatalogFolder(_catalog_focus, path);
        }
        begin_catalog_drag(item, path);
        // 上半行插入到分类前面，下半行放进分类里。
        const ImVec2 row_min = ImGui::GetItemRectMin();
        const ImVec2 row_max = ImGui::GetItemRectMax();
        const bool insert_before =
            ImGui::GetIO().MousePos.y <
            (row_min.y + row_max.y) * kCatalogDropInsertBeforeRatio;
        set_drop_target(insert_before ? parent_path : path,
                        insert_before ? index : item.items.size());
        if (ImGui::BeginPopupContextItem("CatalogFolderContext")) {
          if (ImGui::MenuItem(tg::ui::Tr("+ Category"))) {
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
      ShowExplorerRow("##CatalogNodeRow", label.c_str(), depth,
                      CatalogNodeRowSelected(_catalog_focus, item.type_id),
                      false, false);
      // 左键或右键都选中节点条目；后续添加落到它所在的分类。
      if (ImGui::IsItemClicked(ImGuiMouseButton_Left) ||
          ImGui::IsItemClicked(ImGuiMouseButton_Right)) {
        SelectCatalogNode(_catalog_focus, item.type_id, parent_path);
      }
      if (kind != nullptr && ImGui::IsItemHovered()) {
        show_description_tooltip(*kind);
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
    ImGui::SetCursorPosX(row_text_indent + kExplorerTreeIndentEpx * ui_scale);
    ImGui::TextDisabled("%s", tg::ui::Tr("My Catalog is empty"));
    ImGui::SetCursorPosX(row_text_indent + kExplorerTreeIndentEpx * ui_scale);
    ImGui::TextDisabled("%s", tg::ui::Tr("Add node kinds in Node Catalog"));
  }
  ImGui::EndChild();
  ImGui::PopStyleVar();

  bool catalog_changed = false;
  if (_catalog_pending_folder.active) {
    NodeCatalogPath parent = _catalog_pending_folder.parent;
    // 目标分类可能已被本轮删除，失效就退回根。
    if (!parent.empty() && !_catalog.IsFolder(parent)) {
      parent.clear();
    }
    std::string name = tg::ui::Tr(kCatalogNewCategoryName);
    bool added = false;
    for (int suffix = 1; suffix <= kCatalogCategoryNameMaxAttempts; ++suffix) {
      if (_catalog.AddFolder(parent, name)) {
        added = true;
        break;
      }
      name = std::string(tg::ui::Tr(kCatalogNewCategoryName)) + " " +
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
      SelectCatalogFolder(_catalog_focus, new_path);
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
        // 选中项在删除范围内时退回根。
        if (path_is_prefix(path, _catalog_focus.selected_folder)) {
          ClearMyCatalogSelection(_catalog_focus);
        }
        _catalog_collapsed.erase(NodeCatalogPathKey(path));
      }
    }
    _catalog_pending_remove.reset();
  }
  SyncCatalogFocus(_catalog_focus, _catalog);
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
