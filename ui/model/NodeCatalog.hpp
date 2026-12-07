#pragma once

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "UiSession.hpp"
#include "WorkbenchEdits.hpp"

#include "taskgraph/Log.hpp"
#include "taskgraph/NodeRegistry.hpp"

/** \brief 用户节点目录里的索引路径；从根开始逐层记录文件夹下标。 */
using NodeCatalogPath = std::vector<std::size_t>;

/** \brief 目录树的一项：文件夹或指向注册表 type_id 的节点条目。 */
struct CatalogItem {
  enum class Kind { Folder, Node };

  Kind kind = Kind::Node;
  std::string name;                /**< 文件夹名；节点条目为空。 */
  std::string type_id;             /**< 节点条目的注册表 type_id。 */
  std::vector<CatalogItem> items;  /**< 文件夹子项；节点条目为空。 */

  static CatalogItem Folder(std::string folder_name) {
    CatalogItem item;
    item.kind = Kind::Folder;
    item.name = std::move(folder_name);
    return item;
  }

  static CatalogItem Node(std::string node_type_id) {
    CatalogItem item;
    item.kind = Kind::Node;
    item.type_id = std::move(node_type_id);
    return item;
  }
};

/** \brief Quick Pick / Available 的一行；header 行没有对应节点种类。 */
struct CatalogPickerRow {
  bool header = false;
  std::string folder_name;
  const tg::NodeTypeInfo* kind = nullptr;
  bool missing = false;
  std::string type_id;
  int depth = 0;               /**< 树缩进层级；根层为 0。 */
  NodeCatalogPath folder_path; /**< header 行的文件夹路径；其它行为空。 */
};

/** \brief 全量来源的一行；header 行带该分组的第一个种类，供本地化分类名。 */
struct CatalogAvailableRow {
  bool header = false;
  const tg::NodeTypeInfo* kind = nullptr;
};

/** \brief 路径的稳定字符串键，供展开/折叠集合使用。 */
inline std::string NodeCatalogPathKey(const NodeCatalogPath& path) {
  std::string key;
  for (std::size_t index : path) {
    key += '/';
    key += std::to_string(index);
  }
  return key;
}

/** \brief 路径的父路径；根路径没有父路径，返回空。 */
inline NodeCatalogPath NodeCatalogParentPath(const NodeCatalogPath& path) {
  if (path.empty()) {
    return {};
  }
  return NodeCatalogPath(path.begin(), path.end() - 1);
}

/** \brief 单份用户节点目录（Composite）：文件夹 + type_id 条目 + schema_version。 */
class NodeCatalog {
 public:
  static constexpr int kSchemaVersion = 1;
  static constexpr const char* kFileName = "node_catalog.json";
  static constexpr const char* kKeySchemaVersion = "schema_version";
  static constexpr const char* kKeyItems = "items";
  static constexpr const char* kKeyKind = "kind";
  static constexpr const char* kKeyName = "name";
  static constexpr const char* kKeyTypeId = "type_id";
  static constexpr const char* kKindFolder = "folder";
  static constexpr const char* kKindNode = "node";

  static std::filesystem::path filePath() {
    return filePath(UiSession::configDirectory());
  }

  /** \brief 某个应用配置目录下的目录文件路径。 */
  static std::filesystem::path filePath(
      const std::filesystem::path& config_directory) {
    return config_directory / kFileName;
  }

  /** \brief 按注册顺序生成默认目录：非空 category 成文件夹，空 category 留在根。 */
  static NodeCatalog MakeDefault(
      const std::vector<tg::NodeTypeInfo>& types) {
    NodeCatalog catalog;
    std::unordered_set<std::string> seen_type_ids;
    for (const tg::NodeTypeInfo& kind : types) {
      // 空 type_id 或重复种类不进目录。
      if (kind.type_id.empty() ||
          !seen_type_ids.insert(kind.type_id).second) {
        continue;
      }
      CatalogItem node = CatalogItem::Node(kind.type_id);
      // 空 category 是默认组，条目直接放根，保持原来的无标题观感。
      if (kind.category.empty()) {
        catalog._items.push_back(std::move(node));
        continue;
      }
      CatalogItem* folder = catalog.FindRootFolder(kind.category);
      // 该 category 第一次出现时创建文件夹，之后追加到同一个文件夹。
      if (folder == nullptr) {
        catalog._items.push_back(CatalogItem::Folder(kind.category));
        folder = &catalog._items.back();
      }
      folder->items.push_back(std::move(node));
    }
    return catalog;
  }

  /** \brief 文件不存在时生成默认目录并保存；文件损坏时只回退内存默认目录。 */
  static NodeCatalog LoadOrCreateDefault(
      const std::vector<tg::NodeTypeInfo>& types) {
    return LoadOrCreateDefault(types, UiSession::configDirectory());
  }

  /** \brief 按指定应用配置目录读写目录文件。 */
  static NodeCatalog LoadOrCreateDefault(
      const std::vector<tg::NodeTypeInfo>& types,
      const std::filesystem::path& config_directory) {
    const std::filesystem::path path = filePath(config_directory);
    if (const std::optional<NodeCatalog> loaded = LoadFrom(path)) {
      return *loaded;
    }
    NodeCatalog catalog = MakeDefault(types);
    std::error_code error;
    const bool exists = std::filesystem::exists(path, error);
    // 文件本来就不存在才算首次启动，写默认目录；损坏文件留给用户处理。
    if (!exists) {
      if (!catalog.SaveTo(path)) {
        tg::logError("Create node catalog failed: {}", path.string());
      }
      return catalog;
    }
    TG_LOG_WARN(tg::LogCategory::IO,
                "Node catalog is unreadable, using default catalog: {}",
                path.string());
    return catalog;
  }

  static std::optional<NodeCatalog> LoadFrom(
      const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input) {
      return std::nullopt;
    }
    nlohmann::json document;
    try {
      input >> document;
    } catch (const nlohmann::json::exception&) {
      return std::nullopt;
    }
    if (!document.is_object() ||
        !document.contains(kKeySchemaVersion) ||
        !document.at(kKeySchemaVersion).is_number_integer() ||
        document.at(kKeySchemaVersion).get<int>() != kSchemaVersion ||
        !document.contains(kKeyItems) ||
        !document.at(kKeyItems).is_array()) {
      return std::nullopt;
    }
    NodeCatalog catalog;
    std::unordered_set<std::string> seen_type_ids;
    if (!LoadItems(document.at(kKeyItems), catalog._items, seen_type_ids)) {
      return std::nullopt;
    }
    return catalog;
  }

  bool Save() const { return SaveTo(filePath()); }

  bool SaveTo(const std::filesystem::path& path) const {
    const std::filesystem::path parent = path.parent_path();
    if (!parent.empty()) {
      std::error_code error;
      std::filesystem::create_directories(parent, error);
      if (error) {
        return false;
      }
    }
    nlohmann::json document;
    document[kKeySchemaVersion] = kSchemaVersion;
    document[kKeyItems] = ItemsToJson(_items);
    std::ofstream output(path, std::ios::trunc);
    if (!output) {
      return false;
    }
    output << document.dump(2);
    return static_cast<bool>(output);
  }

  int schema_version() const { return _schemaVersion; }
  const std::vector<CatalogItem>& items() const { return _items; }
  std::vector<CatalogItem>& items() { return _items; }

  const CatalogItem* ItemAt(const NodeCatalogPath& path) const {
    if (path.empty()) {
      return nullptr;
    }
    const std::vector<CatalogItem>* level = &_items;
    const CatalogItem* current = nullptr;
    for (std::size_t index : path) {
      if (index >= level->size()) {
        return nullptr;
      }
      current = &(*level)[index];
      level = &current->items;
    }
    return current;
  }

  CatalogItem* ItemAt(const NodeCatalogPath& path) {
    if (path.empty()) {
      return nullptr;
    }
    std::vector<CatalogItem>* level = &_items;
    CatalogItem* current = nullptr;
    for (std::size_t index : path) {
      if (index >= level->size()) {
        return nullptr;
      }
      current = &(*level)[index];
      level = &current->items;
    }
    return current;
  }

  bool IsFolder(const NodeCatalogPath& path) const {
    const CatalogItem* item = ItemAt(path);
    return item != nullptr && item->kind == CatalogItem::Kind::Folder;
  }

  std::optional<NodeCatalogPath> FindNodePath(
      std::string_view type_id) const {
    NodeCatalogPath path;
    if (FindNodePathIn(_items, type_id, path)) {
      return path;
    }
    return std::nullopt;
  }

  bool Contains(std::string_view type_id) const {
    return FindNodePath(type_id).has_value();
  }

  bool AddFolder(const NodeCatalogPath& parent_path, std::string name) {
    if (IsBlank(name)) {
      return false;
    }
    std::vector<CatalogItem>* parent = FolderItems(parent_path);
    if (parent == nullptr || HasSiblingFolder(*parent, name, nullptr)) {
      return false;
    }
    parent->push_back(CatalogItem::Folder(std::move(name)));
    return true;
  }

  bool RenameFolder(const NodeCatalogPath& path, std::string name) {
    if (IsBlank(name)) {
      return false;
    }
    CatalogItem* folder = ItemAt(path);
    if (folder == nullptr || folder->kind != CatalogItem::Kind::Folder) {
      return false;
    }
    std::vector<CatalogItem>* parent = FolderItems(NodeCatalogParentPath(path));
    if (parent == nullptr || HasSiblingFolder(*parent, name, &path)) {
      return false;
    }
    folder->name = std::move(name);
    return true;
  }

  bool RemoveFolder(const NodeCatalogPath& path) {
    if (!IsFolder(path)) {
      return false;
    }
    return EraseAt(path);
  }

  bool AddNode(const NodeCatalogPath& parent_path, std::string type_id) {
    if (type_id.empty()) {
      return false;
    }
    std::vector<CatalogItem>* parent = FolderItems(parent_path);
    if (parent == nullptr) {
      return false;
    }
    NodeCatalogPath adjusted_parent = parent_path;
    // 已存在的种类只移动，不复制；先摘掉再追加到目标文件夹。
    if (const std::optional<NodeCatalogPath> existing =
            FindNodePath(type_id)) {
      adjusted_parent = AdjustPathAfterRemoval(parent_path, *existing);
      if (!EraseAt(*existing)) {
        return false;
      }
    }
    parent = FolderItems(adjusted_parent);
    if (parent == nullptr) {
      return false;
    }
    parent->push_back(CatalogItem::Node(std::move(type_id)));
    return true;
  }

  bool RemoveNode(std::string_view type_id) {
    const std::optional<NodeCatalogPath> path = FindNodePath(type_id);
    if (!path.has_value()) {
      return false;
    }
    return EraseAt(*path);
  }

  bool MoveItem(const NodeCatalogPath& source_path,
                const NodeCatalogPath& new_parent_path,
                std::size_t insert_index) {
    const CatalogItem* source = ItemAt(source_path);
    if (source == nullptr || source_path.empty()) {
      return false;
    }
    // 文件夹不能拖进自己或自己的后代。
    if (source->kind == CatalogItem::Kind::Folder &&
        IsPrefix(source_path, new_parent_path)) {
      return false;
    }
    const CatalogPath source_parent = NodeCatalogParentPath(source_path);
    const std::size_t source_index = source_path.back();
    CatalogItem moved = *source;
    const NodeCatalogPath adjusted_parent =
        AdjustPathAfterRemoval(new_parent_path, source_path);
    // 同层往后移时，先删掉源项会让插入下标前移一位。
    if (adjusted_parent == source_parent && insert_index > source_index) {
      --insert_index;
    }
    if (!EraseAt(source_path)) {
      return false;
    }
    std::vector<CatalogItem>* target = FolderItems(adjusted_parent);
    if (target == nullptr) {
      // 目标路径失效时把源项放回原位，不丢数据。
      if (std::vector<CatalogItem>* original = FolderItems(source_parent)) {
        const std::size_t restore =
            (std::min)(source_index, original->size());
        original->insert(original->begin() + restore, std::move(moved));
      }
      return false;
    }
    const std::size_t clamped = (std::min)(insert_index, target->size());
    target->insert(target->begin() + clamped, std::move(moved));
    return true;
  }

 private:
  using CatalogPath = NodeCatalogPath;

  static bool IsBlank(const std::string& text) {
    return std::all_of(text.begin(), text.end(), [](unsigned char ch) {
      return std::isspace(ch) != 0;
    });
  }

  static bool IsPrefix(const CatalogPath& prefix, const CatalogPath& path) {
    if (prefix.size() > path.size()) {
      return false;
    }
    return std::equal(prefix.begin(), prefix.end(), path.begin());
  }

  static CatalogPath AdjustPathAfterRemoval(const CatalogPath& target,
                                            const CatalogPath& removed) {
    if (removed.empty() || target.size() <= removed.size() - 1u) {
      return target;
    }
    const std::size_t parent_depth = removed.size() - 1u;
    for (std::size_t depth = 0; depth < parent_depth; ++depth) {
      if (target[depth] != removed[depth]) {
        return target;
      }
    }
    CatalogPath adjusted = target;
    if (adjusted[parent_depth] > removed[parent_depth]) {
      --adjusted[parent_depth];
    }
    return adjusted;
  }

  static bool FindNodePathIn(const std::vector<CatalogItem>& items,
                             std::string_view type_id,
                             CatalogPath& path) {
    for (std::size_t index = 0; index < items.size(); ++index) {
      path.push_back(index);
      const CatalogItem& item = items[index];
      if (item.kind == CatalogItem::Kind::Node && item.type_id == type_id) {
        return true;
      }
      if (item.kind == CatalogItem::Kind::Folder &&
          FindNodePathIn(item.items, type_id, path)) {
        return true;
      }
      path.pop_back();
    }
    return false;
  }

  static bool HasSiblingFolder(const std::vector<CatalogItem>& items,
                               const std::string& name,
                               const CatalogPath* skip_path) {
    for (std::size_t index = 0; index < items.size(); ++index) {
      const CatalogItem& item = items[index];
      if (item.kind != CatalogItem::Kind::Folder || item.name != name) {
        continue;
      }
      // 重命名时跳过自己。
      if (skip_path != nullptr && !skip_path->empty() &&
          skip_path->back() == index) {
        continue;
      }
      return true;
    }
    return false;
  }

  CatalogItem* FindRootFolder(const std::string& name) {
    for (CatalogItem& item : _items) {
      if (item.kind == CatalogItem::Kind::Folder && item.name == name) {
        return &item;
      }
    }
    return nullptr;
  }

  std::vector<CatalogItem>* FolderItems(const CatalogPath& path) {
    if (path.empty()) {
      return &_items;
    }
    CatalogItem* folder = ItemAt(path);
    if (folder == nullptr || folder->kind != CatalogItem::Kind::Folder) {
      return nullptr;
    }
    return &folder->items;
  }

  bool EraseAt(const CatalogPath& path) {
    if (path.empty()) {
      return false;
    }
    std::vector<CatalogItem>* parent = FolderItems(NodeCatalogParentPath(path));
    if (parent == nullptr || path.back() >= parent->size()) {
      return false;
    }
    parent->erase(parent->begin() + static_cast<std::ptrdiff_t>(path.back()));
    return true;
  }

  static bool LoadItems(const nlohmann::json& array,
                        std::vector<CatalogItem>& out,
                        std::unordered_set<std::string>& seen_type_ids) {
    for (const nlohmann::json& entry : array) {
      if (!entry.is_object() || !entry.contains(kKeyKind) ||
          !entry.at(kKeyKind).is_string()) {
        continue;
      }
      const std::string kind = entry.at(kKeyKind).get<std::string>();
      if (kind == kKindFolder) {
        if (!entry.contains(kKeyName) || !entry.at(kKeyName).is_string()) {
          continue;
        }
        const std::string name = entry.at(kKeyName).get<std::string>();
        if (IsBlank(name)) {
          continue;
        }
        CatalogItem folder = CatalogItem::Folder(name);
        if (entry.contains(kKeyItems) && entry.at(kKeyItems).is_array()) {
          if (!LoadItems(entry.at(kKeyItems), folder.items, seen_type_ids)) {
            return false;
          }
        }
        out.push_back(std::move(folder));
        continue;
      }
      if (kind != kKindNode) {
        continue;
      }
      if (!entry.contains(kKeyTypeId) ||
          !entry.at(kKeyTypeId).is_string()) {
        continue;
      }
      const std::string type_id = entry.at(kKeyTypeId).get<std::string>();
      if (type_id.empty()) {
        continue;
      }
      // 同一 type_id 全目录唯一，重复项只保留第一次出现。
      if (!seen_type_ids.insert(type_id).second) {
        TG_LOG_WARN(tg::LogCategory::IO,
                    "Duplicate node type in node catalog ignored: {}", type_id);
        continue;
      }
      out.push_back(CatalogItem::Node(type_id));
    }
    return true;
  }

  static nlohmann::json ItemsToJson(const std::vector<CatalogItem>& items) {
    nlohmann::json array = nlohmann::json::array();
    for (const CatalogItem& item : items) {
      nlohmann::json entry = nlohmann::json::object();
      if (item.kind == CatalogItem::Kind::Folder) {
        entry[kKeyKind] = kKindFolder;
        entry[kKeyName] = item.name;
        entry[kKeyItems] = ItemsToJson(item.items);
      } else {
        entry[kKeyKind] = kKindNode;
        entry[kKeyTypeId] = item.type_id;
      }
      array.push_back(std::move(entry));
    }
    return array;
  }

  int _schemaVersion = kSchemaVersion;
  std::vector<CatalogItem> _items;
};

/** \brief 按目录顺序收集 Quick Pick 行；只保留注册表里存在的 type_id。 */
inline std::vector<CatalogPickerRow> CollectPickerRows(
    const NodeCatalog& catalog, const std::vector<tg::NodeTypeInfo>& types,
    const std::string& filter) {
  std::vector<CatalogPickerRow> rows;
  const auto find_kind = [&types](std::string_view type_id)
      -> const tg::NodeTypeInfo* {
    for (const tg::NodeTypeInfo& kind : types) {
      if (kind.type_id == type_id) {
        return &kind;
      }
    }
    return nullptr;
  };
  // 递归先收子项，空文件夹才不会被画出孤立标题；同时带上缩进和路径。
  const auto collect_tree = [&](const std::vector<CatalogItem>& items,
                                NodeCatalogPath path, int depth,
                                bool parent_matches, auto&& self,
                                std::vector<CatalogPickerRow>& output) -> void {
    for (std::size_t item_index = 0; item_index < items.size(); ++item_index) {
      const CatalogItem& item = items[item_index];
      if (item.kind == CatalogItem::Kind::Folder) {
        NodeCatalogPath child_path = path;
        child_path.push_back(item_index);
        const bool folder_matches =
            LabelMatchesFilter(item.name, filter);
        std::vector<CatalogPickerRow> child_rows;
        self(item.items, child_path, depth + 1, parent_matches || folder_matches,
             self, child_rows);
        // 空文件夹也保留标题，让选择窗口与 My Catalog 结构一致。
        if (filter.empty() || parent_matches || folder_matches ||
            !child_rows.empty()) {
          output.push_back(CatalogPickerRow{true, item.name, nullptr, false, {},
                                            depth, child_path});
          output.insert(output.end(), child_rows.begin(), child_rows.end());
        }
        continue;
      }
      const tg::NodeTypeInfo* kind = find_kind(item.type_id);
      // 失效 type_id 仍输出一行，但标记为不可选，和 My Catalog 对齐。
      if (kind == nullptr) {
        if (filter.empty() || parent_matches ||
            LabelMatchesFilter(item.type_id, filter)) {
          output.push_back(CatalogPickerRow{false,
                                            {},
                                            nullptr,
                                            true,
                                            item.type_id,
                                            depth,
                                            {}});
        }
        continue;
      }
      // 目录条目仍按 caption 匹配；category 也参与，保持原来按分类搜索的行为。
      if (parent_matches || LabelMatchesFilter(kind->caption, filter) ||
          LabelMatchesFilter(kind->category, filter) ||
          LabelMatchesFilter(kind->text.category_zh, filter)) {
        output.push_back(CatalogPickerRow{false,
                                          {},
                                          kind,
                                          false,
                                          kind->type_id,
                                          depth,
                                          {}});
      }
    }
  };
  collect_tree(catalog.items(), {}, 0, false, collect_tree, rows);
  return rows;
}

/** \brief 按注册顺序收集全量来源；空 category 的条目没有分组标题。 */
inline std::vector<CatalogAvailableRow> CollectAvailableRows(
    const std::vector<tg::NodeTypeInfo>& types, const std::string& filter) {
  std::vector<CatalogAvailableRow> rows;
  std::vector<std::string> emitted_categories;
  const auto category_matches = [&filter](const tg::NodeTypeInfo& kind) {
    return LabelMatchesFilter(kind.category, filter) ||
           LabelMatchesFilter(kind.text.category_zh, filter);
  };
  for (const tg::NodeTypeInfo& kind : types) {
    if (kind.type_id.empty()) {
      continue;
    }
    if (kind.category.empty()) {
      if (LabelMatchesFilter(kind.caption, filter)) {
        rows.push_back(CatalogAvailableRow{false, &kind});
      }
      continue;
    }
    if (std::find(emitted_categories.begin(), emitted_categories.end(),
                  kind.category) != emitted_categories.end()) {
      continue;
    }
    emitted_categories.push_back(kind.category);
    const bool all_in_category = category_matches(kind);
    std::vector<const tg::NodeTypeInfo*> group;
    for (const tg::NodeTypeInfo& candidate : types) {
      if (candidate.category != kind.category || candidate.type_id.empty()) {
        continue;
      }
      if (all_in_category || LabelMatchesFilter(candidate.caption, filter)) {
        group.push_back(&candidate);
      }
    }
    if (group.empty()) {
      continue;
    }
    rows.push_back(CatalogAvailableRow{true, &kind});
    for (const tg::NodeTypeInfo* candidate : group) {
      rows.push_back(CatalogAvailableRow{false, candidate});
    }
  }
  return rows;
}

/** \brief 目录节点条目对应的注册表描述；失效时返回空。 */
inline const tg::NodeTypeInfo* ResolveCatalogNode(
    const CatalogItem& item, const std::vector<tg::NodeTypeInfo>& types) {
  if (item.kind != CatalogItem::Kind::Node) {
    return nullptr;
  }
  for (const tg::NodeTypeInfo& kind : types) {
    if (kind.type_id == item.type_id) {
      return &kind;
    }
  }
  return nullptr;
}

/** \brief Node Catalog 两块列表的选中状态；只存在运行期。 */
struct NodeCatalogFocus {
  std::string selected_node_type;       /**< MY CATALOG 节点条目；空表示没有选节点。 */
  NodeCatalogPath selected_folder;      /**< MY CATALOG 的 Add 目标分类。 */
  std::string selected_available_type;  /**< AVAILABLE 选中的种类。 */
};

/** \brief 选中 MY CATALOG 分类；清掉节点选中，不动 AVAILABLE。 */
inline void SelectCatalogFolder(NodeCatalogFocus& focus,
                                const NodeCatalogPath& path) {
  focus.selected_node_type.clear();
  focus.selected_folder = path;
}

/** \brief 选中 MY CATALOG 节点条目；Add 目标同步为它的父分类。 */
inline void SelectCatalogNode(NodeCatalogFocus& focus, std::string type_id,
                              const NodeCatalogPath& parent) {
  focus.selected_node_type = std::move(type_id);
  focus.selected_folder = parent;
}

/** \brief 清掉 MY CATALOG 的节点和分类选中；不动 AVAILABLE。 */
inline void ClearMyCatalogSelection(NodeCatalogFocus& focus) {
  focus.selected_node_type.clear();
  focus.selected_folder.clear();
}

/** \brief 选中 AVAILABLE 行；不改 MY CATALOG 选中和 Add 目标。 */
inline void SelectAvailableRow(NodeCatalogFocus& focus, std::string type_id) {
  focus.selected_available_type = std::move(type_id);
}

/** \brief MY CATALOG 分类行是否高亮；选中节点时父分类不替它高亮。 */
inline bool CatalogFolderRowSelected(const NodeCatalogFocus& focus,
                                     const NodeCatalogPath& path) {
  return focus.selected_node_type.empty() && focus.selected_folder == path;
}

/** \brief MY CATALOG 节点行是否高亮。 */
inline bool CatalogNodeRowSelected(const NodeCatalogFocus& focus,
                                   const std::string& type_id) {
  return !focus.selected_node_type.empty() &&
         focus.selected_node_type == type_id;
}

/** \brief AVAILABLE 行是否高亮。 */
inline bool AvailableRowSelected(const NodeCatalogFocus& focus,
                                 const std::string& type_id) {
  return !focus.selected_available_type.empty() &&
         focus.selected_available_type == type_id;
}

/** \brief 当前 Add to My Catalog 的目标分类；未选中或失效时返回根。 */
inline NodeCatalogPath SelectedCatalogFolder(const NodeCatalog& catalog,
                                             const NodeCatalogFocus& focus) {
  return catalog.IsFolder(focus.selected_folder) ? focus.selected_folder
                                                 : NodeCatalogPath{};
}

/** \brief 按目录变化同步节点选中：跟随移动，删除后回退到父分类。 */
inline void SyncCatalogFocus(NodeCatalogFocus& focus,
                             const NodeCatalog& catalog) {
  if (!focus.selected_node_type.empty()) {
    const std::optional<NodeCatalogPath> node_path =
        catalog.FindNodePath(focus.selected_node_type);
    if (node_path.has_value()) {
      focus.selected_folder = NodeCatalogParentPath(*node_path);
    } else {
      focus.selected_node_type.clear();
    }
  }
  if (!catalog.IsFolder(focus.selected_folder)) {
    focus.selected_folder.clear();
  }
}
