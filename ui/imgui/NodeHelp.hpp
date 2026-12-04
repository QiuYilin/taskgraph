#pragma once

#include "I18n.hpp"

#include <string_view>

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

}  // namespace tg::ui
