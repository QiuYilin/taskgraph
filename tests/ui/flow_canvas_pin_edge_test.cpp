// ui test: every canvas node hugs its input / output pins to the content edges.
// Input pins (data + exec) hug the left content edge; output pins (data + exec)
// hug the right content edge. Branch / Start / ForLoop have no data
// output and must still hug the right edge; a long identifier that widens the
// title must keep output pins on the same right edge.

#include "Ui.hpp"

#include <gtest/gtest.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <imgui-node-editor/imgui_node_editor.h>

#include <memory>
#include <string>
#include <vector>

// Reuse the private -> public include from IdentityCanvas.hpp; Ui.hpp already
// opened the internal header.
#include <imgui-node-editor/imgui_node_editor_internal.h>

struct UiTestPeer {
  static void EnsureFlowEditor(Ui& ui) { ui.EnsureFlowEditor(); }
  static void ShowFlowCanvas(Ui& ui) { ui.ShowFlowCanvas(); }
  static int& SelectedGraphIndex(Ui& ui) {
    return ui._focus.selected_graph_index();
  }
  static void SetShowPortTypeNames(Ui& ui, bool show) {
    ui._show_port_type_names = show;
  }
  static ax::NodeEditor::EditorContext* Editor(Ui& ui) { return ui._editor; }
  static void SelectNodeInCanvas(Ui& ui, tg::Node* node) {
    ax::NodeEditor::EditorContext* const previous =
        ax::NodeEditor::GetCurrentEditor();
    ax::NodeEditor::SetCurrentEditor(ui._editor);
    ax::NodeEditor::ClearSelection();
    ax::NodeEditor::SelectNode(ax::NodeEditor::NodeId(node), false);
    ax::NodeEditor::SetCurrentEditor(previous);
  }
  static void ClearNodeSelection(Ui& ui) { ui._focus.ClearNodeSelection(); }
  static tg::Node* SelectedNode(Ui& ui) { return ui._focus.selected_node(); }
};

namespace {

constexpr float kViewportWidth = 1400.0f;
constexpr float kViewportHeight = 1000.0f;
// Node and pin bounds go through ImFloor; 1.5px absorbs the rounding.
constexpr float kPinEdgeTolerancePx = 1.5f;
constexpr int kSettleFrames = 3;
constexpr char kLongNodeName[] = "EdgeTestNodeWithAVeryLongIdentifier";

// 2 data inputs + 1 data output, plus the usual exec input / output of a
// non-start node. Show Type Names adds a wider type-name line per port.
class EdgeTestNode : public tg::Node {
 public:
  static constexpr const char* kTypeId = "EdgeTestNode";
  static constexpr unsigned int kInputCount = 2;
  static constexpr unsigned int kOutputCount = 1;

  EdgeTestNode() { setTypeId(kTypeId); }

  unsigned int nFixedPorts(tg::PortType port_type) const override {
    return port_type == tg::PortType::In ? kInputCount : kOutputCount;
  }

  tg::NodeDataType fixedDataType(tg::PortType, unsigned int) const override {
    return tg::NodeDataType{"IntData", "Int"};
  }

  const char* fixedPortId(tg::PortType port_type,
                          unsigned int index) const override {
    if (port_type == tg::PortType::In) {
      return index == 0 ? "a" : "b";
    }
    return "out";
  }

  const char* fixedPortCaption(tg::PortType port_type,
                               unsigned int index) const override {
    return fixedPortId(port_type, index);
  }

  void onSetInPortData(unsigned int, std::shared_ptr<tg::NodeData>) override {}

  std::shared_ptr<tg::NodeData> getOutPortData(unsigned int) override {
    return nullptr;
  }
};

struct ScopedImGui {
  ScopedImGui() {
    previous = ImGui::GetCurrentContext();
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(kViewportWidth, kViewportHeight);
    io.DeltaTime = 1.0f / 60.0f;
    // No renderer: declare dynamic font textures so NewFrame does not require
    // a prebuilt atlas.
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.Fonts->AddFontDefault();
    // Do not write imgui.ini into the repository root.
    io.IniFilename = nullptr;
  }
  ~ScopedImGui() {
    ImGui::DestroyContext();
    if (previous != nullptr) {
      ImGui::SetCurrentContext(previous);
    }
  }
  ImGuiContext* previous = nullptr;
};

struct FlowCanvasHarness {
  ScopedImGui imgui;
  tg::Controller controller;
  std::shared_ptr<tg::Graph> graph;
  std::unique_ptr<Ui> ui;

  FlowCanvasHarness() {
    controller.registerNodeType<EdgeTestNode>();
    controller.registerNodeType<tg::BranchNode>();
    controller.registerNodeType<tg::StartNode>();
    controller.registerNodeType<tg::ForLoopNode>();
    controller.registerNodeType<tg::WhileLoopNode>();
    graph = std::make_shared<tg::Graph>("Pins");
    controller.addGraph(graph);
    ui = std::make_unique<Ui>(controller);
    UiTestPeer::SelectedGraphIndex(*ui) = 0;
    UiTestPeer::EnsureFlowEditor(*ui);
  }

  std::shared_ptr<tg::Node> AddNode(const std::string& type_id) {
    auto node = controller.createNode(type_id);
    if (node != nullptr) {
      graph->addNode(node);
    }
    return node;
  }

  void SetShowTypeNames(bool show) {
    UiTestPeer::SetShowPortTypeNames(*ui, show);
  }

  void Pump() {
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(-100.0f, -100.0f);
    ImGui::NewFrame();
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(kViewportWidth, kViewportHeight),
                             ImGuiCond_Always);
    ImGui::Begin("Host", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                     ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar |
                     ImGuiWindowFlags_NoScrollWithMouse);
    UiTestPeer::ShowFlowCanvas(*ui);
    ImGui::End();
    ImGui::EndFrame();
  }
};

// Walk the node pin list: inputs hug the left content edge, outputs hug the
// right content edge, and pins of the same kind share x.
void ExpectPinsAligned(ax::NodeEditor::EditorContext* editor,
                       const std::shared_ptr<tg::Node>& node,
                       int expected_inputs, int expected_outputs) {
  auto* detail = reinterpret_cast<ax::NodeEditor::Detail::EditorContext*>(
      editor);
  ax::NodeEditor::Detail::Node* detail_node =
      detail->FindNode(ax::NodeEditor::NodeId(node.get()));
  ASSERT_NE(detail_node, nullptr) << node->getName();
  const ax::NodeEditor::Style& style = detail->GetStyle();
  const float left_content_edge =
      detail_node->m_Bounds.Min.x + style.NodePadding.x;
  const float right_content_edge =
      detail_node->m_Bounds.Max.x - style.NodePadding.z;

  int inputs = 0;
  int outputs = 0;
  bool have_input_x = false;
  bool have_output_x = false;
  float input_x = 0.0f;
  float output_x = 0.0f;
  for (auto* pin = detail_node->m_LastPin; pin != nullptr;
       pin = pin->m_PreviousPin) {
    // Skip pins left over from the previous frame; they are not drawn.
    if (!pin->m_IsLive) {
      continue;
    }
    if (pin->m_Kind == ax::NodeEditor::PinKind::Input) {
      ++inputs;
      EXPECT_NEAR(pin->m_Bounds.Min.x, left_content_edge,
                  kPinEdgeTolerancePx)
          << node->getName() << " input pin should hug the left content edge";
      if (!have_input_x) {
        input_x = pin->m_Bounds.Min.x;
        have_input_x = true;
      } else {
        EXPECT_NEAR(pin->m_Bounds.Min.x, input_x, kPinEdgeTolerancePx)
            << node->getName() << " input pins should share the left edge";
      }
    } else {
      ++outputs;
      EXPECT_NEAR(pin->m_Bounds.Max.x, right_content_edge,
                  kPinEdgeTolerancePx)
          << node->getName() << " output pin should hug the right content edge";
      if (!have_output_x) {
        output_x = pin->m_Bounds.Max.x;
        have_output_x = true;
      } else {
        EXPECT_NEAR(pin->m_Bounds.Max.x, output_x, kPinEdgeTolerancePx)
            << node->getName() << " output pins should share the right edge";
      }
    }
  }
  EXPECT_EQ(inputs, expected_inputs) << node->getName() << " input pin count";
  EXPECT_EQ(outputs, expected_outputs) << node->getName() << " output pin count";
}

struct PinNodes {
  std::shared_ptr<tg::Node> regular;
  std::shared_ptr<tg::Node> long_name;
  std::shared_ptr<tg::Node> condition;
  std::shared_ptr<tg::Node> start;
  std::shared_ptr<tg::Node> for_loop;
  std::shared_ptr<tg::Node> while_loop;
};

PinNodes AddPinNodes(FlowCanvasHarness& harness) {
  PinNodes nodes;
  nodes.regular = harness.AddNode(EdgeTestNode::kTypeId);
  nodes.long_name = harness.AddNode(EdgeTestNode::kTypeId);
  nodes.condition = harness.AddNode(tg::BranchNode::kTypeId);
  nodes.start = harness.AddNode(tg::StartNode::kTypeId);
  nodes.for_loop = harness.AddNode(tg::ForLoopNode::kTypeId);
  nodes.while_loop = harness.AddNode(tg::WhileLoopNode::kTypeId);
  if (nodes.long_name != nullptr) {
    harness.graph->renameNode(nodes.long_name, kLongNodeName);
  }
  return nodes;
}

void ExpectAllPinsAligned(FlowCanvasHarness& harness, const PinNodes& nodes) {
  ax::NodeEditor::EditorContext* editor = UiTestPeer::Editor(*harness.ui);
  ASSERT_NE(editor, nullptr);
  // Regular node: exec input + 2 data inputs; exec output + 1 data output.
  ExpectPinsAligned(editor, nodes.regular, 3, 2);
  ExpectPinsAligned(editor, nodes.long_name, 3, 2);
  // Branch: exec input + predicate input; then / else exec outputs.
  ExpectPinsAligned(editor, nodes.condition, 2, 2);
  // Start: no input; a single plain exec output.
  ExpectPinsAligned(editor, nodes.start, 0, 1);
  // ForLoop: only the exec input; Loop Body / Completed exec outputs.
  ExpectPinsAligned(editor, nodes.for_loop, 1, 2);
  // WhileLoop: exec input + condition input; Loop Body / Completed outputs.
  ExpectPinsAligned(editor, nodes.while_loop, 2, 2);
}

}  // namespace

TEST(FlowCanvasPinEdgeTest, PinsHugContentEdgesWithoutTypeNames) {
  FlowCanvasHarness harness;
  const PinNodes nodes = AddPinNodes(harness);
  ASSERT_NE(nodes.regular, nullptr);
  ASSERT_NE(nodes.long_name, nullptr);
  ASSERT_EQ(nodes.long_name->getName(), kLongNodeName);
  ASSERT_NE(nodes.condition, nullptr);
  ASSERT_NE(nodes.start, nullptr);
  ASSERT_NE(nodes.for_loop, nullptr);
  ASSERT_NE(nodes.while_loop, nullptr);

  harness.SetShowTypeNames(false);
  for (int frame = 0; frame < kSettleFrames; ++frame) {
    harness.Pump();
  }
  ExpectAllPinsAligned(harness, nodes);
}

TEST(FlowCanvasPinEdgeTest, PinsHugContentEdgesWithTypeNames) {
  FlowCanvasHarness harness;
  const PinNodes nodes = AddPinNodes(harness);
  ASSERT_NE(nodes.regular, nullptr);
  ASSERT_NE(nodes.long_name, nullptr);
  ASSERT_EQ(nodes.long_name->getName(), kLongNodeName);
  ASSERT_NE(nodes.condition, nullptr);
  ASSERT_NE(nodes.start, nullptr);
  ASSERT_NE(nodes.for_loop, nullptr);
  ASSERT_NE(nodes.while_loop, nullptr);

  // Show Type Names adds a wider type-name line, so the right edge must follow.
  harness.SetShowTypeNames(true);
  for (int frame = 0; frame < kSettleFrames; ++frame) {
    harness.Pump();
  }
  ExpectAllPinsAligned(harness, nodes);
}

TEST(FlowCanvasSelection, GraphClearDropsCanvasNodeSelection) {
  FlowCanvasHarness harness;
  const auto node = harness.AddNode(EdgeTestNode::kTypeId);
  ASSERT_NE(node, nullptr);
  for (int frame = 0; frame < kSettleFrames; ++frame) {
    harness.Pump();
  }

  UiTestPeer::SelectNodeInCanvas(*harness.ui, node.get());
  harness.Pump();
  ASSERT_EQ(UiTestPeer::SelectedNode(*harness.ui), node.get())
      << "画布选中应写回节点";

  UiTestPeer::ClearNodeSelection(*harness.ui);
  harness.Pump();
  EXPECT_EQ(UiTestPeer::SelectedNode(*harness.ui), nullptr)
      << "清节点选中后画布不能把旧节点写回来";
}

TEST(FlowCanvasLayoutTest, NodesWithoutPositionsDoNotOverlap) {
  FlowCanvasHarness harness;
  const PinNodes added = AddPinNodes(harness);
  const std::vector<std::shared_ptr<tg::Node>> nodes{
      added.regular, added.long_name, added.condition, added.start,
      added.for_loop, added.while_loop};
  for (const auto& node : nodes) {
    ASSERT_NE(node, nullptr);
  }
  for (int frame = 0; frame < kSettleFrames; ++frame) {
    harness.Pump();
  }

  ax::NodeEditor::EditorContext* const editor = UiTestPeer::Editor(*harness.ui);
  ASSERT_NE(editor, nullptr);
  ax::NodeEditor::EditorContext* const previous =
      ax::NodeEditor::GetCurrentEditor();
  ax::NodeEditor::SetCurrentEditor(editor);
  std::vector<ImRect> bounds;
  for (const auto& node : nodes) {
    const auto id = ax::NodeEditor::NodeId(node.get());
    const ImVec2 position = ax::NodeEditor::GetNodePosition(id);
    const ImVec2 size = ax::NodeEditor::GetNodeSize(id);
    bounds.push_back(ImRect(position, ImVec2(position.x + size.x,
                                             position.y + size.y)));
  }
  ax::NodeEditor::SetCurrentEditor(previous);

  for (size_t i = 0; i < bounds.size(); ++i) {
    for (size_t j = i + 1; j < bounds.size(); ++j) {
      const bool overlaps = bounds[i].Overlaps(bounds[j]);
      EXPECT_FALSE(overlaps) << nodes[i]->getName() << " overlaps "
                             << nodes[j]->getName();
    }
  }
}
