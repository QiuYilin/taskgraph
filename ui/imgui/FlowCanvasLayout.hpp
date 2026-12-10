#pragma once

#include <algorithm>
#include <functional>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include <imgui.h>

#include "taskgraph/Graph.hpp"
#include "taskgraph/ProjectFormat.hpp"

// 画布节点自动排版：按控制边分层，列宽/行高用实测节点尺寸，间距乘 UiScale。

namespace flow_canvas_layout {

inline constexpr float kColumnGapEpx = 72.0f;
inline constexpr float kRowGapEpx = 56.0f;
inline constexpr float kMarginEpx = 48.0f;

using NodeSizeFn = std::function<ImVec2(const tg::Node&)>;
using PoseMap = std::unordered_map<tg::Node*, tg::NodePose>;

// 空白工程或旧工程没有存坐标时用：控制边定列，数据源贴近首个消费者，终点放最右列。
inline bool ArrangeGraph(const tg::Graph& graph, float ui_scale,
                         const NodeSizeFn& size_of, PoseMap& out_poses) {
  const auto& nodes = graph.getNodes();
  if (nodes.empty()) {
    return false;
  }
  const int count = static_cast<int>(nodes.size());
  std::unordered_map<const tg::Node*, int> index;
  index.reserve(nodes.size());
  std::vector<ImVec2> sizes(nodes.size());
  for (int i = 0; i < count; ++i) {
    const tg::Node* node = nodes[i].get();
    if (node == nullptr) {
      return false;
    }
    index[node] = i;
    const ImVec2 size = size_of(*node);
    // 节点还没画过时尺寸为 0，等下一帧再排。
    if (size.x <= 0.0f || size.y <= 0.0f) {
      return false;
    }
    sizes[i] = size;
  }

  std::vector<std::vector<int>> control_preds(count);
  std::vector<std::vector<int>> control_succs(count);
  for (const tg::ControlConnection& edge : graph.controlEdges()) {
    if (edge.from == nullptr || edge.to == nullptr) {
      continue;
    }
    const auto from = index.find(edge.from.get());
    const auto to = index.find(edge.to.get());
    if (from == index.end() || to == index.end()) {
      continue;
    }
    control_preds[to->second].push_back(from->second);
    control_succs[from->second].push_back(to->second);
  }
  for (auto& preds : control_preds) {
    std::sort(preds.begin(), preds.end());
    preds.erase(std::unique(preds.begin(), preds.end()), preds.end());
  }
  for (auto& succs : control_succs) {
    std::sort(succs.begin(), succs.end());
    succs.erase(std::unique(succs.begin(), succs.end()), succs.end());
  }

  // 回边（while/for 的循环体回指）不参与分层，否则控制图有环。
  const auto edge_key = [](int from, int to) {
    return (static_cast<unsigned long long>(from) << 32) |
           static_cast<unsigned int>(to);
  };
  std::vector<int> state(count, 0);
  std::unordered_set<unsigned long long> back_edges;
  std::function<void(int)> mark_back_edges = [&](int node) {
    state[node] = 1;
    for (int succ : control_succs[node]) {
      // 指回 DFS 栈里的祖先就是回边。
      if (state[succ] == 1) {
        back_edges.insert(edge_key(node, succ));
      } else if (state[succ] == 0) {
        mark_back_edges(succ);
      }
    }
    state[node] = 2;
  };
  for (int i = 0; i < count; ++i) {
    if (state[i] == 0) {
      mark_back_edges(i);
    }
  }

  std::vector<int> indegree(count, 0);
  for (int node = 0; node < count; ++node) {
    for (int pred : control_preds[node]) {
      if (back_edges.count(edge_key(pred, node)) == 0) {
        ++indegree[node];
      }
    }
  }
  std::vector<int> layer(count, 0);
  std::vector<int> ready;
  for (int i = 0; i < count; ++i) {
    if (indegree[i] == 0) {
      ready.push_back(i);
    }
  }
  int processed = 0;
  for (size_t head = 0; head < ready.size(); ++head) {
    const int node = ready[head];
    ++processed;
    for (int succ : control_succs[node]) {
      if (back_edges.count(edge_key(node, succ)) != 0) {
        continue;
      }
      layer[succ] = (std::max)(layer[succ], layer[node] + 1);
      if (--indegree[succ] == 0) {
        ready.push_back(succ);
      }
    }
  }
  if (processed != count) {
    return false;
  }

  const int max_layer = *std::max_element(layer.begin(), layer.end());
  std::vector<int> control_in(count, 0);
  std::vector<int> control_out(count, 0);
  std::vector<int> data_in(count, 0);
  std::vector<int> data_out(count, 0);
  for (int i = 0; i < count; ++i) {
    control_in[i] = static_cast<int>(control_preds[i].size());
    control_out[i] = static_cast<int>(control_succs[i].size());
    data_in[i] = static_cast<int>(nodes[i]->incoming().size());
    data_out[i] = static_cast<int>(nodes[i]->outgoing().size());
  }
  // 只有一个出口的终点放在最右列。
  for (int i = 0; i < count; ++i) {
    if (control_out[i] == 0 && data_out[i] == 0 &&
        control_in[i] + data_in[i] > 0) {
      layer[i] = max_layer;
    }
  }
  // 纯数据源（变量读取之类）贴近首个消费者，避免横穿整张图。
  constexpr int kNoSuccessor = (std::numeric_limits<int>::max)();
  for (int round = 0; round < count; ++round) {
    bool changed = false;
    for (int i = 0; i < count; ++i) {
      if (control_in[i] != 0 || control_out[i] != 0 || data_out[i] == 0) {
        continue;
      }
      int first_consumer_layer = kNoSuccessor;
      for (const tg::ConnectionInfo& edge : nodes[i]->outgoing()) {
        const auto consumer = index.find(edge.adj.get());
        if (consumer != index.end()) {
          first_consumer_layer =
              (std::min)(first_consumer_layer, layer[consumer->second]);
        }
      }
      if (first_consumer_layer != kNoSuccessor) {
        const int next = (std::max)(0, first_consumer_layer - 1);
        if (next != layer[i]) {
          layer[i] = next;
          changed = true;
        }
      }
    }
    if (!changed) {
      break;
    }
  }

  std::vector<std::vector<int>> columns(max_layer + 1);
  for (int i = 0; i < count; ++i) {
    columns[layer[i]].push_back(i);
  }
  std::vector<float> column_width(columns.size(), 0.0f);
  size_t row_count = 0;
  for (size_t column = 0; column < columns.size(); ++column) {
    row_count = (std::max)(row_count, columns[column].size());
    for (int node : columns[column]) {
      column_width[column] =
          (std::max)(column_width[column], sizes[node].x);
    }
  }
  std::vector<float> row_height(row_count, 0.0f);
  for (const auto& column : columns) {
    for (size_t row = 0; row < column.size(); ++row) {
      row_height[row] = (std::max)(row_height[row], sizes[column[row]].y);
    }
  }

  const float scale = ui_scale > 0.0f ? ui_scale : 1.0f;
  const float column_gap = kColumnGapEpx * scale;
  const float row_gap = kRowGapEpx * scale;
  std::vector<float> column_x(columns.size(), 0.0f);
  float x = kMarginEpx * scale;
  for (size_t column = 0; column < columns.size(); ++column) {
    column_x[column] = x;
    x += column_width[column] + column_gap;
  }
  std::vector<float> row_y(row_count, 0.0f);
  float y = kMarginEpx * scale;
  for (size_t row = 0; row < row_count; ++row) {
    row_y[row] = y;
    y += row_height[row] + row_gap;
  }

  out_poses.clear();
  for (size_t column = 0; column < columns.size(); ++column) {
    for (size_t row = 0; row < columns[column].size(); ++row) {
      tg::Node* const node = nodes[columns[column][row]].get();
      out_poses[node] = tg::NodePose{column_x[column], row_y[row]};
    }
  }
  return true;
}

}  // namespace flow_canvas_layout
