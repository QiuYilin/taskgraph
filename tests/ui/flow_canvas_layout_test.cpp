// ui test: nodes without saved positions are laid out in control-flow columns.
// Columns use the measured node width plus a UI-scaled gap, and rows stack
// without overlap. Back edges are handled by the layout, not by this test.

#include "FlowCanvasLayout.hpp"

#include <gtest/gtest.h>

#include <memory>
#include <string>

#include "taskgraph/Controller.hpp"
#include "taskgraph/Graph.hpp"
#include "taskgraph/Node.hpp"

namespace {

class LayoutTestNode : public tg::Node {
 public:
  static constexpr const char* kTypeId = "LayoutTestNode";

  LayoutTestNode() { setTypeId(kTypeId); }

  unsigned int nFixedPorts(tg::PortType) const override { return 0; }

  void onSetInPortData(unsigned int, std::shared_ptr<tg::NodeData>) override {}

  std::shared_ptr<tg::NodeData> getOutPortData(unsigned int) override {
    return nullptr;
  }
};

struct LayoutHarness {
  tg::Controller controller;
  std::shared_ptr<tg::Graph> graph = std::make_shared<tg::Graph>("Layout");

  LayoutHarness() {
    controller.registerNodeType<LayoutTestNode>();
    controller.addGraph(graph);
  }

  std::shared_ptr<tg::Node> AddNode(const std::string& name) {
    auto node = controller.createNode(LayoutTestNode::kTypeId);
    if (node == nullptr) {
      return nullptr;
    }
    graph->addNode(node);
    graph->renameNode(node, name);
    return node;
  }
};

constexpr float kScale = 2.0f;
constexpr float kWideWidth = 400.0f;
constexpr float kNarrowWidth = 240.0f;
constexpr float kNodeHeight = 160.0f;
constexpr float kRowGap = flow_canvas_layout::kRowGapEpx * kScale;
constexpr float kColumnGap = flow_canvas_layout::kColumnGapEpx * kScale;

ImVec2 SizeFor(const tg::Node& node) {
  if (node.getName() == "a") {
    return ImVec2(kWideWidth, kNodeHeight);
  }
  if (node.getName() == "c") {
    return ImVec2(kNarrowWidth, kNodeHeight);
  }
  return ImVec2(kWideWidth, kNodeHeight);
}

}  // namespace

TEST(FlowCanvasLayoutTest, ControlChainUsesDistinctColumns) {
  LayoutHarness harness;
  const auto a = harness.AddNode("a");
  const auto b = harness.AddNode("b");
  const auto c = harness.AddNode("c");
  ASSERT_NE(a, nullptr);
  ASSERT_NE(b, nullptr);
  ASSERT_NE(c, nullptr);
  ASSERT_TRUE(harness.graph->connectControl(a, b));
  ASSERT_TRUE(harness.graph->connectControl(b, c));

  flow_canvas_layout::PoseMap poses;
  ASSERT_TRUE(flow_canvas_layout::ArrangeGraph(*harness.graph, kScale, SizeFor,
                                               poses));
  ASSERT_EQ(poses.size(), 3U);

  const tg::NodePose& pose_a = poses.at(a.get());
  const tg::NodePose& pose_b = poses.at(b.get());
  const tg::NodePose& pose_c = poses.at(c.get());
  EXPECT_LT(pose_a.x, pose_b.x);
  EXPECT_LT(pose_b.x, pose_c.x);
  EXPECT_GE(pose_b.x - pose_a.x, kWideWidth + kColumnGap);
  EXPECT_GE(pose_c.x - pose_b.x, kWideWidth + kColumnGap);
  EXPECT_FLOAT_EQ(pose_a.y, pose_b.y);
  EXPECT_FLOAT_EQ(pose_b.y, pose_c.y);
}

TEST(FlowCanvasLayoutTest, UnconnectedNodeStacksBelowWithoutOverlap) {
  LayoutHarness harness;
  const auto a = harness.AddNode("a");
  const auto d = harness.AddNode("d");
  ASSERT_NE(a, nullptr);
  ASSERT_NE(d, nullptr);

  flow_canvas_layout::PoseMap poses;
  ASSERT_TRUE(flow_canvas_layout::ArrangeGraph(*harness.graph, kScale, SizeFor,
                                               poses));
  ASSERT_EQ(poses.size(), 2U);

  const tg::NodePose& pose_a = poses.at(a.get());
  const tg::NodePose& pose_d = poses.at(d.get());
  EXPECT_FLOAT_EQ(pose_a.x, pose_d.x);
  EXPECT_GE(pose_d.y - pose_a.y, kNodeHeight + kRowGap);
}

TEST(FlowCanvasLayoutTest, ControlCycleDoesNotCollapseColumns) {
  LayoutHarness harness;
  const auto a = harness.AddNode("a");
  const auto b = harness.AddNode("b");
  const auto c = harness.AddNode("c");
  ASSERT_NE(a, nullptr);
  ASSERT_NE(b, nullptr);
  ASSERT_NE(c, nullptr);
  ASSERT_TRUE(harness.graph->connectControl(a, b));
  ASSERT_TRUE(harness.graph->connectControl(b, c));
  ASSERT_TRUE(harness.graph->connectControl(c, b));

  flow_canvas_layout::PoseMap poses;
  ASSERT_TRUE(flow_canvas_layout::ArrangeGraph(*harness.graph, kScale, SizeFor,
                                               poses));
  ASSERT_EQ(poses.size(), 3U);
  EXPECT_LT(poses.at(a.get()).x, poses.at(b.get()).x);
  EXPECT_LT(poses.at(b.get()).x, poses.at(c.get()).x);
}
