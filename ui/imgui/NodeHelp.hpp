#pragma once

#include "I18n.hpp"
#include "NodeTypeDescriptions.hpp"

#include <string>
#include <string_view>
#include <vector>

#include "taskgraph/Controller.hpp"

// 按当前语言挑选节点种类的分类名与说明；注册表本身只存原文。
namespace tg::ui {

inline const tg::NodeTypeInfo* FindNodeType(const tg::Controller& controller,
                                            std::string_view type_id) {
  for (const tg::NodeTypeInfo& info : controller.nodeTypes()) {
    if (info.type_id == type_id) {
      return &info;
    }
  }
  return nullptr;
}

inline std::string_view NodeCategoryLabel(const tg::NodeTypeInfo& kind) {
  if (CurrentLanguage() == Language::Chinese && !kind.text.category_zh.empty()) {
    return kind.text.category_zh;
  }
  return kind.category;
}

// 默认目录的分类名就是注册表 category；显示时沿用原来的分类本地化。
inline std::string NodeCatalogFolderLabel(
    std::string_view folder_name, const std::vector<tg::NodeTypeInfo>& types) {
  for (const tg::NodeTypeInfo& kind : types) {
    if (kind.category == folder_name) {
      return std::string(NodeCategoryLabel(kind));
    }
  }
  return std::string(folder_name);
}

// Chinese 优先中文说明，空则英文；English 反过来。都空时返回空。
inline std::string_view NodeDescriptionText(const tg::NodeTypeInfo& kind) {
  if (CurrentLanguage() == Language::Chinese) {
    if (!kind.text.description_zh.empty()) {
      return kind.text.description_zh;
    }
    return kind.text.description_en;
  }
  if (!kind.text.description_en.empty()) {
    return kind.text.description_en;
  }
  return kind.text.description_zh;
}

// 用户覆盖优先；没有覆盖时按当前语言回退到注册表内置说明。
inline std::string_view NodeDescriptionText(
    const tg::NodeTypeInfo& kind, const NodeTypeDescriptions& overrides) {
  return overrides.Resolve(kind.type_id, NodeDescriptionText(kind));
}

// 属性说明：Chinese 优先中文，空则英文；English 相反。都空时返回空。
inline std::string_view PropertyDescriptionText(const tg::PropertyHints& hints) {
  if (CurrentLanguage() == Language::Chinese) {
    if (!hints.text.description_zh.empty()) {
      return hints.text.description_zh;
    }
    return hints.text.description_en;
  }
  if (!hints.text.description_en.empty()) {
    return hints.text.description_en;
  }
  return hints.text.description_zh;
}

}  // namespace tg::ui
