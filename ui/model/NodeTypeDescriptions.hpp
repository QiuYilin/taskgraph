#pragma once

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include <nlohmann/json.hpp>

#include "UiSession.hpp"

#include "taskgraph/Log.hpp"

/** \brief 用户对节点类型（type_id）内置说明的覆盖文本。
 *
 *  属于用户习惯配置：所有工程共用，不进工程文件。一个 type_id 只存一段文字；
 *  空白文本等于删除覆盖，显示时回退到注册表里的内置说明。
 */
class NodeTypeDescriptions {
 public:
  static constexpr int kSchemaVersion = 1;
  static constexpr const char* kFileName = "node_type_descriptions.json";
  static constexpr const char* kKeySchemaVersion = "schema_version";
  static constexpr const char* kKeyDescriptions = "descriptions";

  static std::filesystem::path filePath() {
    return filePath(UiSession::configDirectory());
  }

  /** \brief 某个应用配置目录下的说明覆盖文件路径。 */
  static std::filesystem::path filePath(
      const std::filesystem::path& config_directory) {
    return config_directory / kFileName;
  }

  /** \brief 读用户覆盖文件；不存在或损坏时返回空表。
   *
   *  文件不存在不立即创建；文件存在但读不了时保留原文件，等用户第一次编辑再保存。
   */
  static NodeTypeDescriptions LoadOrCreate() {
    return LoadOrCreate(UiSession::configDirectory());
  }

  /** \brief 按指定应用配置目录读说明覆盖文件。 */
  static NodeTypeDescriptions LoadOrCreate(
      const std::filesystem::path& config_directory) {
    const std::filesystem::path path = filePath(config_directory);
    if (const std::optional<NodeTypeDescriptions> loaded = LoadFrom(path)) {
      return *loaded;
    }
    std::error_code error;
    // 损坏文件留给用户处理，不在这里覆盖。
    if (std::filesystem::exists(path, error)) {
      TG_LOG_WARN(tg::LogCategory::IO,
                  "Node type descriptions are unreadable, using built-in text: {}",
                  path.string());
    }
    return NodeTypeDescriptions{};
  }

  static std::optional<NodeTypeDescriptions> LoadFrom(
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
        !document.contains(kKeyDescriptions) ||
        !document.at(kKeyDescriptions).is_object()) {
      return std::nullopt;
    }
    NodeTypeDescriptions descriptions;
    for (auto entry = document.at(kKeyDescriptions).begin();
         entry != document.at(kKeyDescriptions).end(); ++entry) {
      if (entry.key().empty() || !entry.value().is_string()) {
        continue;
      }
      std::string text = entry.value().get<std::string>();
      // 空白文本没有覆盖意义，按没有记录处理。
      if (IsBlank(text)) {
        continue;
      }
      descriptions._descriptions.emplace(entry.key(), std::move(text));
    }
    return descriptions;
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
    nlohmann::json descriptions = nlohmann::json::object();
    for (const auto& entry : _descriptions) {
      descriptions[entry.first] = entry.second;
    }
    document[kKeyDescriptions] = std::move(descriptions);
    std::ofstream output(path, std::ios::trunc);
    if (!output) {
      return false;
    }
    output << document.dump(2);
    return static_cast<bool>(output);
  }

  /** \brief 查某个 type_id 的覆盖文本；没有时返回空。
   *
   *  返回的指针在容器修改前有效；调用方只读。
   */
  const std::string* Find(std::string_view type_id) const {
    const auto found = _descriptions.find(std::string(type_id));
    return found == _descriptions.end() ? nullptr : &found->second;
  }

  /** \brief 有覆盖用覆盖，否则返回传入的内置说明。 */
  std::string_view Resolve(std::string_view type_id,
                           std::string_view builtin) const {
    const std::string* custom = Find(type_id);
    if (custom != nullptr && !custom->empty()) {
      return *custom;
    }
    return builtin;
  }

  /** \brief 写覆盖；空白文本删除覆盖，空 type_id 忽略。 */
  void Set(std::string type_id, std::string text) {
    if (type_id.empty()) {
      return;
    }
    if (IsBlank(text)) {
      _descriptions.erase(type_id);
      return;
    }
    _descriptions[std::move(type_id)] = std::move(text);
  }

  bool Remove(std::string_view type_id) {
    return _descriptions.erase(std::string(type_id)) != 0;
  }

  const std::map<std::string, std::string>& items() const {
    return _descriptions;
  }

  int schema_version() const { return _schemaVersion; }

 private:
  static bool IsBlank(const std::string& text) {
    return std::all_of(text.begin(), text.end(), [](unsigned char ch) {
      return std::isspace(ch) != 0;
    });
  }

  int _schemaVersion = kSchemaVersion;
  std::map<std::string, std::string> _descriptions;
};
