// ui test: entry, condition and variable nodes get role-specific chrome.
// Start and condition nodes use the control edge color and squarer corners;
// variable Get/Set nodes use the variable data type color and rounder corners.
// Normal nodes keep the default chrome and no accent. Untyped variables fall
// back to the description foreground color.

#include "FlowNodeChrome.hpp"
#include "Theme.hpp"
#include "ThemeStyle.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <memory>
#include <string>

namespace {

constexpr float kColorTolerance = 0.002f;

bool SameColor(const ImVec4& left, const ImVec4& right) {
  return std::fabs(left.x - right.x) <= kColorTolerance &&
         std::fabs(left.y - right.y) <= kColorTolerance &&
         std::fabs(left.z - right.z) <= kColorTolerance &&
         std::fabs(left.w - right.w) <= kColorTolerance;
}

void UseDarkTheme() {
  const Theme* dark = FindTheme("dark-modern");
  ASSERT_NE(dark, nullptr) << "dark theme exists";
  theme_detail::SetActiveTheme(*dark);
}

class PlainNode : public tg::Node {
 public:
  PlainNode() { setTypeId("PlainNode"); }

  unsigned int nFixedPorts(tg::PortType) const override { return 0; }

  std::shared_ptr<tg::NodeData> getOutPortData(unsigned int) override {
    return nullptr;
  }

 protected:
  void onSetInPortData(unsigned int,
                       std::shared_ptr<tg::NodeData>) override {}
};

}  // namespace

TEST(FlowNodeChromeTest, BranchAndLoopNodesUseConditionRole) {
  tg::BranchNode branch;
  tg::ForLoopNode for_loop;
  tg::WhileLoopNode while_loop;
  EXPECT_EQ(FlowNodeChromeRoleOf(branch), FlowNodeChromeRole::Condition)
      << "BranchNode is a condition role";
  EXPECT_EQ(FlowNodeChromeRoleOf(for_loop), FlowNodeChromeRole::Condition)
      << "ForLoopNode is a condition role";
  EXPECT_EQ(FlowNodeChromeRoleOf(while_loop), FlowNodeChromeRole::Condition)
      << "WhileLoopNode is a condition role";
}

TEST(FlowNodeChromeTest, StartNodeUsesEntryRole) {
  tg::StartNode start;
  const FlowNodeChrome chrome = FlowNodeChromeFor(start, 1.0f);
  EXPECT_EQ(chrome.role, FlowNodeChromeRole::Entry)
      << "StartNode is an entry role";
  EXPECT_TRUE(chrome.has_accent) << "entry node has an accent";
}

TEST(FlowNodeChromeTest, VariableNodesUseVariableRole) {
  tg::VariableGetNode get;
  tg::VariableSetNode set;
  EXPECT_EQ(FlowNodeChromeRoleOf(get), FlowNodeChromeRole::Variable)
      << "VariableGetNode is a variable role";
  EXPECT_EQ(FlowNodeChromeRoleOf(set), FlowNodeChromeRole::Variable)
      << "VariableSetNode is a variable role";
}

TEST(FlowNodeChromeTest, NormalNodeHasNoAccent) {
  PlainNode node;
  const FlowNodeChrome chrome = FlowNodeChromeFor(node, 1.0f);
  EXPECT_EQ(chrome.role, FlowNodeChromeRole::Normal)
      << "plain node is normal";
  EXPECT_FALSE(chrome.has_accent) << "plain node has no accent";
}

TEST(FlowNodeChromeTest, ConditionAccentMatchesControlEdge) {
  UseDarkTheme();
  tg::BranchNode node;
  const ImVec4 accent = FlowNodeChromeAccent(node);
  EXPECT_TRUE(SameColor(accent,
                        ToImVec4(theme_detail::CurrentTokens().control_edge)))
      << "condition accent uses the control edge token";
}

TEST(FlowNodeChromeTest, StartAccentMatchesControlEdge) {
  UseDarkTheme();
  tg::StartNode node;
  const ImVec4 accent = FlowNodeChromeAccent(node);
  EXPECT_TRUE(SameColor(accent,
                        ToImVec4(theme_detail::CurrentTokens().control_edge)))
      << "start accent uses the control edge token";
}

TEST(FlowNodeChromeTest, VariableAccentMatchesDataTypeColor) {
  UseDarkTheme();
  const tg::NodeDataType type{"IntData", "Int"};
  tg::Graph graph("Vars");
  ASSERT_TRUE(graph.addGraphVariable("counter", type));
  auto get = graph.createNode<tg::VariableGetNode>();
  auto set = graph.createNode<tg::VariableSetNode>();
  ASSERT_NE(get, nullptr);
  ASSERT_NE(set, nullptr);
  get->setVariable("counter");
  set->setVariable("counter");

  const ImVec4 expected = ColorForPortType(type);
  EXPECT_TRUE(SameColor(FlowNodeChromeAccent(*get), expected))
      << "VariableGetNode follows the output data type color";
  EXPECT_TRUE(SameColor(FlowNodeChromeAccent(*set), expected))
      << "VariableSetNode follows the input data type color";
}

TEST(FlowNodeChromeTest, UntypedVariableFallsBackToDescription) {
  UseDarkTheme();
  tg::Graph graph("Vars");
  auto get = graph.createNode<tg::VariableGetNode>();
  ASSERT_NE(get, nullptr);
  get->setVariable("missing");
  EXPECT_TRUE(SameColor(
      FlowNodeChromeAccent(*get),
      ToImVec4(theme_detail::CurrentTokens().description_foreground)))
      << "untyped variable falls back to the description foreground";
}

TEST(FlowNodeChromeTest, RoleRoundingOrdering) {
  tg::StartNode entry;
  tg::BranchNode condition;
  tg::VariableGetNode variable;
  PlainNode normal;
  EXPECT_FLOAT_EQ(FlowNodeChromeFor(entry, 1.0f).rounding_epx,
                  kFlowControlNodeRoundingEpx)
      << "entry corners are squarer";
  EXPECT_FLOAT_EQ(FlowNodeChromeFor(condition, 1.0f).rounding_epx,
                  kFlowControlNodeRoundingEpx)
      << "condition corners are squarer";
  EXPECT_FLOAT_EQ(FlowNodeChromeFor(variable, 1.0f).rounding_epx,
                  kFlowVariableNodeRoundingEpx)
      << "variable corners are rounder";
  EXPECT_FLOAT_EQ(FlowNodeChromeFor(normal, 1.0f).rounding_epx,
                  kControlCornerRadiusEpx)
      << "normal corners use the control radius";
}
