#pragma once
#include <functional>
#include <memory>
#include <string>

#include "taskgraph/NodeData.hpp"

namespace tg {

/** \brief 应用注册的一种图级变量类型。
 *
 *  核心只存类型身份、默认值和初值的字符串表示；具体载荷的创建、序列化与
 *  反序列化由应用提供。缺少某个回调时，对应的变量表操作会失败或退回空值。
 */
struct VariableTypeInfo {
  NodeDataType type;      /**< 类型身份；id 必须在应用内唯一。 */
  std::string caption;    /**< Variables 面板类型下拉的显示名。 */
  std::function<std::shared_ptr<NodeData>()> create_default;
  std::function<std::string(const NodeData&)> serialize;
  std::function<std::shared_ptr<NodeData>(const std::string&)> deserialize;
};

}  // namespace tg
