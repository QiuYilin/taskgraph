#pragma once

#include "ExplorerRow.hpp"
#include "I18n.hpp"
#include "NodeHelp.hpp"
#include "ThemeStyle.hpp"
#include "UiScale.hpp"

#include <string>

// 节点种类弹窗。在主侧栏窗口的 ID 栈里 BeginPopup。

// 节点种类选择浮层：过滤框与紧凑整行 Selectable；悬停行用原生 tooltip 显示说明。
inline void Ui::ShowPickNodeKindPopup(
    const std::vector<std::shared_ptr<tg::Graph>>& graphs) {
  const float ui_scale = UiScale();
  ImGui::SetNextWindowSizeConstraints(
      ImVec2(kPickNodeKindMinWidthEpx * ui_scale, 0.0f),
      ImVec2(FLT_MAX, FLT_MAX));

  PushQuickPickStyle();
  const bool popup_open = ImGui::BeginPopup(kPickNodeKindPopupId);
  if (popup_open) {
    const auto set_catalog_source = [this](PickCatalogSource source) {
      if (_focus.pick_catalog_source() == source) {
        return;
      }
      _focus.pick_catalog_source() = source;
      PersistSession();
    };
    if (TextAction(tg::ui::Tr("Available"), WidgetMetrics{},
                   _focus.pick_catalog_source() ==
                       PickCatalogSource::Available)) {
      set_catalog_source(PickCatalogSource::Available);
    }
    ImGui::SameLine();
    if (TextAction(tg::ui::Tr("My Catalog"), WidgetMetrics{},
                   _focus.pick_catalog_source() ==
                       PickCatalogSource::MyCatalog)) {
      set_catalog_source(PickCatalogSource::MyCatalog);
    }
    ImGui::Separator();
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
    const bool filtering = !_focus.pick_filter().empty();
    // 种类行共用：画一行、悬停显示说明、选中后只进入落点。
    const auto show_kind_row = [&](const char* id, const tg::NodeTypeInfo& kind,
                                   int depth) {
      ImGui::PushID(kind.type_id.c_str());
      const ExplorerRowAction action =
          ShowExplorerRow(id, kind.caption.c_str(), depth, false, false, false);
      const ImVec2 row_min = ImGui::GetItemRectMin();
      const ImVec2 row_max = ImGui::GetItemRectMax();
      // 过滤框持有 ActiveId，IsItemHovered 会把它当阻塞；
      // 这里按矩形判断悬停，说明仍交给原生 tooltip 定位。
      if (action == ExplorerRowAction::None &&
          ImGui::IsMouseHoveringRect(row_min, row_max)) {
        std::string meta = kind.type_id;
        const std::string_view category = tg::ui::NodeCategoryLabel(kind);
        // 空分类是默认组，不拼进元信息行。
        if (!category.empty()) {
          meta += " · ";
          meta += tg::ui::Tr(category);
        }
        const ImVec2 view_min = ImGui::GetWindowPos();
        const ImVec2 view_size = ImGui::GetWindowSize();
        const ImVec2 view_max(view_min.x + view_size.x,
                              view_min.y + view_size.y);
        ShowHoverPreview(kind.caption, meta,
                         tg::ui::NodeDescriptionText(kind, _type_descriptions),
                         row_min, row_max, view_min, view_max);
      }
      if (action == ExplorerRowAction::Activate) {
        if (ArmPickedNodeKind(graphs, _focus, kind.type_id, kind.caption)) {
          _armed_placement_waits_for_release = true;
        }
        ImGui::CloseCurrentPopup();
      }
      ImGui::PopID();
    };
    if (_focus.pick_catalog_source() == PickCatalogSource::Available) {
      const std::vector<CatalogAvailableRow> rows =
          CollectAvailableRows(_controller.nodeTypes(), _focus.pick_filter());
      // 分类标题折叠时跳过该组条目；过滤时忽略折叠，命中项始终可见。
      std::string hidden_category;
      for (const CatalogAvailableRow& row : rows) {
        if (row.kind == nullptr) {
          continue;
        }
        // 分类标题也是树的父行；收起后只留标题。
        if (row.header) {
          const std::string category = row.kind->category;
          bool open =
              filtering ||
              _available_collapsed.find(category) ==
                  _available_collapsed.end();
          ImGui::PushID(category.c_str());
          const ExplorerRowAction action = ShowExplorerRow(
              "##PickNodeKindAvailableCategory",
              tg::ui::Tr(tg::ui::NodeCategoryLabel(*row.kind)).c_str(), 0,
              false, !filtering, open);
          ImGui::PopID();
          // 过滤时不画 chevron，也不改折叠状态。
          if (!filtering && action == ExplorerRowAction::Toggle) {
            if (open) {
              _available_collapsed.insert(category);
            } else {
              _available_collapsed.erase(category);
            }
            open = !open;
          }
          hidden_category = open ? std::string() : category;
          continue;
        }
        if (!hidden_category.empty() &&
            row.kind->category == hidden_category) {
          continue;
        }
        show_kind_row("##PickNodeKindAvailableRow", *row.kind,
                      row.kind->category.empty() ? 0 : 1);
      }
      if (rows.empty()) {
        // 没有已注册种类或过滤无命中。
        if (_focus.pick_filter().empty()) {
          ImGui::TextDisabled("%s", tg::ui::Tr("No node kinds available"));
        } else {
          ImGui::TextDisabled("%s", tg::ui::Tr(kPickNodeKindEmptyLabel));
        }
      }
    } else {
      const std::vector<CatalogPickerRow> rows =
          CollectPickerRows(_catalog, _controller.nodeTypes(),
                            _focus.pick_filter());
      // 收起父目录后跳过整棵子树；过滤时忽略折叠状态，保证命中项可见。
      int hidden_below_depth = -1;
      for (const CatalogPickerRow& row : rows) {
        if (hidden_below_depth >= 0) {
          if (row.depth > hidden_below_depth) {
            continue;
          }
          hidden_below_depth = -1;
        }
        // 分类标题也是树的父行；空分类仍保留标题。
        if (row.header) {
          const std::string folder_label = tg::ui::NodeCatalogFolderLabel(
              row.folder_name, _controller.nodeTypes());
          const std::string path_key = NodeCatalogPathKey(row.folder_path);
          bool open =
              filtering ||
              _pick_collapsed.find(path_key) == _pick_collapsed.end();
          ImGui::PushID(path_key.c_str());
          const ExplorerRowAction action = ShowExplorerRow(
              "##PickNodeKindFolder", tg::ui::Tr(folder_label).c_str(),
              row.depth, false, !filtering, open);
          ImGui::PopID();
          // 过滤时没有 chevron，也不改折叠状态。
          if (!filtering && action == ExplorerRowAction::Toggle) {
            if (open) {
              _pick_collapsed.insert(path_key);
            } else {
              _pick_collapsed.erase(path_key);
            }
            open = !open;
          }
          if (!open) {
            hidden_below_depth = row.depth;
          }
          continue;
        }
        // 失效 type_id 只显示结构，不进入落点；保留树缩进。
        if (row.missing) {
          const float indent =
              (kExplorerTreeBasePaddingEpx +
               static_cast<float>(row.depth) * kExplorerTreeIndentEpx +
               kExplorerTreeChevronBoxEpx) *
              ui_scale;
          ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);
          ImGui::TextDisabled("%s (%s)", row.type_id.c_str(),
                              tg::ui::Tr("Missing kind"));
          continue;
        }
        const tg::NodeTypeInfo* kind = row.kind;
        if (kind == nullptr) {
          continue;
        }
        show_kind_row("##PickNodeKindRow", *kind, row.depth);
      }
      if (rows.empty()) {
        // 没有过滤时提示目录为空，并指向 Available 的添加入口。
        if (_focus.pick_filter().empty()) {
          ImGui::TextDisabled("%s", tg::ui::Tr("My Catalog is empty"));
          ImGui::TextDisabled("%s",
                              tg::ui::Tr("Add node kinds in Node Catalog"));
        } else {
          ImGui::TextDisabled("%s", tg::ui::Tr(kPickNodeKindEmptyLabel));
        }
      }
    }
    ImGui::EndPopup();
  }
  PopQuickPickStyle();
}
