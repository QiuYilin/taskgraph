#pragma once

namespace tg {
class Controller;
}

namespace simple {

/** \brief 注册 simple 示例用到的全部节点种类与界面文案。 */
void RegisterDemoNodes(tg::Controller& project);

/** \brief 打开可执行文件旁的 demo-project 副本；失败时记录错误日志。
 *
 *  \param[in] project 已注册节点种类的工程。
 *  \param[in] argv0 程序名，用于解析可执行文件目录；可为 nullptr。
 */
void OpenDemoProject(tg::Controller& project, const char* argv0);

}  // namespace simple
