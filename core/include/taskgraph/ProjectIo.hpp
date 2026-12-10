#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "taskgraph/Controller.hpp"
#include "taskgraph/ProjectFormat.hpp"
#include "taskgraph_export.h"

namespace tg {

/** \brief 工程目录 Facade：读写 project.json 与 graphs/，路径相对工程根。 */
class TASKGRAPH_EXPORT ProjectIo {
 public:
  /** \brief 在 root 下建空工程目录（manifest、graphs/、assets/）。 */
  static bool createEmpty(const std::filesystem::path& root,
                          const std::string& project_name);

  /** \brief 把 controller 中的图写入工程目录（原子写临时文件再替换）。 */
  static bool save(const Controller& controller,
                   const std::filesystem::path& root,
                   const std::string& project_name,
                   const NodePoseGetter& pose_getter = {});

  /** \brief 从工程目录加载图到 controller（先清空已有图）。
   *
   *  兼容 v1/v2/v3/v4（v1 节点 name 等于 type、允许重名）。
   *
   *  \param[in,out] controller 载入目标；先清空已有图再填入。
   *  \param[in] root 工程目录。
   *  \param[out] out_project_name 读出的工程显示名。
   *  \param[in] pose_setter 节点落位回调，可为空。
   *  \param[out] out_migrated 本次载入做了 v1 迁移、名称去重、补了缺失的 Start，
   *              或丢弃了非法/重复边时写 true；可为空。
   */
  static bool load(Controller& controller, const std::filesystem::path& root,
                   std::string& out_project_name,
                   const NodePoseSetter& pose_setter = {},
                   bool* out_migrated = nullptr);

  /** \brief 绝对路径若在工程根下则改为相对正斜杠路径，否则原样返回。 */
  static std::string toProjectRelative(const std::filesystem::path& root,
                                       const std::string& value);

  /** \brief 相对路径接到工程根；已是绝对路径则原样返回。 */
  static std::string fromProjectRelative(const std::filesystem::path& root,
                                         const std::string& value);

  /** \brief 生成 graphs/graph-NNN.json 相对路径。 */
  static std::filesystem::path graphFileRelativePath(std::size_t index);
};

}  // namespace tg
