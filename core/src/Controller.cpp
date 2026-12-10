#include "taskgraph/Controller.hpp"

#include <algorithm>
#include <chrono>
#include <exception>
#include <future>
#include <optional>
#include <utility>

#include "taskgraph/Error.hpp"
#include "taskgraph/Log.hpp"
#include "taskgraph/ProjectIo.hpp"

namespace {

constexpr const char* kGraphAlreadyRunning = "Graph is already running";
constexpr const char* kNonStandardRunError =
    "graph run failed with a non-standard exception";

}  // namespace

namespace tg {
Controller::Controller() = default;

Controller::~Controller() {
  // 成员图还在。先等 worker 离开 publishOutputs，再析构成员。
  for (InFlightRun& flight : _inflight) {
    if (flight.future.valid()) {
      flight.future.wait();
    }
  }
}

void Controller::run(tg::Graph& graph) {
  if (graph.isRunning()) {
    throw GraphError(kGraphAlreadyRunning);
  }
  const bool log_graph = logEnabled(LogLevel::Info, LogCategory::Graph);
  const bool log_timing = logEnabled(LogLevel::Info, LogCategory::Timing);
  const bool log_dump = logEnabled(LogLevel::Debug, LogCategory::Graph);
  if (log_graph) {
    TG_LOG_INFO(LogCategory::Graph, "graph '{}': start ({} nodes)",
                graph.getName(), graph.getNodes().size());
  }
  if (log_dump) {
    try {
      TG_LOG_DEBUG(LogCategory::Graph, "graph '{}': {}", graph.getName(),
                   graph.dump());
    } catch (...) {
      // dump 失败只丢日志，不影响运行。
    }
  }
  // 总耗时始终测一次；是否写 Timing 日志由配置决定。
  _last_run_ms.reset();
  const auto start = std::chrono::steady_clock::now();
  try {
    // lower + 校验 + onRunStart + 发布快照；失败在此抛出，未进入运行。
    graph.prepareRun();
    _executor.run(graph._taskflow).get();
  } catch (const std::exception& error) {
    if (graph.isRunning()) {
      graph.finishRunPublication();
    }
    TG_LOG_ERROR(LogCategory::Graph, "graph '{}': failed: {}",
                 graph.getName(), error.what());
    throw;
  } catch (...) {
    if (graph.isRunning()) {
      graph.finishRunPublication();
    }
    TG_LOG_ERROR(LogCategory::Graph, "graph '{}': failed: unknown exception",
                 graph.getName());
    throw;
  }
  graph.finishRunPublication();
  const auto elapsed = std::chrono::steady_clock::now() - start;
  const double milliseconds =
      std::chrono::duration<double, std::milli>(elapsed).count();
  _last_run_ms = milliseconds;
  if (log_timing) {
    TG_LOG_INFO(LogCategory::Timing, "graph '{}': took {:.3f} ms",
                graph.getName(), milliseconds);
  }
  if (log_graph) {
    TG_LOG_INFO(LogCategory::Graph, "graph '{}': end", graph.getName());
  }
}

std::optional<std::string> Controller::tryRun(tg::Graph& graph) {
  try {
    run(graph);
    return std::nullopt;
  } catch (const std::exception& error) {
    return error.what();
  } catch (...) {
    return kNonStandardRunError;
  }
}

bool Controller::startRun(tg::Graph& graph) {
  if (graph.isRunning()) {
    return false;
  }
  if (logEnabled(LogLevel::Info, LogCategory::Graph)) {
    TG_LOG_INFO(LogCategory::Graph, "graph '{}': start ({} nodes)",
                graph.getName(), graph.getNodes().size());
  }
  // prepareRun 同时完成 lower、运行前校验与发布快照；校验失败直接记错误。
  try {
    graph.prepareRun();
  } catch (const std::exception& error) {
    graph.recordRunResult(std::nullopt, error.what());
    graph.finishRunPublication();
    TG_LOG_ERROR(LogCategory::Graph, "graph '{}': failed: {}",
                 graph.getName(), error.what());
    return false;
  } catch (...) {
    graph.recordRunResult(std::nullopt, kNonStandardRunError);
    graph.finishRunPublication();
    TG_LOG_ERROR(LogCategory::Graph, "graph '{}': failed: unknown exception",
                 graph.getName());
    return false;
  }
  InFlightRun flight;
  flight.graph = &graph;
  flight.started = std::chrono::steady_clock::now();
  try {
    flight.future = _executor.run(graph._taskflow);
  } catch (const std::exception& error) {
    graph.recordRunResult(std::nullopt, error.what());
    graph.finishRunPublication();
    return false;
  } catch (...) {
    graph.recordRunResult(std::nullopt, kNonStandardRunError);
    graph.finishRunPublication();
    return false;
  }
  _inflight.push_back(std::move(flight));
  return true;
}

std::vector<FinishedGraphRun> Controller::pollRuns() {
  std::vector<FinishedGraphRun> finished;
  for (auto flight = _inflight.begin(); flight != _inflight.end();) {
    if (!flight->future.valid() ||
        flight->future.wait_for(std::chrono::seconds(0)) !=
            std::future_status::ready) {
      ++flight;
      continue;
    }
    FinishedGraphRun result;
    result.graph = flight->graph;
    try {
      flight->future.get();
    } catch (const std::exception& error) {
      result.error = error.what();
    } catch (...) {
      result.error = kNonStandardRunError;
    }
    const auto elapsed = std::chrono::steady_clock::now() - flight->started;
    if (!result.error.has_value()) {
      result.milliseconds =
          std::chrono::duration<double, std::milli>(elapsed).count();
      _last_run_ms = result.milliseconds;
    }
    if (result.graph != nullptr) {
      if (result.error.has_value()) {
        TG_LOG_ERROR(LogCategory::Graph, "graph '{}': failed: {}",
                     result.graph->getName(), *result.error);
        result.graph->recordRunResult(std::nullopt, result.error);
      } else {
        result.graph->recordRunResult(result.milliseconds, std::nullopt);
        if (logEnabled(LogLevel::Info, LogCategory::Timing)) {
          TG_LOG_INFO(LogCategory::Timing, "graph '{}': took {:.3f} ms",
                      result.graph->getName(), *result.milliseconds);
        }
        if (logEnabled(LogLevel::Info, LogCategory::Graph)) {
          TG_LOG_INFO(LogCategory::Graph, "graph '{}': end",
                      result.graph->getName());
        }
      }
      result.graph->finishRunPublication();
    }
    finished.push_back(std::move(result));
    flight = _inflight.erase(flight);
  }
  return finished;
}

bool Controller::hasRunningGraph() const {
  for (const InFlightRun& flight : _inflight) {
    if (flight.graph != nullptr && flight.graph->isRunning()) {
      return true;
    }
  }
  return false;
}

void Controller::addGraph(std::shared_ptr<Graph> graph) {
  _graphs.push_back(graph);
  _dirty = true;
}

void Controller::removeGraph(std::shared_ptr<Graph> graph) {
  if (graph != nullptr && graph->isRunning()) {
    return;
  }
  _graphs.erase(std::remove(_graphs.begin(), _graphs.end(), graph),
                _graphs.end());
  _dirty = true;
}

void Controller::clearGraphs() {
  // 正在跑的图留在列表里，避免 future 指向已经销毁的 taskflow。
  _graphs.erase(std::remove_if(_graphs.begin(), _graphs.end(),
                               [](const std::shared_ptr<Graph>& graph) {
                                 return graph == nullptr || !graph->isRunning();
                               }),
                _graphs.end());
  _dirty = true;
}

const std::vector<std::shared_ptr<Graph>>& Controller::getGraphs() const {
  return _graphs;
}

void Controller::registerNodeType(std::string type_id, NodeFactory factory,
                                  std::string caption, std::string category,
                                  NodeTypeText text) {
  _node_registry.add(std::move(type_id), std::move(factory),
                     std::move(caption), std::move(category), std::move(text));
}

bool Controller::hasNodeType(const std::string& type_id) const {
  return _node_registry.contains(type_id);
}

std::shared_ptr<Node> Controller::createNode(
    const std::string& type_id) const {
  auto node = _node_registry.create(type_id);
  // kind 以注册表的 type_id 为准；identifier 由入图时按图内唯一生成。
  if (node != nullptr) {
    node->setTypeId(type_id);
  }
  return node;
}

const std::vector<NodeTypeInfo>& Controller::nodeTypes() const {
  return _node_registry.types();
}

void Controller::registerVariableType(VariableTypeInfo info) {
  if (info.type.id.empty()) {
    return;
  }
  for (VariableTypeInfo& existing : _variable_types) {
    // 同 id 覆盖，保留首次登记的位置。
    if (existing.type.id == info.type.id) {
      existing = std::move(info);
      return;
    }
  }
  _variable_types.push_back(std::move(info));
}

const VariableTypeInfo* Controller::variableType(
    const std::string& type_id) const {
  for (const VariableTypeInfo& info : _variable_types) {
    if (info.type.id == type_id) {
      return &info;
    }
  }
  return nullptr;
}

bool Controller::newProject(const std::filesystem::path& root,
                            std::string project_name) {
  if (root.empty() || hasRunningGraph()) {
    return false;
  }
  if (project_name.empty()) {
    project_name = root.filename().string();
  }
  if (!ProjectIo::createEmpty(root, project_name)) {
    return false;
  }
  clearGraphs();
  _project_root = root;
  _project_name = std::move(project_name);
  _dirty = false;
  return true;
}

bool Controller::openProject(const std::filesystem::path& root,
                             const NodePoseSetter& pose_setter) {
  if (root.empty() || hasRunningGraph()) {
    return false;
  }
  std::string name;
  bool migrated = false;
  if (!ProjectIo::load(*this, root, name, pose_setter, &migrated)) {
    return false;
  }
  _project_root = root;
  _project_name = std::move(name);
  // v1 载入或名称去重后需重新保存为 v2，保持 dirty。
  _dirty = migrated;
  return true;
}

bool Controller::saveProject(const NodePoseGetter& pose_getter) {
  if (!hasProjectRoot()) {
    return false;
  }
  if (!ProjectIo::save(*this, _project_root, _project_name, pose_getter)) {
    return false;
  }
  _dirty = false;
  return true;
}

bool Controller::saveProjectAs(const std::filesystem::path& root,
                               const NodePoseGetter& pose_getter) {
  if (root.empty()) {
    return false;
  }
  if (_project_name.empty() || _project_name == "Untitled") {
    _project_name = root.filename().string();
  }
  if (!ProjectIo::save(*this, root, _project_name, pose_getter)) {
    return false;
  }
  _project_root = root;
  _dirty = false;
  return true;
}

std::string Controller::toProjectPathString(
    const std::string& path_or_text) const {
  return ProjectIo::toProjectRelative(_project_root, path_or_text);
}

std::string Controller::fromProjectPathString(
    const std::string& path_or_text) const {
  return ProjectIo::fromProjectRelative(_project_root, path_or_text);
}
}  // namespace tg
