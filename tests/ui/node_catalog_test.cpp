// ui 测试：Node Catalog 模型。
// 默认生成、读写往返、失效 type_id、重复条目、目录操作、拖动排序、筛选和焦点规则。

#include "NodeCatalog.hpp"
#include "UiSession.hpp"
#include "WorkbenchParts.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

class TempCatalogDirectory {
 public:
  TempCatalogDirectory() {
    static int next_id = 0;
    _path = std::filesystem::temp_directory_path() /
            ("taskgraph_node_catalog_test_" + std::to_string(++next_id));
    std::filesystem::remove_all(_path);
    std::filesystem::create_directories(_path);
    UiSession::setConfigDirectoryOverride(_path);
  }

  ~TempCatalogDirectory() {
    UiSession::clearConfigDirectoryOverride();
    std::filesystem::remove_all(_path);
  }

  const std::filesystem::path& path() const { return _path; }

 private:
  std::filesystem::path _path;
};

tg::NodeTypeInfo MakeType(std::string type_id, std::string caption,
                          std::string category,
                          std::string category_zh = {}) {
  tg::NodeTypeInfo kind;
  kind.type_id = std::move(type_id);
  kind.caption = std::move(caption);
  kind.category = std::move(category);
  kind.text.category_zh = std::move(category_zh);
  return kind;
}

void ExpectSameItems(const std::vector<CatalogItem>& left,
                     const std::vector<CatalogItem>& right) {
  ASSERT_EQ(left.size(), right.size());
  for (std::size_t index = 0; index < left.size(); ++index) {
    EXPECT_EQ(left[index].kind, right[index].kind);
    EXPECT_EQ(left[index].name, right[index].name);
    EXPECT_EQ(left[index].type_id, right[index].type_id);
    ExpectSameItems(left[index].items, right[index].items);
  }
}

std::size_t CountSelectableRows(const std::vector<CatalogPickerRow>& rows) {
  std::size_t count = 0;
  for (const CatalogPickerRow& row : rows) {
    if (!row.header && !row.missing && row.kind != nullptr) {
      ++count;
    }
  }
  return count;
}

}  // namespace

TEST(NodeCatalog, DefaultGenerationKeepsCategoryOrderAndRootEntries) {
  const std::vector<tg::NodeTypeInfo> types = {
      MakeType("IntNode", "Int", "Math"),
      MakeType("GlobalNode", "Global", ""),
      MakeType("AddNode", "Add", "Math"),
      MakeType("LabelNode", "Label", "Text")};

  const NodeCatalog catalog = NodeCatalog::MakeDefault(types);
  EXPECT_EQ(catalog.schema_version(), NodeCatalog::kSchemaVersion);
  ASSERT_EQ(catalog.items().size(), std::size_t{3});
  EXPECT_EQ(catalog.items()[0].kind, CatalogItem::Kind::Folder);
  EXPECT_EQ(catalog.items()[0].name, "Math");
  ASSERT_EQ(catalog.items()[0].items.size(), std::size_t{2});
  EXPECT_EQ(catalog.items()[0].items[0].type_id, "IntNode");
  EXPECT_EQ(catalog.items()[0].items[1].type_id, "AddNode");
  EXPECT_EQ(catalog.items()[1].kind, CatalogItem::Kind::Node);
  EXPECT_EQ(catalog.items()[1].type_id, "GlobalNode");
  EXPECT_EQ(catalog.items()[2].kind, CatalogItem::Kind::Folder);
  EXPECT_EQ(catalog.items()[2].name, "Text");
  ASSERT_EQ(catalog.items()[2].items.size(), std::size_t{1});
  EXPECT_EQ(catalog.items()[2].items[0].type_id, "LabelNode");
}

TEST(NodeCatalog, DefaultFileStoresTypeIdsOnly) {
  TempCatalogDirectory directory;
  const std::vector<tg::NodeTypeInfo> types = {MakeType("IntNode", "Int", "Math")};
  const NodeCatalog catalog = NodeCatalog::MakeDefault(types);
  const std::filesystem::path path = directory.path() / "catalog.json";
  ASSERT_TRUE(catalog.SaveTo(path));

  std::ifstream input(path);
  nlohmann::json document;
  input >> document;
  EXPECT_EQ(document.at("schema_version").get<int>(), 1);
  const nlohmann::json& folder = document.at("items").at(0);
  EXPECT_EQ(folder.at("kind").get<std::string>(), "folder");
  EXPECT_EQ(folder.at("name").get<std::string>(), "Math");
  EXPECT_FALSE(folder.at("items").at(0).contains("caption"));
  EXPECT_EQ(folder.at("items").at(0).at("type_id").get<std::string>(),
            "IntNode");
}

TEST(NodeCatalog, SaveAndLoadRoundTrip) {
  TempCatalogDirectory directory;
  const std::vector<tg::NodeTypeInfo> types = {
      MakeType("IntNode", "Int", "Math"),
      MakeType("GlobalNode", "Global", ""),
      MakeType("LabelNode", "Label", "Text")};
  const NodeCatalog catalog = NodeCatalog::MakeDefault(types);
  const std::filesystem::path path = directory.path() / "catalog.json";
  ASSERT_TRUE(catalog.SaveTo(path));

  const std::optional<NodeCatalog> loaded = NodeCatalog::LoadFrom(path);
  ASSERT_TRUE(loaded.has_value());
  ExpectSameItems(catalog.items(), loaded->items());
}

TEST(NodeCatalog, MissingFileCreatesDefaultCatalog) {
  TempCatalogDirectory directory;
  const std::vector<tg::NodeTypeInfo> types = {MakeType("IntNode", "Int", "Math")};
  const NodeCatalog catalog = NodeCatalog::LoadOrCreateDefault(types);

  EXPECT_TRUE(std::filesystem::exists(NodeCatalog::filePath()));
  const std::optional<NodeCatalog> loaded =
      NodeCatalog::LoadFrom(NodeCatalog::filePath());
  ASSERT_TRUE(loaded.has_value());
  ExpectSameItems(catalog.items(), loaded->items());
  EXPECT_TRUE(catalog.Contains("IntNode"));
}

TEST(NodeCatalog, ExplicitConfigDirectoryIsIsolated) {
  const std::filesystem::path root =
      std::filesystem::temp_directory_path() / "taskgraph_catalog_isolation";
  const std::filesystem::path first_dir = root / "app-a";
  const std::filesystem::path second_dir = root / "app-b";
  std::filesystem::remove_all(root);
  std::filesystem::create_directories(first_dir);
  std::filesystem::create_directories(second_dir);

  const std::vector<tg::NodeTypeInfo> types = {MakeType("IntNode", "Int", "Math")};
  NodeCatalog first = NodeCatalog::LoadOrCreateDefault(types, first_dir);
  EXPECT_TRUE(std::filesystem::exists(NodeCatalog::filePath(first_dir)));
  EXPECT_FALSE(std::filesystem::exists(NodeCatalog::filePath(second_dir)));

  first.items().push_back(CatalogItem::Node("CustomNode"));
  ASSERT_TRUE(first.SaveTo(NodeCatalog::filePath(first_dir)));

  const NodeCatalog second =
      NodeCatalog::LoadOrCreateDefault(types, second_dir);
  EXPECT_TRUE(second.Contains("IntNode"));
  EXPECT_FALSE(second.Contains("CustomNode"));
  std::filesystem::remove_all(root);
}

TEST(NodeCatalog, ExistingFileIsLoadedWithoutRegeneration) {
  TempCatalogDirectory directory;
  NodeCatalog custom;
  custom.items().push_back(CatalogItem::Node("CustomNode"));
  ASSERT_TRUE(custom.SaveTo(NodeCatalog::filePath()));

  const std::vector<tg::NodeTypeInfo> types = {MakeType("IntNode", "Int", "Math")};
  const NodeCatalog loaded = NodeCatalog::LoadOrCreateDefault(types);
  EXPECT_TRUE(loaded.Contains("CustomNode"));
  EXPECT_FALSE(loaded.Contains("IntNode"));
}

TEST(NodeCatalog, InvalidTypeIdIsPreservedButDisabled) {
  const std::vector<tg::NodeTypeInfo> registered = {
      MakeType("IntNode", "Int", "Math")};
  NodeCatalog catalog = NodeCatalog::MakeDefault(registered);
  ASSERT_TRUE(catalog.AddNode({}, "MissingNode"));
  ASSERT_TRUE(catalog.Contains("MissingNode"));

  const std::vector<CatalogPickerRow> rows =
      CollectPickerRows(catalog, registered, "");
  EXPECT_EQ(CountSelectableRows(rows), std::size_t{1})
      << "失效条目不应成为可选项";
  bool saw_missing = false;
  for (const CatalogPickerRow& row : rows) {
    if (row.missing && row.type_id == "MissingNode" &&
        row.kind == nullptr) {
      saw_missing = true;
    }
  }
  EXPECT_TRUE(saw_missing) << "失效条目要和 My Catalog 一样显示为置灰行";

  const std::vector<CatalogPickerRow> filtered =
      CollectPickerRows(catalog, registered, "missingnode");
  ASSERT_EQ(filtered.size(), std::size_t{1});
  EXPECT_TRUE(filtered[0].missing);
  EXPECT_EQ(filtered[0].type_id, "MissingNode");

  std::vector<tg::NodeTypeInfo> with_missing = registered;
  with_missing.push_back(MakeType("MissingNode", "Missing", "Math"));
  const std::vector<CatalogPickerRow> restored =
      CollectPickerRows(catalog, with_missing, "");
  EXPECT_EQ(CountSelectableRows(restored), std::size_t{2})
      << "重新注册后应恢复可选";
  bool restored_missing = false;
  for (const CatalogPickerRow& row : restored) {
    if (row.kind != nullptr &&
        row.kind->type_id == "MissingNode" && !row.missing) {
      restored_missing = true;
    }
  }
  EXPECT_TRUE(restored_missing);
}

TEST(NodeCatalog, EmptyFolderAppearsInPickerHeader) {
  const std::vector<tg::NodeTypeInfo> types = {
      MakeType("IntNode", "Int", "Math")};
  NodeCatalog catalog = NodeCatalog::MakeDefault(types);
  ASSERT_TRUE(catalog.AddFolder({}, "Empty"));

  const std::vector<CatalogPickerRow> rows =
      CollectPickerRows(catalog, types, "");
  EXPECT_EQ(CountSelectableRows(rows), std::size_t{1});
  bool saw_empty_header = false;
  for (const CatalogPickerRow& row : rows) {
    if (row.header && row.folder_name == "Empty") {
      saw_empty_header = true;
    }
  }
  EXPECT_TRUE(saw_empty_header)
      << "空文件夹也要在选择窗口里显示标题";

  const std::vector<CatalogPickerRow> filtered =
      CollectPickerRows(catalog, types, "empty");
  ASSERT_EQ(filtered.size(), std::size_t{1});
  EXPECT_TRUE(filtered[0].header);
  EXPECT_EQ(filtered[0].folder_name, "Empty");

  EXPECT_TRUE(CollectPickerRows(catalog, types, "zzz").empty());
}

TEST(NodeCatalog, PickerRowsCarryDepthAndFolderPath) {
  const std::vector<tg::NodeTypeInfo> types = {
      MakeType("IntNode", "Int", "Math")};
  NodeCatalog catalog;
  ASSERT_TRUE(catalog.AddFolder({}, "Math"));
  ASSERT_TRUE(catalog.AddFolder({0}, "Inner"));
  ASSERT_TRUE(catalog.AddNode({0, 0}, "IntNode"));

  const std::vector<CatalogPickerRow> rows =
      CollectPickerRows(catalog, types, "");
  ASSERT_EQ(rows.size(), std::size_t{3});
  EXPECT_TRUE(rows[0].header);
  EXPECT_EQ(rows[0].folder_name, "Math");
  EXPECT_EQ(rows[0].depth, 0);
  EXPECT_EQ(rows[0].folder_path, (NodeCatalogPath{0}));

  EXPECT_TRUE(rows[1].header);
  EXPECT_EQ(rows[1].folder_name, "Inner");
  EXPECT_EQ(rows[1].depth, 1);
  EXPECT_EQ(rows[1].folder_path, (NodeCatalogPath{0, 0}));

  EXPECT_FALSE(rows[2].header);
  ASSERT_NE(rows[2].kind, nullptr);
  EXPECT_EQ(rows[2].kind->type_id, "IntNode");
  EXPECT_EQ(rows[2].depth, 2);
}

TEST(NodeCatalog, DuplicateTypeIdKeepsFirstOccurrence) {
  TempCatalogDirectory directory;
  const std::filesystem::path path = directory.path() / "duplicate.json";
  std::ofstream output(path);
  output << R"({
    "schema_version": 1,
    "items": [
      {"kind": "node", "type_id": "IntNode"},
      {"kind": "node", "type_id": "IntNode"}
    ]
  })";
  output.close();

  const std::optional<NodeCatalog> loaded = NodeCatalog::LoadFrom(path);
  ASSERT_TRUE(loaded.has_value());
  ASSERT_EQ(loaded->items().size(), std::size_t{1});
  EXPECT_EQ(loaded->items()[0].type_id, "IntNode");
}

TEST(NodeCatalog, AddNodeMovesExistingEntry) {
  NodeCatalog catalog;
  ASSERT_TRUE(catalog.AddFolder({}, "Math"));
  ASSERT_TRUE(catalog.AddFolder({0}, "Sub"));
  ASSERT_TRUE(catalog.AddNode({0}, "IntNode"));

  ASSERT_TRUE(catalog.AddNode({0, 0}, "IntNode"));
  const std::optional<NodeCatalogPath> moved = catalog.FindNodePath("IntNode");
  ASSERT_TRUE(moved.has_value());
  EXPECT_EQ(*moved, (NodeCatalogPath{0, 0, 0}));
  ASSERT_EQ(catalog.items()[0].items.size(), std::size_t{1})
      << "原位置不应再留一份副本";
  ASSERT_EQ(catalog.items()[0].items[0].items.size(), std::size_t{1});
  EXPECT_EQ(catalog.items()[0].items[0].items[0].type_id, "IntNode");
}

TEST(NodeCatalog, FolderOperationsRejectEmptyAndDuplicateNames) {
  NodeCatalog catalog;
  ASSERT_TRUE(catalog.AddFolder({}, "Math"));
  EXPECT_FALSE(catalog.AddFolder({}, "Math"));
  EXPECT_FALSE(catalog.AddFolder({}, "   "));

  ASSERT_TRUE(catalog.AddFolder({}, "Text"));
  EXPECT_FALSE(catalog.RenameFolder({0}, "Text"));
  EXPECT_FALSE(catalog.RenameFolder({0}, ""));
  ASSERT_TRUE(catalog.RenameFolder({0}, "Numbers"));
  ASSERT_EQ(catalog.items()[0].name, "Numbers");

  ASSERT_TRUE(catalog.RemoveFolder({0}));
  ASSERT_EQ(catalog.items().size(), std::size_t{1});
  EXPECT_EQ(catalog.items()[0].name, "Text");
}

TEST(NodeCatalog, MoveItemReordersAndMovesBetweenFolders) {
  NodeCatalog catalog;
  ASSERT_TRUE(catalog.AddFolder({}, "A"));
  ASSERT_TRUE(catalog.AddFolder({}, "B"));
  ASSERT_TRUE(catalog.AddFolder({0}, "Sub"));
  ASSERT_TRUE(catalog.AddNode({0}, "XNode"));
  ASSERT_TRUE(catalog.AddNode({0}, "YNode"));

  ASSERT_TRUE(catalog.MoveItem({0, 2}, {0}, 0));
  const std::optional<NodeCatalogPath> y_path = catalog.FindNodePath("YNode");
  ASSERT_TRUE(y_path.has_value());
  EXPECT_EQ(*y_path, (NodeCatalogPath{0, 0}));

  ASSERT_TRUE(catalog.MoveItem({0, 2}, {1}, 0));
  const std::optional<NodeCatalogPath> x_path = catalog.FindNodePath("XNode");
  ASSERT_TRUE(x_path.has_value());
  EXPECT_EQ(*x_path, (NodeCatalogPath{1, 0}));

  EXPECT_FALSE(catalog.MoveItem({0}, {0, 0}, 0))
      << "文件夹不能拖进自己的后代";
  ASSERT_TRUE(catalog.MoveItem({1}, {}, 0));
  ASSERT_EQ(catalog.items()[0].name, "B");
}

TEST(NodeCatalogFocus, FolderSelectionHighlightsOnlyFolder) {
  NodeCatalog catalog;
  ASSERT_TRUE(catalog.AddFolder({}, "Math"));
  ASSERT_TRUE(catalog.AddFolder({}, "Other"));
  NodeCatalogFocus focus;

  SelectCatalogFolder(focus, {0});

  EXPECT_TRUE(CatalogFolderRowSelected(focus, {0}));
  EXPECT_FALSE(CatalogFolderRowSelected(focus, {1}));
  EXPECT_FALSE(CatalogNodeRowSelected(focus, "IntNode"));
  EXPECT_EQ(SelectedCatalogFolder(catalog, focus), (NodeCatalogPath{0}));
}

TEST(NodeCatalogFocus, NodeSelectionHighlightsOnlyNode) {
  NodeCatalog catalog;
  ASSERT_TRUE(catalog.AddFolder({}, "Math"));
  ASSERT_TRUE(catalog.AddNode({0}, "IntNode"));
  NodeCatalogFocus focus;

  SelectCatalogFolder(focus, {0});
  SelectCatalogNode(focus, "IntNode", {0});

  EXPECT_TRUE(CatalogNodeRowSelected(focus, "IntNode"));
  EXPECT_FALSE(CatalogNodeRowSelected(focus, "OtherNode"));
  EXPECT_FALSE(CatalogFolderRowSelected(focus, {0}))
      << "选中节点时父分类不再替它高亮";
  EXPECT_EQ(SelectedCatalogFolder(catalog, focus), (NodeCatalogPath{0}));
}

TEST(NodeCatalogFocus, SelectingFolderClearsNodeSelection) {
  NodeCatalog catalog;
  ASSERT_TRUE(catalog.AddFolder({}, "Math"));
  ASSERT_TRUE(catalog.AddFolder({}, "Other"));
  NodeCatalogFocus focus;

  SelectCatalogNode(focus, "IntNode", {0});
  SelectCatalogFolder(focus, {1});

  EXPECT_FALSE(CatalogNodeRowSelected(focus, "IntNode"));
  EXPECT_TRUE(CatalogFolderRowSelected(focus, {1}));
}

TEST(NodeCatalogFocus, SelectingNodeClearsFolderHighlight) {
  NodeCatalog catalog;
  ASSERT_TRUE(catalog.AddFolder({}, "Math"));
  NodeCatalogFocus focus;

  SelectCatalogFolder(focus, {0});
  SelectCatalogNode(focus, "IntNode", {0});

  EXPECT_FALSE(CatalogFolderRowSelected(focus, {0}));
  EXPECT_TRUE(CatalogNodeRowSelected(focus, "IntNode"));
}

TEST(NodeCatalogFocus, AvailableSelectionIsIndependent) {
  NodeCatalog catalog;
  ASSERT_TRUE(catalog.AddFolder({}, "Math"));
  NodeCatalogFocus focus;

  SelectCatalogFolder(focus, {0});
  SelectAvailableRow(focus, "OtherNode");

  EXPECT_TRUE(AvailableRowSelected(focus, "OtherNode"));
  EXPECT_FALSE(AvailableRowSelected(focus, "IntNode"));
  EXPECT_TRUE(CatalogFolderRowSelected(focus, {0}));
  EXPECT_EQ(SelectedCatalogFolder(catalog, focus), (NodeCatalogPath{0}));
}

TEST(NodeCatalogFocus, ClearMyCatalogSelectionKeepsAvailable) {
  NodeCatalog catalog;
  ASSERT_TRUE(catalog.AddFolder({}, "Math"));
  NodeCatalogFocus focus;

  SelectCatalogNode(focus, "IntNode", {0});
  SelectAvailableRow(focus, "IntNode");
  ClearMyCatalogSelection(focus);

  EXPECT_FALSE(CatalogNodeRowSelected(focus, "IntNode"));
  EXPECT_FALSE(CatalogFolderRowSelected(focus, {0}));
  EXPECT_TRUE(AvailableRowSelected(focus, "IntNode"));
  EXPECT_EQ(SelectedCatalogFolder(catalog, focus), (NodeCatalogPath{}));
}

TEST(NodeCatalogFocus, RootLevelNodeTargetsRoot) {
  NodeCatalog catalog;
  ASSERT_TRUE(catalog.AddNode({}, "GlobalNode"));
  NodeCatalogFocus focus;

  SelectCatalogNode(focus, "GlobalNode", {});

  EXPECT_TRUE(CatalogNodeRowSelected(focus, "GlobalNode"));
  EXPECT_EQ(SelectedCatalogFolder(catalog, focus), (NodeCatalogPath{}));
}

TEST(NodeCatalogFocus, MissingKindNodeSelectionStillTargetsParent) {
  NodeCatalog catalog;
  ASSERT_TRUE(catalog.AddFolder({}, "Math"));
  ASSERT_TRUE(catalog.AddNode({0}, "MissingNode"));
  NodeCatalogFocus focus;

  SelectCatalogNode(focus, "MissingNode", {0});

  EXPECT_TRUE(CatalogNodeRowSelected(focus, "MissingNode"));
  EXPECT_EQ(SelectedCatalogFolder(catalog, focus), (NodeCatalogPath{0}));
}

TEST(NodeCatalogFocus, SyncFollowsMovedNode) {
  NodeCatalog catalog;
  ASSERT_TRUE(catalog.AddFolder({}, "A"));
  ASSERT_TRUE(catalog.AddFolder({}, "B"));
  ASSERT_TRUE(catalog.AddNode({0}, "IntNode"));
  NodeCatalogFocus focus;

  SelectCatalogNode(focus, "IntNode", {0});
  ASSERT_TRUE(catalog.MoveItem({0, 0}, {1}, 0));
  SyncCatalogFocus(focus, catalog);

  EXPECT_TRUE(CatalogNodeRowSelected(focus, "IntNode"));
  EXPECT_EQ(SelectedCatalogFolder(catalog, focus), (NodeCatalogPath{1}));
}

TEST(NodeCatalogFocus, SyncKeepsParentWhenNodeRemoved) {
  NodeCatalog catalog;
  ASSERT_TRUE(catalog.AddFolder({}, "Math"));
  ASSERT_TRUE(catalog.AddNode({0}, "IntNode"));
  NodeCatalogFocus focus;

  SelectCatalogNode(focus, "IntNode", {0});
  ASSERT_TRUE(catalog.RemoveNode("IntNode"));
  SyncCatalogFocus(focus, catalog);

  EXPECT_FALSE(CatalogNodeRowSelected(focus, "IntNode"));
  EXPECT_TRUE(CatalogFolderRowSelected(focus, {0}));
  EXPECT_EQ(SelectedCatalogFolder(catalog, focus), (NodeCatalogPath{0}));
}

TEST(NodeCatalogFocus, SyncClearsRemovedFolder) {
  NodeCatalog catalog;
  ASSERT_TRUE(catalog.AddFolder({}, "Math"));
  NodeCatalogFocus focus;

  SelectCatalogFolder(focus, {0});
  ASSERT_TRUE(catalog.RemoveFolder({0}));
  SyncCatalogFocus(focus, catalog);

  EXPECT_FALSE(CatalogFolderRowSelected(focus, {0}));
  EXPECT_EQ(SelectedCatalogFolder(catalog, focus), (NodeCatalogPath{}));
}

TEST(NodeCatalogFocus, CatalogNodeRowSelectedRejectsEmptySelection) {
  NodeCatalogFocus focus;

  EXPECT_FALSE(CatalogNodeRowSelected(focus, "IntNode"));
  EXPECT_FALSE(AvailableRowSelected(focus, "IntNode"));
  EXPECT_FALSE(CatalogFolderRowSelected(focus, {0}));
}

TEST(NodeCatalog, PickerFilterMatchesCaptionAndFolderName) {
  const std::vector<tg::NodeTypeInfo> types = {
      MakeType("IntNode", "Int", "Math", "数学"),
      MakeType("AddNode", "Add", "Math", "数学"),
      MakeType("LabelNode", "Label", "Text", "文本"),
      MakeType("GlobalNode", "Global", "")};
  const NodeCatalog catalog = NodeCatalog::MakeDefault(types);

  EXPECT_EQ(CountSelectableRows(CollectPickerRows(catalog, types, "")),
            std::size_t{4});
  const std::vector<CatalogPickerRow> by_folder =
      CollectPickerRows(catalog, types, "math");
  EXPECT_EQ(CountSelectableRows(by_folder), std::size_t{2})
      << "文件夹名命中时显示该文件夹全部条目";
  EXPECT_EQ(by_folder.front().folder_name, "Math");

  const std::vector<CatalogPickerRow> by_caption =
      CollectPickerRows(catalog, types, "INT");
  ASSERT_EQ(CountSelectableRows(by_caption), std::size_t{1});
  EXPECT_EQ(by_caption[1].kind->type_id, "IntNode");

  EXPECT_EQ(CountSelectableRows(CollectPickerRows(catalog, types, "数学")),
            std::size_t{2})
      << "中文分类名仍参与过滤";
  EXPECT_TRUE(CollectPickerRows(catalog, types, "missing").empty());
}

TEST(NodeCatalog, AvailableFilterMatchesCaptionAndCategory) {
  const std::vector<tg::NodeTypeInfo> types = {
      MakeType("IntNode", "Int", "Math", "数学"),
      MakeType("AddNode", "Add", "Math", "数学"),
      MakeType("LabelNode", "Label", "Text", "文本"),
      MakeType("GlobalNode", "Global", "")};

  const std::vector<CatalogAvailableRow> all =
      CollectAvailableRows(types, "");
  ASSERT_EQ(all.size(), std::size_t{6});
  EXPECT_TRUE(all[0].header);
  EXPECT_EQ(all[0].kind->category, "Math");

  const std::vector<CatalogAvailableRow> by_category =
      CollectAvailableRows(types, "文本");
  ASSERT_EQ(by_category.size(), std::size_t{2});
  EXPECT_TRUE(by_category[0].header);
  EXPECT_EQ(by_category[1].kind->type_id, "LabelNode");

  const std::vector<CatalogAvailableRow> by_caption =
      CollectAvailableRows(types, "add");
  ASSERT_EQ(by_caption.size(), std::size_t{2});
  EXPECT_TRUE(by_caption[0].header);
  EXPECT_EQ(by_caption[1].kind->type_id, "AddNode");

  EXPECT_TRUE(CollectAvailableRows(types, "missing").empty());
}

TEST(NodeCatalog, ImGuiActivityBarAppendsCatalogItem) {
  WorkbenchParts parts;
  InstallDefaultActivityBar(parts);
  ASSERT_EQ(parts.activity_bar_items.size(), std::size_t{2});

  AppendNodeCatalogActivityItem(parts);
  ASSERT_EQ(parts.activity_bar_items.size(), std::size_t{3});
  EXPECT_EQ(parts.activity_bar_items[2].id, kNodeCatalogActivityId);
  EXPECT_EQ(parts.activity_bar_items[2].command, kShowNodeCatalogCommand);
  EXPECT_EQ(parts.activity_bar_items[2].icon, ActivityIcon::Catalog);
}
