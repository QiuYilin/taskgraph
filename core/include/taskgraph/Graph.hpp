#pragma once
#include <atomic>
#include <list>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

#include <taskflow/taskflow.hpp>

#include "taskgraph/ConnectionInfo.hpp"
#include "taskgraph/Node.hpp"
#include "taskgraph_export.h"

namespace tg {

/** \brief 可检查的控制计划：lower 的输入，也是未来单步器的只读视图。
 *
 *  节点、控制边、条件分支目标与出/入邻接都在这里；taskflow 图由它生成。
 *  邻接里的指针指向 nodes 中的对象，节点由 Graph 与本结构共同持有。
 */
struct ControlPlan {
  /** \brief 一个条件节点的 then/else 目标；缺支为 nullptr。 */
  struct ConditionTargets {
    const Node* then_target = nullptr;
    const Node* else_target = nullptr;
  };

  std::vector<std::shared_ptr<Node>> nodes;
  std::vector<ControlConnection> control_edges;
  /** \brief 全部控制边（含条件分支边）的出邻接。 */
  std::unordered_map<const Node*, std::vector<const Node*>> successors;
  /** \brief 全部控制边的入邻接。 */
  std::unordered_map<const Node*, std::vector<const Node*>> predecessors;
  /** \brief 条件节点 → then/else 目标。 */
  std::unordered_map<const Node*, ConditionTargets> conditions;
};

/** \brief 图级变量定义：名字、类型身份、初值。
 *
 *  initial_serialized 是类型提供者写出的字符串（随工程保存）；initial_data 是
 *  应用用 VariableTypeInfo 解析出的运行期初值（不序列化）。每次 run 开始前
 *  由 initial_data 重建运行期存储。
 */
struct GraphVariable {
  std::string name;
  NodeDataType type;
  std::string initial_serialized;
  std::shared_ptr<NodeData> initial_data;
};

class TASKGRAPH_EXPORT Graph {
  friend class Controller;

 public:
  Graph() = default;
  explicit Graph(std::string name) : _name(std::move(name)) {}
  /** \brief 清空仍被外部持有的节点上回指，避免图销毁后 setProperty 碰到悬空图。 */
  ~Graph();
  /** \brief 把节点放进这张图。空节点、已在本图或已挂在别的图上时不改。 */
  void addNode(std::shared_ptr<Node> node);

  /** \brief 创建节点并放进这张图；identifier 由 addNode 按图内唯一生成。
   *
   *  \tparam NodeT 节点类型。
   *  \tparam Args 构造参数类型包。
   *  \param[in] args 转发给 NodeT 构造函数的参数。
   *  \return 创建并加入本图的节点。
   */
  template <typename NodeT, typename... Args>
  std::shared_ptr<NodeT> createNode(Args&&... args) {
    auto node = std::make_shared<NodeT>(std::forward<Args>(args)...);
    addNode(node);
    return node;
  }

  /** \brief 重命名节点：identifier 须非空且在本图内唯一。
   *
   *  改名是显式操作；撞名时不写回，界面据此停在编辑态。
   *
   *  \param[in] node 目标节点。
   *  \param[in] name 新 identifier。
   *  \return 成功返回 true；同名于自己视为成功；空名或与其它节点重名返回 false，不改。
   */
  bool renameNode(std::shared_ptr<Node> node, const std::string& name);

  /** \brief 该 identifier 是否已被图内其它节点占用（供界面实时校验）。
   *  \param[in] name 待查 identifier。
   *  \param[in] except 排除的节点（通常是正在改名的自己）；可为空。
   */
  bool isNodeNameTaken(const std::string& name, const Node* except) const;

  /** \brief 从图中删除一个节点，连同它的所有数据边与控制边。
   *
   *  其它节点 `_next` / `_previous` 中指向该节点的 `ConnectionInfo`
   *  会被一并删除；引用了该节点的控制边也会删掉。节点不在图中时不做任何事。
   *
   *  \param[in] node 要删除的节点。
   */
  void removeNode(std::shared_ptr<Node> node);

  /** \brief 判断一对端口能否连接，不修改图。
   *
   *  两端须是输出→输入、不是同一节点；下游输入仍以端口露面；两端底层
   *  数据 id 非空且相等；同一对端口没有重复边；该输入还没有上游；
   *  新边不会把图连成环。画布拉线预览与 connect 共用这条规则。
   *
   *  数据边不产生调度边；执行顺序只由 connectControl 决定。
   *
   *  \param[in] from 上游输出端口。
   *  \param[in] to 下游输入端口。
   *  \return 可以连接时返回 true。
   */
  bool canConnect(const Node::Port* from, const Node::Port* to) const;

  /** \brief 用两端端口对象连边。
   *
   *  from 须是输出端口，to 须是输入端口；规则见 canConnect。只接受端口
   *  对象，不提供 (节点, 下标) 形式的数字索引重载。
   *
   *  \param[in] from 上游输出端口。
   *  \param[in] to 下游输入端口。
   *  \return 连边写入成功时返回 true，拒绝时返回 false。
   */
  bool connect(const Node::Port* from, const Node::Port* to);

  /** \brief 用手写端口代理连边。
   *
   *  两端 DataT 必须相同，编译期核对。运行时规则仍走 canConnect。
   *
   *  \param[in] from 上游输出端口。
   *  \param[in] to 下游输入端口。
   *  \return 连边写入成功时返回 true，拒绝时返回 false。
   */
  template <typename DataT>
  bool connect(const Out<DataT>& from, const In<DataT>& to) {
    return connect(from.get(), to.get());
  }

  /** \brief 用节点对象连边：源恰好一个输出、目标恰好一个输入。
   *
   *  端口数不唯一时返回 false，调用方应改用端口重载。
   *
   *  \param[in] from 上游节点。
   *  \param[in] to 下游节点。
   *  \return 连边写入成功时返回 true。
   */
  bool connect(std::shared_ptr<Node> from, std::shared_ptr<Node> to);

  /** \brief 断开指定的一条端口边。
   *
   *  只删这一对端口的 ConnectionInfo。没有这条边时不改图。只接受端口
   *  对象，不提供 (节点, 下标) 形式的数字索引重载。
   *
   *  \param[in] from 上游输出端口。
   *  \param[in] to 下游输入端口。
   *  \return 这条边存在并已删除时返回 true。
   */
  bool disconnect(const Node::Port* from, const Node::Port* to);

  /** \brief 断开所有连到指定下游输入口的边。
   *  \param[in] node 下游节点。
   *  \param[in] port_in 下游输入端口号。
   */
  void disconnectInputsTo(std::shared_ptr<Node> node, unsigned int port_in);

  /** \brief 连一条普通控制边：只定执行顺序，不传数据。
   *
   *  from 必须是**非**条件节点；条件节点用 ExecOut 重载指定 then/else。
   *  控制边不受 canConnect 的类型、单赋值与无环校验约束；运行中拒绝。
   *
   *  \param[in] from 控制源。
   *  \param[in] to 控制目标。
   *  \return 写入成功返回 true。
   */
  bool connectControl(std::shared_ptr<Node> from, std::shared_ptr<Node> to);

  /** \brief 连一条条件分支控制边：from 的 node 必须是条件节点。
   *
   *  每个分支（0/1）只允许一个目标；同一分支的第二个目标被拒绝。
   *
   *  \param[in] from 条件节点的执行出口（then_out / else_out）。
   *  \param[in] to 控制目标。
   *  \return 写入成功返回 true。
   */
  bool connectControl(const Node::ExecOut& from, std::shared_ptr<Node> to);

  /** \brief 断开一条普通控制边。没有这条边时返回 false。 */
  bool disconnectControl(std::shared_ptr<Node> from, std::shared_ptr<Node> to);

  /** \brief 断开一条条件分支控制边。没有这条边时返回 false。 */
  bool disconnectControl(const Node::ExecOut& from, std::shared_ptr<Node> to);

  /** \brief 判断一条控制边能否连接，不修改图。
   *
   *  规则与 connectControl 一致：空/同一节点、运行中、两端不在本图、
   *  Start 入边、条件分支只接受 0/1 且每支单目标、普通源只接受 0、
   *  Start 只接受普通 0 分支但出边数量不限、同 (from, to, branch) 去重。
   *  画布预览与 connect 共用。
   *
   *  \param[in] from 控制源（须在本图）。
   *  \param[in] to 控制目标（须在本图）。
   *  \param[in] branch 普通边取 0，条件边取 0/1。
   *  \return 可以连接时返回 true。
   */
  bool canConnectControl(const Node* from, const Node* to, int branch) const;

  /** \brief 当前所有控制边（只读）。 */
  const std::list<ControlConnection>& controlEdges() const {
    return _control_edges;
  }

  /** \brief 修改一条控制边的强/弱依赖。
   *
   *  condition/Start 源只能使用 Weak；混合强度的目标由运行前校验拒绝。
   *  返回 false 表示边不存在、图正在运行或端点非法。
   */
  bool setControlStrength(const Node* from, const Node* to, int branch,
                          ControlStrength strength);

  /** \brief 目标控制入边的派生 join 状态：无入边/全强/全弱/混合。 */
  ControlJoinState controlJoinState(const Node* node) const;

  /** \brief 切换输入槽露面方式；改为属性时先断入边并清空该口数据。
   *  \param[in] node 节点。
   *  \param[in] index 固定输入下标。
   *  \param[in] presentation 端口或属性。
   *  \return 切换成功返回 true。
   */
  bool setInputPresentation(std::shared_ptr<Node> node, unsigned int index,
                            InputPresentation presentation);

  /** \brief 节点属性改变后刷新端口类型；类型变化时断开不再兼容的边。
   *
   *  \param[in] node 节点。
   *  \return 端口类型变化或拆过边时返回 true。
   */
  bool refreshPortTypes(std::shared_ptr<Node> node);

  const std::vector<std::shared_ptr<Node>>& getNodes() const { return _nodes; }
  const std::string& getName() const { return _name; }

  /** \brief 设置图的显示名。
   *  \param[in] name 新名称。
   */
  void setName(std::string name) { _name = std::move(name); }

  /** \brief 用户给这张图写的备注。
   *  \return 备注文本；没有备注时为空串。
   */
  const std::string& remark() const { return _remark; }

  /** \brief 设置图级用户备注；空串表示没有备注。
   *  \param[in] remark 备注文本。
   */
  void setRemark(std::string remark) { _remark = std::move(remark); }

  /** \brief 当前变量表（只读）。运行中不可修改。 */
  const std::vector<GraphVariable>& graphVariables() const { return _variables; }

  /** \brief 按名字查变量定义；不存在时返回 null。 */
  const GraphVariable* findGraphVariable(const std::string& name) const;

  /** \brief 是否仍有 Get/Set 节点引用这个变量。 */
  bool isGraphVariableReferenced(const std::string& name) const;

  /** \brief 新增变量；名字空、类型 id 空或重名时返回 false。 */
  bool addGraphVariable(const std::string& name, const NodeDataType& type);

  /** \brief 删除变量；被 Get/Set 引用或运行中时返回 false。 */
  bool removeGraphVariable(const std::string& name);

  /** \brief 变量改名，并同步所有引用节点的 variable 属性。 */
  bool renameGraphVariable(const std::string& old_name,
                           const std::string& new_name);

  /** \brief 改变量类型，并刷新所有引用节点的端口类型。 */
  bool setGraphVariableType(const std::string& name, const NodeDataType& type);

  /** \brief 设置初值的序列化字符串；同时清掉旧的解析结果。 */
  bool setGraphVariableInitial(const std::string& name,
                               const std::string& serialized);

  /** \brief 设置类型提供者解析后的初值；类型不符时返回 false。 */
  bool setGraphVariableInitialData(const std::string& name,
                                   std::shared_ptr<NodeData> data);

  /** \brief 读运行期变量值；没有值或未找到时返回 null。线程安全。 */
  std::shared_ptr<NodeData> readGraphVariable(const std::string& name) const;

  /** \brief 写运行期变量值；类型与变量表不符时返回 false。线程安全。 */
  bool writeGraphVariable(const std::string& name,
                          std::shared_ptr<NodeData> data);

  /** \brief 图结构变化后按需重建 ControlPlan 与 taskflow；dump 与 run 前触发。 */
  void ensureLowered();

  /** \brief 只读控制计划。会先 ensureLowered。 */
  const ControlPlan& controlPlan();

  /** \brief 提交 run 前的准备：lower、运行前校验、onRunStart、发布快照并置 running。
   *
   *  校验失败抛 GraphError；本函数返回后图处于 running 状态，调用方必须
   *  在执行结束或失败时调用 finishRunPublication()。
   */
  void prepareRun();

  std::string dump();

  /** \brief 这张图已经提交给 executor、这次运行还没收回。 */
  bool isRunning() const {
    return _running.load(std::memory_order_acquire);
  }

  /** \brief 界面读输出。
   *
   *  正在跑时读发布缓冲里的 shared_ptr，不碰节点上 worker 可能正在写的那份。
   *  还没轮到的节点保持启动前的快照；该节点任务返回后换成新输出。
   */
  std::shared_ptr<NodeData> visibleOutput(Node& node,
                                          unsigned int index) const;

  /** \brief 这张图最近一次成功运行的耗时（毫秒）。失败或尚未成功时为空。 */
  std::optional<double> lastRunMilliseconds() const { return _last_run_ms; }

  /** \brief 这张图最近一次运行的错误。成功或尚未跑完时为空。 */
  std::optional<std::string> lastRunError() const { return _last_run_error; }

 private:
  /** \brief 按下标写连边，供端口对象重载复用；不对外公开。 */
  bool connectPorts(std::shared_ptr<Node> from, unsigned int port_out,
                    std::shared_ptr<Node> to, unsigned int port_in);

  /** \brief 按下标断边，供端口对象重载与图内逻辑复用；不对外公开。 */
  bool disconnectPorts(std::shared_ptr<Node> from, unsigned int port_out,
                       std::shared_ptr<Node> to, unsigned int port_in);

  /** \brief 按基名取图内最小未占用的 identifier：base、base2、base3… */
  std::string uniqueNodeName(const std::string& base) const;

  /** \brief 写入一条控制边；branch 对普通边取 0，对条件边取 0/1。 */
  bool connectControlEdge(std::shared_ptr<Node> from, std::shared_ptr<Node> to,
                          int branch);

  /** \brief 从当前节点与控制边重建 ControlPlan（不生成 taskflow）。 */
  void buildControlPlan();

  /** \brief 按 ControlPlan 重建 taskflow（普通控制边 + 条件任务 + 占位支）。 */
  void lower();

  /** \brief 运行前校验：纯普通控制环、数据边的控制路径、变量定义。失败抛 GraphError。 */
  void validateRun();

  /** \brief 用变量表初值重建运行期存储；每次 run 开始前调用。 */
  void initializeVariableStorage();

  /** \brief 启动前在调用线程拍下当前输出，并标记正在跑。 */
  void beginRunPublication();

  /** \brief worker 在 execute 成功返回后换入该节点的输出。 */
  void publishOutputs(Node& node);

  /** \brief future 已收回后卸下发布缓冲。之后界面直接读节点。 */
  void finishRunPublication();

  /** \brief 记下这次运行的耗时或错误。耗时与错误只留其一。 */
  void recordRunResult(std::optional<double> milliseconds,
                       std::optional<std::string> error);

  std::vector<std::shared_ptr<Node>> _nodes;
  std::list<ControlConnection> _control_edges;
  std::vector<GraphVariable> _variables;
  ControlPlan _control_plan;
  tf::Taskflow _taskflow;
  std::string _name{"Graph"};
  std::string _remark;
  /** \brief 图结构变化后需重建 ControlPlan 与 taskflow。 */
  bool _dirty = true;
  // 发布缓冲：worker 写完输出后把 shared_ptr 交到这里，界面线程只读这张表。
  mutable std::mutex _output_mutex;
  mutable std::unordered_map<Node*, std::vector<std::shared_ptr<NodeData>>>
      _published;
  // 运行期变量存储：prepareRun 从初值重建，worker 写、界面读都要过这把锁。
  mutable std::mutex _variable_mutex;
  std::unordered_map<std::string, std::shared_ptr<NodeData>> _variable_values;
  std::atomic<bool> _running{false};
  std::optional<double> _last_run_ms;
  std::optional<std::string> _last_run_error;
};

template <typename DataT>
bool Node::setProperty(const In<DataT>& in, const typename DataT::Payload& value) {
  if (in.node() != this || !acceptsEdits()) {
    return false;
  }
  const bool presented =
      _graph != nullptr
          ? _graph->setInputPresentation(shared_from_this(), in.index(),
                                         InputPresentation::Property)
          : setInputPresentation(in.index(), InputPresentation::Property);
  if (!presented) {
    return false;
  }
  setInPortData(in.index(), std::make_shared<DataT>(value));
  return true;
}

}  // namespace tg
