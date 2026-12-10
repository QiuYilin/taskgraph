#include "taskgraph/Graph.hpp"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <list>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "taskgraph/ConnectionInfo.hpp"
#include "taskgraph/ControlFlow.hpp"
#include "taskgraph/Error.hpp"
#include "taskgraph/Log.hpp"

namespace {

constexpr int kPlainControlBranch = 0;
constexpr int kThenBranch = 0;
constexpr int kElseBranch = 1;

// 从 start 沿已有数据出边能否走到 target。用来拒绝会成环的新数据边。
bool reaches(const tg::Node* start, const tg::Node* target) {
  if (start == nullptr || target == nullptr) {
    return false;
  }
  std::vector<const tg::Node*> pending;
  std::vector<const tg::Node*> seen;
  pending.push_back(start);
  while (!pending.empty()) {
    const tg::Node* const current = pending.back();
    pending.pop_back();
    if (std::find(seen.begin(), seen.end(), current) != seen.end()) {
      continue;
    }
    seen.push_back(current);
    for (const tg::ConnectionInfo& edge : current->outgoing()) {
      const tg::Node* const next = edge.adj.get();
      if (next == nullptr) {
        continue;
      }
      if (next == target) {
        return true;
      }
      pending.push_back(next);
    }
  }
  return false;
}

// 按固定输出口复制当前 NodeData。调用方负责线程同步。
std::vector<std::shared_ptr<tg::NodeData>> CaptureOutputs(tg::Node& node) {
  const unsigned int count = node.nFixedPorts(tg::PortType::Out);
  std::vector<std::shared_ptr<tg::NodeData>> outputs;
  outputs.reserve(count);
  for (unsigned int index = 0; index < count; ++index) {
    outputs.push_back(node.getOutPortData(index));
  }
  return outputs;
}

// 端口标签：id 优先，其次下标；用于运行前校验的错误消息。
std::string PortLabel(const tg::Node::Port* port, unsigned int fallback_index) {
  if (port != nullptr && !port->id.empty()) {
    return port->id;
  }
  return std::to_string(fallback_index);
}

// 弱控制源：条件任务的出边在 taskflow 里是弱依赖；Start 也按弱源处理。
bool IsWeakControlSource(const tg::Node* node) {
  return node != nullptr && (node->isStartNode() || node->isConditionNode());
}

// 新控制边默认强度：条件/Start 强源必须弱；普通源继承目标已有统一强度。
tg::ControlStrength DefaultControlStrength(
    const tg::Node* from, const tg::Node* to,
    const std::list<tg::ControlConnection>& edges) {
  if (IsWeakControlSource(from)) {
    return tg::ControlStrength::Weak;
  }
  bool found = false;
  tg::ControlStrength uniform = tg::ControlStrength::Strong;
  for (const tg::ControlConnection& edge : edges) {
    if (edge.to.get() != to) {
      continue;
    }
    if (!found) {
      uniform = edge.strength;
      found = true;
    } else if (edge.strength != uniform) {
      return tg::ControlStrength::Strong;
    }
  }
  return found ? uniform : tg::ControlStrength::Strong;
}

/** \brief 控制边的强连通分量，供入口与环启动校验使用。 */
struct ControlSccs {
  std::unordered_map<const tg::Node*, int> component;
  std::vector<std::size_t> size;
  std::vector<bool> cyclic;
};

// Tarjan 求控制边强连通分量；单节点自环也记为环。
ControlSccs ComputeControlSccs(
    const std::vector<std::shared_ptr<tg::Node>>& nodes,
    const std::list<tg::ControlConnection>& edges) {
  std::unordered_map<const tg::Node*, std::vector<const tg::Node*>> successors;
  for (const auto& node : nodes) {
    if (node != nullptr) {
      successors[node.get()];
    }
  }
  for (const tg::ControlConnection& edge : edges) {
    if (edge.from != nullptr && edge.to != nullptr) {
      successors[edge.from.get()].push_back(edge.to.get());
    }
  }

  ControlSccs result;
  std::unordered_map<const tg::Node*, int> index;
  std::unordered_map<const tg::Node*, int> low;
  std::unordered_map<const tg::Node*, bool> on_stack;
  std::vector<const tg::Node*> stack;
  int next_index = 0;

  std::function<void(const tg::Node*)> visit = [&](const tg::Node* node) {
    index[node] = next_index;
    low[node] = next_index;
    ++next_index;
    stack.push_back(node);
    on_stack[node] = true;

    for (const tg::Node* successor : successors[node]) {
      if (index.count(successor) == 0) {
        visit(successor);
        low[node] = std::min(low[node], low[successor]);
      } else if (on_stack[successor]) {
        low[node] = std::min(low[node], index[successor]);
      }
    }

    if (low[node] != index[node]) {
      return;
    }
    const int component = static_cast<int>(result.size.size());
    std::size_t count = 0;
    for (;;) {
      const tg::Node* member = stack.back();
      stack.pop_back();
      on_stack[member] = false;
      result.component[member] = component;
      ++count;
      if (member == node) {
        break;
      }
    }
    result.size.push_back(count);
    result.cyclic.push_back(count > 1);
  };

  for (const auto& node : nodes) {
    if (node != nullptr && index.count(node.get()) == 0) {
      visit(node.get());
    }
  }
  for (const tg::ControlConnection& edge : edges) {
    if (edge.from != nullptr && edge.to != nullptr &&
        edge.from.get() == edge.to.get()) {
      result.cyclic[result.component[edge.from.get()]] = true;
    }
  }
  return result;
}

std::unordered_set<const tg::Node*> ReachableControlNodes(
    const tg::Node* start, const std::list<tg::ControlConnection>& edges,
    const tg::Node* stop = nullptr) {
  std::unordered_set<const tg::Node*> reached;
  if (start == nullptr) {
    return reached;
  }
  std::vector<const tg::Node*> pending{start};
  while (!pending.empty()) {
    const tg::Node* current = pending.back();
    pending.pop_back();
    if (current == nullptr || current == stop || reached.count(current) != 0) {
      continue;
    }
    reached.insert(current);
    for (const tg::ControlConnection& edge : edges) {
      if (edge.from.get() == current && edge.to != nullptr) {
        pending.push_back(edge.to.get());
      }
    }
  }
  return reached;
}

bool IsBranchConditionNode(const tg::Node* node) {
  return node != nullptr && node->typeId() == tg::BranchNode::kTypeId;
}

bool IsLoopConditionNode(const tg::Node* node) {
  return node != nullptr &&
         (node->typeId() == tg::ForLoopNode::kTypeId ||
          node->typeId() == tg::WhileLoopNode::kTypeId);
}

// Join safety：保守检测“All 目标缺弱边”。
// 1) 同一 Branch 的 then/else 互斥节点都作为强前驱 → 缺弱边错误（Branch 在环内降为警告）。
// 2) 一个强前驱只在条件臂/循环体内、另一个在外 → 可能不触发的警告。
// 3) 全弱目标多条入边 → 可能重复执行的警告（不是缺弱边）。
void CheckJoinSafety(const std::vector<std::shared_ptr<tg::Node>>& nodes,
                     const std::list<tg::ControlConnection>& edges,
                     const ControlSccs& sccs, const std::string& graph_name) {
  std::unordered_map<const tg::Node*, std::vector<const tg::ControlConnection*>>
      incoming;
  for (const tg::ControlConnection& edge : edges) {
    if (edge.from != nullptr && edge.to != nullptr) {
      incoming[edge.to.get()].push_back(&edge);
    }
  }

  std::unordered_map<const tg::Node*,
                     std::vector<std::pair<const tg::Node*, int>>>
      exclusive;
  std::unordered_map<const tg::Node*, std::unordered_set<const tg::Node*>>
      loop_bodies;
  std::vector<const tg::Node*> loops;

  for (const auto& owned : nodes) {
    const tg::Node* node = owned.get();
    if (node == nullptr) {
      continue;
    }
    if (IsBranchConditionNode(node)) {
      const tg::Node* then_target = nullptr;
      const tg::Node* else_target = nullptr;
      for (const tg::ControlConnection& edge : edges) {
        if (edge.from.get() != node || edge.to == nullptr) {
          continue;
        }
        if (edge.branch == 0) {
          then_target = edge.to.get();
        } else if (edge.branch == 1) {
          else_target = edge.to.get();
        }
      }
      if (then_target != nullptr && else_target != nullptr) {
        const auto then_reach = ReachableControlNodes(then_target, edges);
        const auto else_reach = ReachableControlNodes(else_target, edges);
        for (const tg::Node* reached : then_reach) {
          if (else_reach.count(reached) == 0) {
            exclusive[reached].push_back({node, 0});
          }
        }
        for (const tg::Node* reached : else_reach) {
          if (then_reach.count(reached) == 0) {
            exclusive[reached].push_back({node, 1});
          }
        }
      }
    } else if (IsLoopConditionNode(node)) {
      const tg::Node* body_target = nullptr;
      for (const tg::ControlConnection& edge : edges) {
        if (edge.from.get() == node && edge.to != nullptr && edge.branch == 0) {
          body_target = edge.to.get();
          break;
        }
      }
      if (body_target != nullptr) {
        loop_bodies[node] = ReachableControlNodes(body_target, edges, node);
        loops.push_back(node);
      }
    }
  }

  for (const auto& owned : nodes) {
    const tg::Node* target = owned.get();
    if (target == nullptr) {
      continue;
    }
    const auto found = incoming.find(target);
    if (found == incoming.end() || found->second.size() < 2) {
      continue;
    }
    bool all_strong = true;
    bool all_weak = true;
    for (const tg::ControlConnection* edge : found->second) {
      all_strong = all_strong && edge->strength == tg::ControlStrength::Strong;
      all_weak = all_weak && edge->strength == tg::ControlStrength::Weak;
    }

    if (all_strong) {
      bool warned_conditional = false;
      for (std::size_t i = 0; i < found->second.size(); ++i) {
        for (std::size_t j = i + 1; j < found->second.size(); ++j) {
          const tg::Node* const a = found->second[i]->from.get();
          const tg::Node* const b = found->second[j]->from.get();
          const auto a_exclusive = exclusive.find(a);
          const auto b_exclusive = exclusive.find(b);
          if (a_exclusive != exclusive.end() &&
              b_exclusive != exclusive.end()) {
            for (const auto& ea : a_exclusive->second) {
              for (const auto& eb : b_exclusive->second) {
                if (ea.first != eb.first || ea.second == eb.second) {
                  continue;
                }
                const int component = sccs.component.at(ea.first);
                if (sccs.cyclic[component]) {
                  TG_LOG_WARN(
                      tg::LogCategory::Graph,
                      "graph '{}': join All target '{}' has strong predecessors "
                      "'{}' and '{}' from different branches of looped Branch "
                      "'{}'; use Weak edges if this is a merge",
                      graph_name, target->getName(), a->getName(), b->getName(),
                      ea.first->getName());
                } else {
                  throw tg::GraphError(
                      "graph '" + graph_name + "': join All target '" +
                      target->getName() + "' has mutually exclusive strong "
                      "predecessors '" + a->getName() + "' and '" +
                      b->getName() + "' from Branch '" + ea.first->getName() +
                      "'; make both incoming edges Weak");
                }
              }
            }
          }
          if (!warned_conditional &&
              ((a_exclusive != exclusive.end() && !a_exclusive->second.empty() &&
                (b_exclusive == exclusive.end() ||
                 b_exclusive->second.empty())) ||
               (b_exclusive != exclusive.end() && !b_exclusive->second.empty() &&
                (a_exclusive == exclusive.end() ||
                 a_exclusive->second.empty())))) {
            warned_conditional = true;
            TG_LOG_WARN(
                tg::LogCategory::Graph,
                "graph '{}': join All target '{}' has a conditionally skipped "
                "strong predecessor; it may not fire on every path",
                graph_name, target->getName());
          }
          for (const tg::Node* loop : loops) {
            const bool a_in_body = loop_bodies[loop].count(a) != 0;
            const bool b_in_body = loop_bodies[loop].count(b) != 0;
            if (a_in_body != b_in_body) {
              warned_conditional = true;
              TG_LOG_WARN(
                  tg::LogCategory::Graph,
                  "graph '{}': join All target '{}' mixes a loop body "
                  "predecessor with an outside predecessor; the body may run "
                  "zero times",
                  graph_name, target->getName());
              break;
            }
          }
        }
      }
    } else if (all_weak) {
      TG_LOG_WARN(tg::LogCategory::Graph,
                  "graph '{}': join Any target '{}' has multiple weak control "
                  "inputs; it may run more than once if more than one path fires",
                  graph_name, target->getName());
    }
  }
}

}  // namespace

namespace tg {
Graph::~Graph() {
  for (const auto& node : _nodes) {
    if (node != nullptr && node->_graph == this) {
      node->_graph = nullptr;
    }
  }
}

void Graph::addNode(std::shared_ptr<Node> node) {
  if (node == nullptr || isRunning()) {
    return;
  }
  // 已在本图，或已挂在别的图上时不改。用 _graph 回指判断，不再依赖任务句柄。
  if (std::find(_nodes.begin(), _nodes.end(), node) != _nodes.end() ||
      node->_graph != nullptr) {
    return;
  }
  // 名称为空或与图内已有节点冲突时，按 kind 生成唯一默认名。
  if (node->getName().empty() || isNodeNameTaken(node->getName(), node.get())) {
    const std::string base = node->typeId().empty() ? "Node" : node->typeId();
    node->setName(uniqueNodeName(base));
  }
  _nodes.push_back(node);
  node->_graph = this;
  // 图结构变了，下次 run/dump 前统一 lower。
  _dirty = true;
}

bool Graph::isNodeNameTaken(const std::string& name, const Node* except) const {
  // 空名永不占用；逐个比对其它节点的 identifier。
  if (name.empty()) {
    return false;
  }
  for (const auto& other : _nodes) {
    if (other == nullptr || other.get() == except) {
      continue;
    }
    if (other->getName() == name) {
      return true;
    }
  }
  return false;
}

std::string Graph::uniqueNodeName(const std::string& base) const {
  // 先试基名，再 base2、base3…取最小未占用。
  if (!isNodeNameTaken(base, nullptr)) {
    return base;
  }
  for (unsigned int suffix = 2;; ++suffix) {
    const std::string candidate = base + std::to_string(suffix);
    if (!isNodeNameTaken(candidate, nullptr)) {
      return candidate;
    }
  }
}

bool Graph::renameNode(std::shared_ptr<Node> node, const std::string& name) {
  // 空名和撞名都拒绝，界面据此停在编辑态。
  if (node == nullptr || name.empty()) {
    return false;
  }
  // 改成原名视为 no-op，直接成功。
  if (node->getName() == name) {
    return true;
  }
  // 运行中不改任务名。
  if (isRunning()) {
    return false;
  }
  if (isNodeNameTaken(name, node.get())) {
    return false;
  }
  node->setName(name);
  // 任务名在下一次 lower 时跟随。
  _dirty = true;
  return true;
}

void Graph::removeNode(std::shared_ptr<Node> node) {
  if (node == nullptr || isRunning()) {
    return;
  }
  // 节点不在图里就直接返回，重复删除不做第二次清理。
  auto it = std::find(_nodes.begin(), _nodes.end(), node);
  if (it == _nodes.end()) {
    return;
  }

  // 遍历其它节点，删掉两端指向被删节点的数据边。
  for (auto& other : _nodes) {
    // 被删节点自己的连边在后面统一清，这里跳过。
    if (other == node) {
      continue;
    }
    auto& next = other->_next;
    next.remove_if([&node](const ConnectionInfo& conn) { return conn.adj == node; });
    auto& previous = other->_previous;
    previous.remove_if(
        [&node](const ConnectionInfo& conn) { return conn.adj == node; });
  }

  // 被删节点自己的连边也清掉，它若被外部持有也不会再向图里传数据。
  node->_next.clear();
  node->_previous.clear();

  // 删掉引用该节点的控制边。
  _control_edges.remove_if([&node](const ControlConnection& edge) {
    return edge.from == node || edge.to == node;
  });

  if (node->_graph == this) {
    node->_graph = nullptr;
  }
  _nodes.erase(it);
  _dirty = true;
}

const GraphVariable* Graph::findGraphVariable(const std::string& name) const {
  for (const GraphVariable& variable : _variables) {
    // 名字在表里唯一，找到即可返回。
    if (variable.name == name) {
      return &variable;
    }
  }
  return nullptr;
}

bool Graph::isGraphVariableReferenced(const std::string& name) const {
  if (name.empty()) {
    return false;
  }
  for (const auto& node : _nodes) {
    // Get/Set 通过 variable 属性引用变量表。
    if (node != nullptr &&
        (node->isVariableReader() || node->isVariableWriter()) &&
        node->variableName() == name) {
      return true;
    }
  }
  return false;
}

bool Graph::addGraphVariable(const std::string& name, const NodeDataType& type) {
  if (isRunning() || name.empty() || type.id.empty() ||
      findGraphVariable(name) != nullptr) {
    return false;
  }
  _variables.push_back(GraphVariable{name, type, std::string{}, nullptr});
  return true;
}

bool Graph::removeGraphVariable(const std::string& name) {
  if (isRunning() || isGraphVariableReferenced(name)) {
    return false;
  }
  const auto it = std::find_if(
      _variables.begin(), _variables.end(),
      [&name](const GraphVariable& variable) { return variable.name == name; });
  if (it == _variables.end()) {
    return false;
  }
  _variables.erase(it);
  {
    // 运行期存储不属于变量表，但删掉同名残留值更干净。
    std::lock_guard<std::mutex> lock(_variable_mutex);
    _variable_values.erase(name);
  }
  return true;
}

bool Graph::renameGraphVariable(const std::string& old_name,
                                const std::string& new_name) {
  if (isRunning() || new_name.empty() || old_name == new_name) {
    return new_name == old_name && !new_name.empty();
  }
  if (findGraphVariable(old_name) == nullptr ||
      findGraphVariable(new_name) != nullptr) {
    return false;
  }
  for (GraphVariable& variable : _variables) {
    if (variable.name == old_name) {
      variable.name = new_name;
      break;
    }
  }
  // 引用节点的 variable 属性跟着改名；端口类型不变。
  for (const auto& node : _nodes) {
    if (node != nullptr &&
        (node->isVariableReader() || node->isVariableWriter()) &&
        node->variableName() == old_name) {
      node->setVariableName(new_name);
    }
  }
  {
    std::lock_guard<std::mutex> lock(_variable_mutex);
    const auto it = _variable_values.find(old_name);
    if (it != _variable_values.end()) {
      _variable_values[new_name] = std::move(it->second);
      _variable_values.erase(it);
    }
  }
  return true;
}

bool Graph::setGraphVariableType(const std::string& name,
                                 const NodeDataType& type) {
  if (isRunning() || type.id.empty()) {
    return false;
  }
  GraphVariable* target = nullptr;
  for (GraphVariable& variable : _variables) {
    if (variable.name == name) {
      target = &variable;
      break;
    }
  }
  if (target == nullptr) {
    return false;
  }
  target->type = type;
  // 旧初值是按旧类型解析的，换类型后必须重新设置。
  target->initial_data.reset();
  // 端口类型只更新已有 Port，不重建数量；变化后断开不再兼容的边。
  for (const auto& node : _nodes) {
    if (node != nullptr &&
        (node->isVariableReader() || node->isVariableWriter()) &&
        node->variableName() == name) {
      refreshPortTypes(node);
    }
  }
  return true;
}

bool Graph::setGraphVariableInitial(const std::string& name,
                                    const std::string& serialized) {
  if (isRunning()) {
    return false;
  }
  for (GraphVariable& variable : _variables) {
    if (variable.name == name) {
      variable.initial_serialized = serialized;
      variable.initial_data.reset();
      return true;
    }
  }
  return false;
}

bool Graph::setGraphVariableInitialData(const std::string& name,
                                        std::shared_ptr<NodeData> data) {
  if (isRunning()) {
    return false;
  }
  for (GraphVariable& variable : _variables) {
    if (variable.name != name) {
      continue;
    }
    // 初值必须与变量表声明的类型一致。
    if (data != nullptr && data->type().id != variable.type.id) {
      return false;
    }
    variable.initial_data = std::move(data);
    return true;
  }
  return false;
}

std::shared_ptr<NodeData> Graph::readGraphVariable(
    const std::string& name) const {
  std::lock_guard<std::mutex> lock(_variable_mutex);
  const auto found = _variable_values.find(name);
  return found == _variable_values.end() ? nullptr : found->second;
}

bool Graph::writeGraphVariable(const std::string& name,
                               std::shared_ptr<NodeData> data) {
  if (data == nullptr) {
    return false;
  }
  const GraphVariable* const variable = findGraphVariable(name);
  if (variable == nullptr || data->type().id != variable->type.id) {
    return false;
  }
  std::lock_guard<std::mutex> lock(_variable_mutex);
  _variable_values[name] = std::move(data);
  return true;
}

void Graph::initializeVariableStorage() {
  std::lock_guard<std::mutex> lock(_variable_mutex);
  _variable_values.clear();
  for (const GraphVariable& variable : _variables) {
    // 没有初值的变量保持缺失；读取时得到 null，由运行前校验兜住。
    if (variable.initial_data != nullptr) {
      _variable_values[variable.name] = variable.initial_data;
    }
  }
}

bool Graph::canConnect(const Node::Port* from, const Node::Port* to) const {
  // 运行中不改 taskflow 拓扑，预览也拒绝。
  if (isRunning()) {
    return false;
  }
  // 必须先有输出、后有输入，且两端端口都挂在节点上。
  if (from == nullptr || to == nullptr || !from->is_output || to->is_output ||
      from->node == nullptr || to->node == nullptr) {
    return false;
  }
  // 自环会让同一个 task precede 自己。
  if (from->node == to->node) {
    return false;
  }
  // 属性模式下的输入口不接受连线。
  if (!to->node->isInputShownAsPort(to->index)) {
    return false;
  }
  // 类型身份必须一致；name 只是解释方式，不参与连接判断。
  if (!NodeDataTypeCompatible(from->data_type, to->data_type)) {
    return false;
  }
  // 同一对端口已经连过就不再加一条。
  const auto& outgoing = from->node->outgoing();
  const bool duplicate = std::any_of(
      outgoing.begin(), outgoing.end(), [&](const ConnectionInfo& conn) {
        return conn.adj.get() == to->node && conn.port_out == from->index &&
               conn.port_in == to->index;
      });
  if (duplicate) {
    return false;
  }
  // 一个输入只有一个上游。
  const auto& incoming = to->node->incoming();
  const bool input_taken = std::any_of(
      incoming.begin(), incoming.end(), [&](const ConnectionInfo& conn) {
        return conn.port_in == to->index;
      });
  if (input_taken) {
    return false;
  }
  // 下游已经能走回上游时，这条边会成环。
  return !reaches(to->node, from->node);
}

bool Graph::connectPorts(std::shared_ptr<Node> from, unsigned int port_out,
                         std::shared_ptr<Node> to, unsigned int port_in) {
  // 空指针不连；同一节点、类型、露面方式和重复边由 canConnect 统一判断。
  if (from == nullptr || to == nullptr || isRunning()) {
    return false;
  }
  const Node::Port* output = from->outputPort(port_out);
  const Node::Port* input = to->inputPort(port_in);
  if (!canConnect(output, input)) {
    return false;
  }
  // 只维护数据边；执行顺序在 lower 时由控制边统一生成。
  from->_next.push_back(ConnectionInfo{to, port_out, port_in});
  to->_previous.push_back(ConnectionInfo{from, port_out, port_in});
  return true;
}

bool Graph::connect(std::shared_ptr<Node> from, std::shared_ptr<Node> to) {
  // 节点对象重载只处理两端端口都唯一的常见情况。
  if (from == nullptr || to == nullptr) {
    return false;
  }
  if (from->outputPortCount() != 1 || to->inputPortCount() != 1) {
    return false;
  }
  return connect(from->outputPort(0), to->inputPort(0));
}

bool Graph::connect(const Node::Port* from, const Node::Port* to) {
  // 必须是输出连到输入，且两端都挂在节点上。
  if (from == nullptr || to == nullptr || !from->is_output || to->is_output ||
      from->node == nullptr || to->node == nullptr) {
    return false;
  }
  return connectPorts(from->node->shared_from_this(), from->index,
                      to->node->shared_from_this(), to->index);
}

bool Graph::disconnectPorts(std::shared_ptr<Node> from, unsigned int port_out,
                            std::shared_ptr<Node> to, unsigned int port_in) {
  if (from == nullptr || to == nullptr || isRunning()) {
    return false;
  }
  const auto is_this_edge = [&](const ConnectionInfo& conn) {
    return conn.adj == to && conn.port_out == port_out &&
           conn.port_in == port_in;
  };
  if (std::none_of(from->_next.begin(), from->_next.end(), is_this_edge)) {
    return false;
  }
  from->_next.remove_if(is_this_edge);
  to->_previous.remove_if([&](const ConnectionInfo& conn) {
    return conn.adj == from && conn.port_out == port_out &&
           conn.port_in == port_in;
  });
  return true;
}

bool Graph::disconnect(const Node::Port* from, const Node::Port* to) {
  // 与 connect 同一套守卫：必须是输出连到输入，且两端都挂在节点上。
  if (from == nullptr || to == nullptr || !from->is_output || to->is_output ||
      from->node == nullptr || to->node == nullptr) {
    return false;
  }
  return disconnectPorts(from->node->shared_from_this(), from->index,
                         to->node->shared_from_this(), to->index);
}

void Graph::disconnectInputsTo(std::shared_ptr<Node> node,
                               unsigned int port_in) {
  if (node == nullptr || isRunning()) {
    return;
  }
  for (auto& other : _nodes) {
    if (other == node) {
      continue;
    }
    other->_next.remove_if([&](const ConnectionInfo& conn) {
      return conn.adj == node && conn.port_in == port_in;
    });
  }
  node->_previous.remove_if(
      [&](const ConnectionInfo& conn) { return conn.port_in == port_in; });
}

bool Graph::connectControl(std::shared_ptr<Node> from, std::shared_ptr<Node> to) {
  // 普通控制边的源不能是条件节点；分支边必须用 ExecOut 指定 then/else。
  if (from == nullptr || from->isConditionNode()) {
    return false;
  }
  return connectControlEdge(std::move(from), std::move(to),
                            kPlainControlBranch);
}

bool Graph::connectControl(const Node::ExecOut& from, std::shared_ptr<Node> to) {
  if (from.node == nullptr || !from.node->isConditionNode()) {
    return false;
  }
  // 条件节点必须在本图里，控制边才能存进 _control_edges。
  const auto found = std::find_if(
      _nodes.begin(), _nodes.end(),
      [&from](const std::shared_ptr<Node>& node) {
        return node.get() == from.node;
      });
  if (found == _nodes.end()) {
    return false;
  }
  return connectControlEdge(*found, std::move(to), from.branch);
}

bool Graph::canConnectControl(const Node* from, const Node* to,
                              int branch) const {
  if (from == nullptr || to == nullptr || from == to || isRunning()) {
    return false;
  }
  // 纯数据源不进 taskflow，不能出现在控制边任一端。
  if (from->isPureDataSource() || to->isPureDataSource()) {
    return false;
  }
  // 两端必须属于本图；否则 lower 会为未登记节点建出错误的边。
  const auto in_graph = [this](const Node* node) {
    return std::any_of(
        _nodes.begin(), _nodes.end(),
        [node](const std::shared_ptr<Node>& candidate) {
          return candidate.get() == node;
        });
  };
  if (!in_graph(from) || !in_graph(to)) {
    return false;
  }
  // Start 不允许入控制边；作为源时只接受普通 0 分支，出边数量不限。
  if (to->isStartNode()) {
    return false;
  }
  if (from->isStartNode() && branch != kPlainControlBranch) {
    return false;
  }
  // 条件源只支持 then/else；普通边只取 0。
  if (from->isConditionNode()) {
    if (branch != kThenBranch && branch != kElseBranch) {
      return false;
    }
    // 每个条件分支只允许一个目标，否则 taskflow 的后继下标无法一一对应。
    const bool branch_taken = std::any_of(
        _control_edges.begin(), _control_edges.end(),
        [from, to, branch](const ControlConnection& edge) {
          return edge.from.get() == from && edge.branch == branch &&
                 edge.to.get() != to;
        });
    if (branch_taken) {
      return false;
    }
  } else if (branch != kPlainControlBranch) {
    return false;
  }
  // 同 (from, to, branch) 不重复。
  const bool duplicate = std::any_of(
      _control_edges.begin(), _control_edges.end(),
      [from, to, branch](const ControlConnection& edge) {
        return edge.from.get() == from && edge.to.get() == to &&
               edge.branch == branch;
      });
  return !duplicate;
}

bool Graph::connectControlEdge(std::shared_ptr<Node> from,
                               std::shared_ptr<Node> to, int branch) {
  if (!canConnectControl(from.get(), to.get(), branch)) {
    return false;
  }
  _control_edges.push_back(ControlConnection{
      from, to, branch, DefaultControlStrength(from.get(), to.get(),
                                               _control_edges)});
  _dirty = true;
  return true;
}

bool Graph::setControlStrength(const Node* from, const Node* to, int branch,
                               ControlStrength strength) {
  if (from == nullptr || to == nullptr || isRunning()) {
    return false;
  }
  if (IsWeakControlSource(from) && strength == ControlStrength::Strong) {
    return false;
  }
  const auto it = std::find_if(
      _control_edges.begin(), _control_edges.end(),
      [from, to, branch](const ControlConnection& edge) {
        return edge.from.get() == from && edge.to.get() == to &&
               edge.branch == branch;
      });
  if (it == _control_edges.end() || it->strength == strength) {
    return false;
  }
  it->strength = strength;
  _dirty = true;
  return true;
}

ControlJoinState Graph::controlJoinState(const Node* node) const {
  if (node == nullptr) {
    return ControlJoinState::None;
  }
  bool found = false;
  ControlStrength strength = ControlStrength::Strong;
  for (const ControlConnection& edge : _control_edges) {
    if (edge.to.get() != node) {
      continue;
    }
    if (!found) {
      strength = edge.strength;
      found = true;
    } else if (edge.strength != strength) {
      return ControlJoinState::Mixed;
    }
  }
  if (!found) {
    return ControlJoinState::None;
  }
  return strength == ControlStrength::Weak ? ControlJoinState::Any
                                           : ControlJoinState::All;
}

bool Graph::disconnectControl(std::shared_ptr<Node> from,
                              std::shared_ptr<Node> to) {
  if (from == nullptr || to == nullptr || isRunning() ||
      from->isConditionNode()) {
    return false;
  }
  return disconnectControl(Node::ExecOut{from.get(), kPlainControlBranch}, to);
}

bool Graph::disconnectControl(const Node::ExecOut& from,
                              std::shared_ptr<Node> to) {
  if (from.node == nullptr || to == nullptr || isRunning()) {
    return false;
  }
  const auto it = std::find_if(
      _control_edges.begin(), _control_edges.end(),
      [&](const ControlConnection& edge) {
        return edge.from.get() == from.node && edge.to == to &&
               edge.branch == from.branch;
      });
  if (it == _control_edges.end()) {
    return false;
  }
  _control_edges.erase(it);
  _dirty = true;
  return true;
}

bool Graph::setInputPresentation(std::shared_ptr<Node> node, unsigned int index,
                                 InputPresentation presentation) {
  if (node == nullptr || isRunning()) {
    return false;
  }
  // 先查露面策略再断边：被拒时不能把现有入边拆掉。
  if (presentation == InputPresentation::Property &&
      !node->allowsPropertyPresentation(index)) {
    return false;
  }
  if (presentation == InputPresentation::Property) {
    disconnectInputsTo(node, index);
    node->setInPortData(index, nullptr);
  }
  return node->setInputPresentation(index, presentation);
}

bool Graph::refreshPortTypes(std::shared_ptr<Node> node) {
  if (node == nullptr || isRunning()) {
    return false;
  }
  // 先记下旧输入类型，用来判断 Property 露面的绑定属性是否要重置。
  const unsigned int input_count = node->inputPortCount();
  std::vector<NodeDataType> previous_inputs;
  previous_inputs.reserve(input_count);
  for (unsigned int index = 0; index < input_count; ++index) {
    const Node::Port* port = node->inputPort(index);
    previous_inputs.push_back(port != nullptr ? port->data_type
                                              : NodeDataType{});
  }

  bool changed = node->refreshPortTypes();
  for (unsigned int index = 0; index < input_count; ++index) {
    const Node::Port* port = node->inputPort(index);
    if (port == nullptr || port->data_type.id == previous_inputs[index].id ||
        node->inputPresentation(index) != InputPresentation::Property) {
      continue;
    }
    if (auto property = node->inputProperty(index)) {
      property->value = node->defaultInputPropertyValue(index);
    }
  }

  // 收集不再兼容的边，再统一断开，避免遍历中改动链表。
  struct EdgeRef {
    std::shared_ptr<Node> from;
    unsigned int port_out;
    std::shared_ptr<Node> to;
    unsigned int port_in;
  };
  std::vector<EdgeRef> to_drop;
  for (const ConnectionInfo& conn : node->incoming()) {
    if (conn.adj == nullptr) {
      continue;
    }
    const Node::Port* out_port = conn.adj->outputPort(conn.port_out);
    const Node::Port* in_port = node->inputPort(conn.port_in);
    if (out_port != nullptr && in_port != nullptr &&
        !NodeDataTypeCompatible(out_port->data_type, in_port->data_type)) {
      to_drop.push_back({conn.adj, conn.port_out, node, conn.port_in});
    }
  }
  for (const ConnectionInfo& conn : node->outgoing()) {
    if (conn.adj == nullptr) {
      continue;
    }
    const Node::Port* out_port = node->outputPort(conn.port_out);
    const Node::Port* in_port = conn.adj->inputPort(conn.port_in);
    if (out_port != nullptr && in_port != nullptr &&
        !NodeDataTypeCompatible(out_port->data_type, in_port->data_type)) {
      to_drop.push_back({node, conn.port_out, conn.adj, conn.port_in});
    }
  }
  for (const EdgeRef& edge : to_drop) {
    const Node::Port* out_port = edge.from->outputPort(edge.port_out);
    const Node::Port* in_port = edge.to->inputPort(edge.port_in);
    TG_LOG_WARN(tg::LogCategory::Graph,
                "graph '{}': refreshPortTypes dropped edge {} -> {}", getName(),
                out_port != nullptr ? out_port->data_type.name : std::string(),
                in_port != nullptr ? in_port->data_type.name : std::string());
    disconnectPorts(edge.from, edge.port_out, edge.to, edge.port_in);
  }
  return changed || !to_drop.empty();
}

void Graph::buildControlPlan() {
  _control_plan = ControlPlan{};
  _control_plan.nodes = _nodes;
  _control_plan.control_edges.assign(_control_edges.begin(), _control_edges.end());
  for (const auto& node : _nodes) {
    if (node == nullptr) {
      continue;
    }
    // 预建空邻接，保证孤立节点也出现在计划里。
    _control_plan.successors[node.get()];
    _control_plan.predecessors[node.get()];
  }
  for (const ControlConnection& edge : _control_edges) {
    if (edge.from == nullptr || edge.to == nullptr) {
      continue;
    }
    _control_plan.successors[edge.from.get()].push_back(edge.to.get());
    _control_plan.predecessors[edge.to.get()].push_back(edge.from.get());
    if (edge.from->isConditionNode()) {
      auto& targets = _control_plan.conditions[edge.from.get()];
      if (edge.branch == kThenBranch) {
        targets.then_target = edge.to.get();
      } else if (edge.branch == kElseBranch) {
        targets.else_target = edge.to.get();
      }
    }
  }
}

void Graph::lower() {
  _taskflow.clear();

  std::unordered_map<const Node*, tf::Task> tasks;
  tasks.reserve(_control_plan.nodes.size());

  // 1. 每个节点一个 task；条件节点返回分支下标。纯数据源不建 task。
  for (const auto& node : _control_plan.nodes) {
    if (node == nullptr || node->isPureDataSource()) {
      continue;
    }
    tf::Task task;
    if (node->isStartNode()) {
      // Start 是唯一入口：多条出边时降成多条件任务，返回全部后继下标。
      std::size_t successor_count = 0;
      for (const ControlConnection& edge : _control_plan.control_edges) {
        if (edge.from != nullptr && edge.from.get() == node.get()) {
          ++successor_count;
        }
      }
      if (successor_count == 0) {
        task = _taskflow.emplace([node] {
          node->execute();
          if (node->_graph != nullptr) {
            node->_graph->publishOutputs(*node);
          }
        });
      } else {
        task = _taskflow.emplace([node, successor_count]() {
          node->execute();
          if (node->_graph != nullptr) {
            node->_graph->publishOutputs(*node);
          }
          tf::SmallVector<int> branches;
          for (std::size_t index = 0; index < successor_count; ++index) {
            branches.push_back(static_cast<int>(index));
          }
          return branches;
        });
      }
    } else if (node->isConditionNode()) {
      task = _taskflow.emplace([node]() -> int {
        node->execute();
        if (node->_graph != nullptr) {
          node->_graph->publishOutputs(*node);
        }
        return node->conditionIndex();
      });
    } else {
      task = _taskflow.emplace([node] {
        node->execute();
        if (node->_graph != nullptr) {
          node->_graph->publishOutputs(*node);
        }
      });
    }
    task.name(node->getName());
    tasks[node.get()] = task;
  }

  // 2. 条件分支：then=0、else=1 依次 precede；缺支放空任务占位，下标稳定。
  for (const auto& node : _control_plan.nodes) {
    if (node == nullptr || !node->isConditionNode()) {
      continue;
    }
    const auto found = _control_plan.conditions.find(node.get());
    for (int branch = kThenBranch; branch <= kElseBranch; ++branch) {
      const Node* target = nullptr;
      if (found != _control_plan.conditions.end()) {
        target = branch == kThenBranch ? found->second.then_target
                                       : found->second.else_target;
      }
      const auto target_it =
          target != nullptr ? tasks.find(target) : tasks.end();
      if (target_it != tasks.end()) {
        tasks[node.get()].precede(target_it->second);
      } else {
        tasks[node.get()].precede(
            _taskflow.emplace([] {}).name("branch-empty"));
      }
    }
  }

  // 3. 普通与 Start 控制边：按边强度 precede；普通弱边插隐藏 condition relay。
  for (const ControlConnection& edge : _control_plan.control_edges) {
    if (edge.from == nullptr || edge.to == nullptr ||
        edge.from->isConditionNode()) {
      continue;
    }
    const auto from_it = tasks.find(edge.from.get());
    const auto to_it = tasks.find(edge.to.get());
    if (from_it == tasks.end() || to_it == tasks.end()) {
      continue;
    }
    if (edge.from->isStartNode() || edge.strength == ControlStrength::Strong) {
      from_it->second.precede(to_it->second);
      continue;
    }
    // 普通节点的弱边：condition relay 返回 0，让 taskflow 把这条出边降成弱依赖。
    tf::Task relay = _taskflow.emplace([]() -> int { return 0; });
    relay.name("weak-relay");
    from_it->second.precede(relay);
    relay.precede(to_it->second);
  }

  // 4. 入口全部由显式 StartNode 提供，不再自动补隐藏的 control-entry。
  _dirty = false;
}

void Graph::ensureLowered() {
  if (!_dirty || isRunning()) {
    return;
  }
  buildControlPlan();
  lower();
}

const ControlPlan& Graph::controlPlan() {
  ensureLowered();
  return _control_plan;
}

void Graph::validateRun() {
  // 0. 纯数据源没有 task，不能出现在控制边任一端。
  for (const ControlConnection& edge : _control_edges) {
    if (edge.from == nullptr || edge.to == nullptr) {
      continue;
    }
    if (edge.from->isPureDataSource() || edge.to->isPureDataSource()) {
      throw tg::GraphError("graph '" + getName() + "': pure data source node '" +
                       (edge.from->isPureDataSource() ? edge.from->getName()
                                                      : edge.to->getName()) +
                       "' cannot have control edges");
    }
  }

  // 0.1 控制边强度：condition/Start 只能弱；同一目标必须全强或全弱。
  {
    std::unordered_map<const Node*, ControlStrength> target_strength;
    for (const ControlConnection& edge : _control_edges) {
      if (edge.from == nullptr || edge.to == nullptr) {
        continue;
      }
      if (IsWeakControlSource(edge.from.get()) &&
          edge.strength != ControlStrength::Weak) {
        throw tg::GraphError("graph '" + getName() + "': control edge from '" +
                         edge.from->getName() + "' to '" + edge.to->getName() +
                         "' must be Weak because its source is Start/condition");
      }
      const auto inserted =
          target_strength.emplace(edge.to.get(), edge.strength);
      if (!inserted.second && inserted.first->second != edge.strength) {
        throw tg::GraphError("graph '" + getName() +
                         "': mixed control strength on target '" +
                         edge.to->getName() +
                         "'; make all incoming control edges Strong or all Weak");
      }
    }
  }

  // 1. 纯普通控制环：去掉条件分支边后仍有环，taskflow 会永久挂起。
  {
    std::unordered_map<const Node*, int> color;
    for (const auto& node : _nodes) {
      if (node != nullptr) {
        color[node.get()] = 0;
      }
    }
    std::function<bool(const Node*)> visit = [&](const Node* current) -> bool {
      color[current] = 1;
      for (const ControlConnection& edge : _control_edges) {
        if (edge.from.get() != current || edge.to == nullptr ||
            edge.from->isConditionNode()) {
          continue;
        }
        const Node* const next = edge.to.get();
        const int next_color = color.count(next) ? color[next] : 0;
        if (next_color == 1) {
          return true;
        }
        if (next_color == 0 && visit(next)) {
          return true;
        }
      }
      color[current] = 2;
      return false;
    };
    for (const auto& node : _nodes) {
      if (node != nullptr && color[node.get()] == 0 && visit(node.get())) {
        throw tg::GraphError("graph '" + getName() +
                         "': control cycle without a condition branch");
      }
    }
  }

  // 2. 数据边两端必须有控制路径（含条件分支边）。
  std::unordered_map<const Node*, std::vector<const Node*>> successors;
  for (const ControlConnection& edge : _control_edges) {
    if (edge.from != nullptr && edge.to != nullptr) {
      successors[edge.from.get()].push_back(edge.to.get());
    }
  }
  for (const auto& node : _nodes) {
    // 纯数据源没有控制路径，它发出的数据边不参与这项检查。
    if (node == nullptr || node->isPureDataSource()) {
      continue;
    }
    for (const ConnectionInfo& edge : node->outgoing()) {
      if (edge.adj == nullptr) {
        continue;
      }
      // 从上游沿控制边能否到达下游。
      std::vector<const Node*> pending{node.get()};
      std::vector<const Node*> seen;
      bool found = false;
      while (!pending.empty() && !found) {
        const Node* const current = pending.back();
        pending.pop_back();
        if (current == edge.adj.get()) {
          found = true;
          break;
        }
        if (std::find(seen.begin(), seen.end(), current) != seen.end()) {
          continue;
        }
        seen.push_back(current);
        const auto next_it = successors.find(current);
        if (next_it == successors.end()) {
          continue;
        }
        for (const Node* const next : next_it->second) {
          pending.push_back(next);
        }
      }
      if (found) {
        continue;
      }
      const std::string out_port =
          PortLabel(node->outputPort(edge.port_out), edge.port_out);
      const std::string in_port =
          PortLabel(edge.adj->inputPort(edge.port_in), edge.port_in);
      throw tg::GraphError(
          "graph '" + getName() + "': data edge '" + node->getName() + "'." +
          out_port + " -> '" + edge.adj->getName() + "'." + in_port +
          " has no control path");
    }
  }

  // 2b. 变量节点：名字必须在表里，端口类型 id 必须与变量表一致；只读变量
  //     需要已解析的初值或至少一个写者。
  {
    std::unordered_map<std::string, bool> read_variables;
    std::unordered_map<std::string, bool> written_variables;
    for (const auto& node : _nodes) {
      if (node == nullptr) {
        continue;
      }
      const bool reader = node->isVariableReader();
      const bool writer = node->isVariableWriter();
      if (!reader && !writer) {
        continue;
      }
      const std::string variable_name = node->variableName();
      const GraphVariable* const variable = findGraphVariable(variable_name);
      if (variable == nullptr) {
        throw tg::GraphError("graph '" + getName() + "': node '" + node->getName() +
                         "' references undefined variable '" + variable_name +
                         "'");
      }
      if (reader) {
        read_variables[variable_name] = true;
        const NodeDataType output = node->fixedDataType(PortType::Out, 0);
        if (output.id != variable->type.id) {
          throw tg::GraphError("graph '" + getName() + "': variable node '" +
                           node->getName() + "' output type '" + output.id +
                           "' does not match variable '" + variable_name +
                           "' type '" + variable->type.id + "'");
        }
      }
      if (writer) {
        written_variables[variable_name] = true;
        const NodeDataType input = node->fixedDataType(PortType::In, 0);
        if (input.id != variable->type.id) {
          throw tg::GraphError("graph '" + getName() + "': variable node '" +
                           node->getName() + "' input type '" + input.id +
                           "' does not match variable '" + variable_name +
                           "' type '" + variable->type.id + "'");
        }
      }
    }
    for (const GraphVariable& variable : _variables) {
      const bool read = read_variables.count(variable.name) != 0;
      const bool written = written_variables.count(variable.name) != 0;
      // 只读变量在 run 前必须有值；有写者时由控制顺序在 run 中产出。
      if (read && !written && variable.initial_data == nullptr) {
        throw tg::GraphError("graph '" + getName() + "': read-only variable '" +
                         variable.name +
                         "' has no resolved initial value and no writer");
      }
    }
  }

  // 3. Start 入口：每张有可执行节点的图恰好一个 Start；Start 是唯一控制
  //    入口，所有可执行节点都要从它可达；每个环必须有来自环外的弱入口。
  {
    std::vector<const Node*> executable_nodes;
    std::vector<const Node*> start_nodes;
    for (const auto& node : _nodes) {
      if (node == nullptr) {
        continue;
      }
      if (!node->isPureDataSource()) {
        executable_nodes.push_back(node.get());
      }
      if (node->isStartNode()) {
        start_nodes.push_back(node.get());
      }
    }
    if (!executable_nodes.empty() && start_nodes.size() != 1) {
      throw tg::GraphError("graph '" + getName() +
                       "': requires exactly one Start node; found " +
                       std::to_string(start_nodes.size()));
    }
    if (start_nodes.empty()) {
      return;
    }

    const Node* const start = start_nodes.front();
    for (const ControlConnection& edge : _control_edges) {
      if (edge.from != nullptr && edge.to.get() == start) {
        throw tg::GraphError("graph '" + getName() + "': Start node '" +
                         start->getName() +
                         "' must have no incoming control edge");
      }
    }

    std::unordered_map<const Node*, std::vector<const Node*>> successors;
    for (const ControlConnection& edge : _control_edges) {
      if (edge.from != nullptr && edge.to != nullptr) {
        successors[edge.from.get()].push_back(edge.to.get());
      }
    }
    std::unordered_map<const Node*, bool> seen;
    std::vector<const Node*> pending{start};
    while (!pending.empty()) {
      const Node* const current = pending.back();
      pending.pop_back();
      if (seen[current]) {
        continue;
      }
      seen[current] = true;
      for (const Node* const next : successors[current]) {
        pending.push_back(next);
      }
    }
    std::string unreachable;
    for (const Node* const node : executable_nodes) {
      if (seen[node]) {
        continue;
      }
      if (!unreachable.empty()) {
        unreachable += ", ";
      }
      unreachable += node->getName();
    }
    if (!unreachable.empty()) {
      throw tg::GraphError("graph '" + getName() +
                       "': executable node(s) not reachable from Start: " +
                       unreachable);
    }

    const ControlSccs sccs = ComputeControlSccs(_nodes, _control_edges);

    // Start 后继只能是控制根或环头；环头允许同 SCC 的回边，不允许环外前驱抢跑。
    for (const ControlConnection& edge : _control_edges) {
      if (edge.from.get() != start || edge.to == nullptr) {
        continue;
      }
      const Node* const target = edge.to.get();
      const int target_component = sccs.component.at(target);
      for (const ControlConnection& predecessor : _control_edges) {
        if (predecessor.to.get() != target || predecessor.from == nullptr ||
            predecessor.from.get() == start) {
          continue;
        }
        if (sccs.component.at(predecessor.from.get()) != target_component) {
          throw tg::GraphError(
              "graph '" + getName() + "': Start successor '" +
              target->getName() + "' has control predecessor '" +
              predecessor.from->getName() + "' outside its cycle");
        }
      }
    }

    // 每个含环 SCC 至少要有一条环外弱边，才能从 Start 或条件分支进入。
    std::vector<bool> has_weak_entry(sccs.size.size(), false);
    for (const ControlConnection& edge : _control_edges) {
      if (edge.from == nullptr || edge.to == nullptr) {
        continue;
      }
      const int from_component = sccs.component.at(edge.from.get());
      const int to_component = sccs.component.at(edge.to.get());
      if (from_component != to_component &&
          edge.strength == ControlStrength::Weak) {
        has_weak_entry[to_component] = true;
      }
    }
    for (std::size_t component = 0; component < sccs.size.size(); ++component) {
      if (!sccs.cyclic[component] || has_weak_entry[component]) {
        continue;
      }
      std::string names;
      for (const auto& node : _nodes) {
        if (node == nullptr ||
            sccs.component.at(node.get()) != static_cast<int>(component)) {
          continue;
        }
        if (!names.empty()) {
          names += ", ";
        }
        names += node->getName();
      }
      throw tg::GraphError("graph '" + getName() + "': control cycle (" + names +
                       ") has no weak entry; connect Start or a condition "
                       "branch into the cycle");
    }

    CheckJoinSafety(_nodes, _control_edges, sccs, getName());
  }
}

void Graph::prepareRun() {
  if (isRunning()) {
    throw tg::GraphError("Graph is already running");
  }
  // 先校验再 lower：纯控制环不进入 taskflow。
  validateRun();
  ensureLowered();
  // 每次 run 都从变量表初值重建运行期存储，上一次 run 的写值不残留。
  initializeVariableStorage();
  for (const auto& node : _nodes) {
    if (node != nullptr) {
      node->onRunStart();
    }
  }
  beginRunPublication();
}

void Graph::beginRunPublication() {
  _last_run_ms.reset();
  _last_run_error.reset();
  std::unordered_map<Node*, std::vector<std::shared_ptr<NodeData>>> captured;
  for (const auto& node : _nodes) {
    if (node == nullptr) {
      continue;
    }
    captured[node.get()] = CaptureOutputs(*node);
  }
  {
    std::lock_guard<std::mutex> lock(_output_mutex);
    _published = std::move(captured);
  }
  // 置位之后 worker 才会被 run 拉起；置位前没有人读这张表。
  _running.store(true, std::memory_order_release);
}

void Graph::publishOutputs(Node& node) {
  if (!_running.load(std::memory_order_acquire)) {
    return;
  }
  auto outputs = CaptureOutputs(node);
  std::lock_guard<std::mutex> lock(_output_mutex);
  if (!_running.load(std::memory_order_relaxed)) {
    return;
  }
  _published[&node] = std::move(outputs);
}

void Graph::finishRunPublication() {
  _running.store(false, std::memory_order_release);
  std::lock_guard<std::mutex> lock(_output_mutex);
  _published.clear();
}

void Graph::recordRunResult(std::optional<double> milliseconds,
                            std::optional<std::string> error) {
  _last_run_ms = std::move(milliseconds);
  _last_run_error = std::move(error);
}

std::shared_ptr<NodeData> Graph::visibleOutput(Node& node,
                                               unsigned int index) const {
  if (_running.load(std::memory_order_acquire)) {
    std::lock_guard<std::mutex> lock(_output_mutex);
    const auto found = _published.find(&node);
    if (found == _published.end() || index >= found->second.size()) {
      return nullptr;
    }
    return found->second[index];
  }
  return node.getOutPortData(index);
}

std::string Graph::dump() {
  ensureLowered();
  return _taskflow.dump();
}
}  // namespace tg
