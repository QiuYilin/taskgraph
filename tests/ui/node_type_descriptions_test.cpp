// ui 测试：用户覆盖节点类型说明的模型。
// 读写往返、空文本删除覆盖、未注册条目保留、损坏文件回退和 effective 解析。

#include "NodeTypeDescriptions.hpp"
#include "UiSession.hpp"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <string>

namespace {

class TempDescriptionDirectory {
 public:
  TempDescriptionDirectory() {
    static int next_id = 0;
    _path = std::filesystem::temp_directory_path() /
            ("taskgraph_node_type_descriptions_test_" +
             std::to_string(++next_id));
    std::filesystem::remove_all(_path);
    std::filesystem::create_directories(_path);
    UiSession::setConfigDirectoryOverride(_path);
  }

  ~TempDescriptionDirectory() {
    UiSession::clearConfigDirectoryOverride();
    std::filesystem::remove_all(_path);
  }

  const std::filesystem::path& path() const { return _path; }

 private:
  std::filesystem::path _path;
};

void WriteFile(const std::filesystem::path& path, const std::string& text) {
  std::ofstream output(path, std::ios::trunc);
  output << text;
}

}  // namespace

TEST(NodeTypeDescriptions, RoundtripAndBlankRemoves) {
  TempDescriptionDirectory temp;
  NodeTypeDescriptions descriptions;
  descriptions.Set("Int", "integer source");
  descriptions.Set("Add", "two inputs");
  descriptions.Set("Ghost", "unregistered but kept");

  ASSERT_TRUE(descriptions.Save());
  ASSERT_TRUE(std::filesystem::exists(NodeTypeDescriptions::filePath()));

  const NodeTypeDescriptions loaded = NodeTypeDescriptions::LoadOrCreate();
  EXPECT_EQ(loaded.Find("Int") != nullptr ? *loaded.Find("Int") : "",
            "integer source");
  EXPECT_EQ(loaded.Find("Ghost") != nullptr ? *loaded.Find("Ghost") : "",
            "unregistered but kept");
  EXPECT_EQ(loaded.schema_version(), NodeTypeDescriptions::kSchemaVersion);

  // 空白文本等于删除覆盖。
  descriptions.Set("Int", "   ");
  EXPECT_EQ(descriptions.Find("Int"), nullptr);
  descriptions.Set("Add", "");
  EXPECT_EQ(descriptions.Find("Add"), nullptr);
}

TEST(NodeTypeDescriptions, MissingFileDoesNotCreateIt) {
  TempDescriptionDirectory temp;
  const NodeTypeDescriptions loaded = NodeTypeDescriptions::LoadOrCreate();
  EXPECT_TRUE(loaded.items().empty());
  EXPECT_FALSE(std::filesystem::exists(NodeTypeDescriptions::filePath()));
}

TEST(NodeTypeDescriptions, ResolveFallsBackToBuiltin) {
  TempDescriptionDirectory temp;
  NodeTypeDescriptions descriptions;
  EXPECT_EQ(descriptions.Resolve("Int", "built-in"), "built-in");
  descriptions.Set("Int", "custom");
  EXPECT_EQ(descriptions.Resolve("Int", "built-in"), "custom");
  descriptions.Set("Int", "  ");
  EXPECT_EQ(descriptions.Resolve("Int", "built-in"), "built-in");
}

TEST(NodeTypeDescriptions, CorruptOrWrongSchemaFallsBack) {
  TempDescriptionDirectory temp;
  WriteFile(NodeTypeDescriptions::filePath(), "{ not json");
  EXPECT_TRUE(NodeTypeDescriptions::LoadOrCreate().items().empty());

  nlohmann::json wrong_schema;
  wrong_schema["schema_version"] = NodeTypeDescriptions::kSchemaVersion + 1;
  wrong_schema["descriptions"] = nlohmann::json::object();
  WriteFile(NodeTypeDescriptions::filePath(), wrong_schema.dump());
  EXPECT_TRUE(NodeTypeDescriptions::LoadOrCreate().items().empty());
}

TEST(NodeTypeDescriptions, SkipsInvalidEntries) {
  TempDescriptionDirectory temp;
  nlohmann::json document;
  document["schema_version"] = NodeTypeDescriptions::kSchemaVersion;
  document["descriptions"] = {
      {"Valid", "kept"},
      {"Blank", "   "},
      {"Number", 42},
      {"", "empty key"},
  };
  WriteFile(NodeTypeDescriptions::filePath(), document.dump());

  const NodeTypeDescriptions loaded = NodeTypeDescriptions::LoadOrCreate();
  ASSERT_EQ(loaded.items().size(), std::size_t{1});
  EXPECT_EQ(loaded.Find("Valid") != nullptr ? *loaded.Find("Valid") : "",
            "kept");
}

TEST(NodeTypeDescriptions, ExplicitConfigDirectoryIsIsolated) {
  const std::filesystem::path root =
      std::filesystem::temp_directory_path() /
      "taskgraph_node_type_descriptions_isolation";
  const std::filesystem::path first_dir = root / "app-a";
  const std::filesystem::path second_dir = root / "app-b";
  std::filesystem::remove_all(root);
  std::filesystem::create_directories(first_dir);
  std::filesystem::create_directories(second_dir);

  NodeTypeDescriptions first;
  first.Set("Int", "first app");
  ASSERT_TRUE(first.SaveTo(NodeTypeDescriptions::filePath(first_dir)));
  const NodeTypeDescriptions second =
      NodeTypeDescriptions::LoadOrCreate(second_dir);
  EXPECT_EQ(second.Find("Int"), nullptr);
  EXPECT_TRUE(
      std::filesystem::exists(NodeTypeDescriptions::filePath(first_dir)));
  EXPECT_FALSE(
      std::filesystem::exists(NodeTypeDescriptions::filePath(second_dir)));
  std::filesystem::remove_all(root);
}
