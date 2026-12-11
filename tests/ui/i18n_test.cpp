// ui 测试：ImGui 中英文层。
// English 原样、Chinese 命中、未知 key 回退、后注册覆盖、语言 id 往返、窗口名保留 ###。

#include "I18n.hpp"

#include <gtest/gtest.h>

#include <string>
#include <string_view>

namespace {

struct ScopedLanguage {
  explicit ScopedLanguage(tg::ui::Language language) {
    tg::ui::SetLanguage(language);
  }
  ~ScopedLanguage() { tg::ui::SetLanguage(tg::ui::Language::English); }
};

std::string_view WindowIdPart(std::string_view name) {
  const std::size_t marker = name.find("###");
  if (marker == std::string_view::npos) {
    return name;
  }
  return name.substr(marker + 3);
}

}  // namespace

TEST(I18n, EnglishReturnsOriginal) {
  ScopedLanguage language(tg::ui::Language::English);
  EXPECT_STREQ(tg::ui::Tr("File"), "File");
  EXPECT_EQ(tg::ui::Tr(std::string("View")), std::string("View"));
  EXPECT_EQ(tg::ui::Tr("Unknown Key"), std::string("Unknown Key"));
}

TEST(I18n, ChineseHitsBuiltinTable) {
  ScopedLanguage language(tg::ui::Language::Chinese);
  EXPECT_EQ(tg::ui::Tr("File"), std::string("文件"));
  EXPECT_EQ(tg::ui::Tr("Output"), std::string("输出"));
  EXPECT_EQ(tg::ui::Tr("Description"), std::string("说明"));
  EXPECT_EQ(tg::ui::Tr("Note"), std::string("备注"));
  EXPECT_EQ(tg::ui::Tr("node"), std::string("个节点"));
  EXPECT_EQ(tg::ui::Tr("nodes"), std::string("个节点"));
  EXPECT_EQ(tg::ui::Tr("Select a node or graph to inspect."),
            std::string("选择一个节点或图以查看属性和说明。"));
}

TEST(I18n, UnknownKeyFallsBackToEnglish) {
  ScopedLanguage language(tg::ui::Language::Chinese);
  EXPECT_EQ(tg::ui::Tr("Not Registered Anywhere"),
            std::string("Not Registered Anywhere"));
}

TEST(I18n, RegisterTranslationsOverridesBuiltin) {
  ScopedLanguage language(tg::ui::Language::Chinese);
  tg::ui::RegisterTranslations({{"File", "文件覆盖"}, {"Custom", "自定义文案"}});
  EXPECT_EQ(tg::ui::Tr("File"), std::string("文件覆盖"));
  EXPECT_EQ(tg::ui::Tr("Custom"), std::string("自定义文案"));
}

TEST(I18n, LanguageIdRoundtrip) {
  EXPECT_EQ(std::string_view(tg::ui::LanguageId(tg::ui::Language::English)),
            std::string_view("en"));
  EXPECT_EQ(std::string_view(tg::ui::LanguageId(tg::ui::Language::Chinese)),
            std::string_view("zh"));
  EXPECT_EQ(tg::ui::LanguageFromId("en"), tg::ui::Language::English);
  EXPECT_EQ(tg::ui::LanguageFromId("zh"), tg::ui::Language::Chinese);
  EXPECT_FALSE(tg::ui::LanguageFromId("fr").has_value());
}

TEST(I18n, WindowNameKeepsStableId) {
  ScopedLanguage language(tg::ui::Language::Chinese);
  const std::string project = tg::ui::ProjectWindowName();
  EXPECT_EQ(WindowIdPart(project), std::string_view("Project"));
  EXPECT_NE(project.find("节点"), std::string::npos);
  const std::string properties = tg::ui::PropertiesWindowName();
  EXPECT_EQ(WindowIdPart(properties), std::string_view("Properties"));
  const std::string description = tg::ui::NodeDescriptionWindowName();
  EXPECT_EQ(WindowIdPart(description), std::string_view("NodeDescription"));
  EXPECT_NE(description.find("说明"), std::string::npos);
  const std::string output = tg::ui::OutputWindowName();
  EXPECT_EQ(WindowIdPart(output), std::string_view("Output View"));
}

TEST(I18n, EnglishWindowNameMatchesOriginal) {
  ScopedLanguage language(tg::ui::Language::English);
  EXPECT_EQ(tg::ui::ProjectWindowName(), std::string("Nodes###Project"));
  EXPECT_EQ(tg::ui::PropertiesWindowName(), std::string("Properties"));
  EXPECT_EQ(tg::ui::NodeDescriptionWindowName(),
            std::string("Description###NodeDescription"));
  EXPECT_EQ(tg::ui::CanvasWindowName(), std::string("Canvas"));
  EXPECT_EQ(tg::ui::OutputWindowName(), std::string("Output###Output View"));
  EXPECT_EQ(tg::ui::ActivityBarWindowName(),
            std::string("Activity Bar###ActivityBar"));
}
