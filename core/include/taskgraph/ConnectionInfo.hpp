#pragma once
#include <memory>

namespace tg {
// 只做前向声明；Node 已包含本文件，这里再包含 Node.hpp 会形成循环。
class Node;

/**
 * \brief 一条有向端口连接：对端节点、输出端口、输入端口。
 *
 *  存放在 Node 的 _next / _previous 里。只持前向声明，adj 是不完整类型上的
 *  shared_ptr，构造和析构都不需要 Node 的定义。
 */
struct ConnectionInfo {
  std::shared_ptr<Node> adj{}; /**< 连接的另一端节点。 */
  unsigned int port_out{};     /**< 上游输出端口号。 */
  unsigned int port_in{};      /**< 下游输入端口号。 */
};

/**
 * \brief 一条控制边：只定执行顺序，不传数据。
 *
 *  branch 对普通控制边取 0；对条件节点的分支边取 0（then）或 1（else）。
 *  strength 是执行依赖强弱：Strong 计 join counter，Weak 由 condition 跳转。
 *  与 ConnectionInfo 一样只持前向声明，构造与析构不需要 Node 定义。
 */
enum class ControlStrength { Strong, Weak };

enum class ControlJoinState { None, All, Any, Mixed };

struct ControlConnection {
  std::shared_ptr<Node> from{}; /**< 控制源节点。 */
  std::shared_ptr<Node> to{};   /**< 控制目标节点。 */
  int branch{};                 /**< 普通边 0；条件边 then=0 / else=1。 */
  ControlStrength strength = ControlStrength::Strong; /**< 强/弱依赖。 */
};
}  // namespace tg
