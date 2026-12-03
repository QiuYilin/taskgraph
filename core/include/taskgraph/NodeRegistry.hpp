#pragma once

#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "taskgraph/Node.hpp"
#include "taskgraph_export.h"

namespace tg {

/** \brief 节点种类的可选展示文本（分类中文名、说明、外链）。 */
struct NodeTypeText {
  std::string category_zh;        /**< 分类中文显示名；空则回退 category。 */
  std::string description_en;     /**< Quick Pick / Description 页签英文。 */
  std::string description_zh;     /**< Quick Pick / Description 页签中文。 */
  std::string documentation_url;  /**< 完整 URL，可含 #anchor；空表示没有外链。 */
};

/** \brief 已登记节点种类的只读描述（供界面列表；工厂仍由 Registry 持有）。 */
struct NodeTypeInfo {
  std::string type_id;
  std::string caption;
  std::string category;  /**< 规范分组键，同时作为英文显示名；空则归入默认组。 */
  NodeTypeText text;
};

/** \brief 节点种类工厂表（Registry）：按稳定 type id 创建节点，供工程加载。 */
class TASKGRAPH_EXPORT NodeRegistry {
 public:
  using Factory = std::function<std::shared_ptr<Node>()>;

  /** \brief caption 空则用 type_id；category 供界面分组，空则默认组。
   *
   *  同 type_id 重注册时更新工厂、caption、category 与 text，保持 types() 原下标。
   */
  void add(std::string type_id, Factory factory, std::string caption = {},
           std::string category = {}, NodeTypeText text = {});
  bool contains(const std::string& type_id) const;
  std::shared_ptr<Node> create(const std::string& type_id) const;
  const std::vector<NodeTypeInfo>& types() const { return _types; }

 private:
  std::vector<NodeTypeInfo> _types;
  std::unordered_map<std::string, Factory> _factories;
};

}  // namespace tg
