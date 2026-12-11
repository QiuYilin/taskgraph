#pragma once

#include <initializer_list>
#include <map>
#include <optional>
#include <string>
#include <string_view>

// ImGui 前端的中英文切换。Qt 前端不接入；core 与日志正文保持英文。
namespace tg::ui {

enum class Language { English, Chinese };

struct Translation {
  std::string_view english;
  std::string_view chinese;
};

// 全局语言状态只允许 UI 线程读写。
inline Language& CurrentLanguageState() {
  static Language language = Language::English;
  return language;
}

inline Language CurrentLanguage() { return CurrentLanguageState(); }

inline void SetLanguage(Language language) { CurrentLanguageState() = language; }

inline const char* LanguageId(Language language) {
  return language == Language::Chinese ? "zh" : "en";
}

inline std::optional<Language> LanguageFromId(std::string_view id) {
  if (id == "zh") {
    return Language::Chinese;
  }
  if (id == "en") {
    return Language::English;
  }
  return std::nullopt;
}

inline const char* LanguageLabel(Language language) {
  return language == Language::Chinese ? "中文" : "English";
}

namespace i18n_detail {

// 英文原文作为 key，string_view 查找不分配。
inline std::map<std::string, std::string, std::less<>>& ChineseTable() {
  static std::map<std::string, std::string, std::less<>> table = {
      // 标题栏菜单与常用命令。
      {"File", "文件"},
      {"Edit", "编辑"},
      {"View", "视图"},
      {"Run", "运行"},
      {"Help", "帮助"},
      {"New Project...", "新建工程..."},
      {"Open Project...", "打开工程..."},
      {"Open Recent", "最近打开"},
      {"Save", "保存"},
      {"Save As...", "另存为..."},
      {"Preferences", "首选项"},
      {"Theme", "主题"},
      {"Language", "语言"},
      {"Keyboard Shortcuts", "键盘快捷键"},
      {"Undo", "撤销"},
      {"Redo", "重做"},
      {"Cut", "剪切"},
      {"Copy", "复制"},
      {"Paste", "粘贴"},
      {"Delete", "删除"},
      {"Rename", "重命名"},
      {"New Node", "新建节点"},
      {"New Graph", "新建图"},
      {"Paste Graph", "粘贴图"},
      {"Run Graph", "运行图"},
      {"Welcome", "欢迎"},
      {"Appearance", "外观"},
      {"Activity Bar", "活动栏"},
      {"Explorer", "资源管理器"},
      {"Search", "搜索"},
      {"Node Catalog", "节点目录"},
      {"Available", "可用节点"},
      {"My Catalog", "我的目录"},
      {"+ Category", "+ 分类"},
      {"New Category", "新分类"},
      {"Drag into My Catalog", "拖到我的目录"},
      {"Add to My Catalog", "添加到我的目录"},
      {"Missing kind", "种类已失效"},
      {"My Catalog is empty", "我的目录为空"},
      {"Add node kinds in Node Catalog", "在节点目录中添加节点"},
      {"Name already exists in this category", "此分类中已存在同名项"},
      {"Properties", "属性"},
      {"Output", "输出"},
      {"Primary Side Bar", "主侧栏"},
      {"Status Bar", "状态栏"},
      {"Reset Layout", "重置布局"},
      {"Show Type Names", "显示类型名"},
      {"Monitor", "监视器"},
      {"New Monitor", "新建监视器"},
      {"More", "更多"},
      {"OK", "确定"},
      {"Cancel", "取消"},
      {"Browse...", "浏览..."},

      // 工作台窗口可见标题；### 之后的稳定 ID 不翻译。
      {"Nodes", "节点"},
      {"Canvas", "画布"},
      {"Window Title Bar", "窗口标题栏"},

      // 主侧栏。
      {"EXPLORER", "资源管理器"},
      {"SEARCH", "搜索"},
      {"NODE CATALOG", "节点目录"},
      {"AVAILABLE", "可用节点"},
      {"MY CATALOG", "我的目录"},
      {"+ Node", "+ 节点"},
      {"+ Graph", "+ 图"},
      {"+ Paste", "+ 粘贴"},
      {"NO PROJECT OPENED", "未打开工程"},
      {"Recent", "最近"},
      {"Type to filter", "输入以过滤"},
      {"No matching kinds", "没有匹配的种类"},
      {"No node kinds available", "没有可用的节点种类"},
      {"Type to search in keybindings", "输入以搜索快捷键"},
      {"No matching keybindings", "没有匹配的快捷键"},
      {"No matching results", "没有匹配结果"},
      {"No recent projects", "没有最近工程"},
      {"Name already exists in this graph", "此图中已存在同名项"},
      {"Name already exists in this project", "此工程中已存在同名项"},

      // 画布与节点菜单。
      {"Description", "说明"},
      {"Select a node or graph to inspect.",
       "选择一个节点或图以查看属性和说明。"},
      {"No description available", "暂无说明"},
      {"Unknown node kind", "未知节点种类"},
      {"Open Documentation", "打开文档"},
      {"Edit Description", "编辑说明"},
      {"Reset to Default", "恢复默认"},
      {"Note", "备注"},
      {"No note", "无备注"},
      {"Convert to Property", "转换为属性"},
      {"Convert to Port", "转换为端口"},
      {"Rename Node", "重命名节点"},
      {"Select Project", "选择工程"},
      {"Select File", "选择文件"},
      {"Select Folder", "选择文件夹"},
      {"Project path", "工程路径"},
      {"Project Path", "工程路径"},
      {"New project path", "新建工程路径"},
      {"Open project path", "打开工程路径"},
      {"Save project path", "保存工程路径"},

      // 编辑区与快捷键页。
      {"No editor is open", "没有打开的编辑器"},
      {"Select a graph in Explorer to open it.", "在资源管理器中选择一张图来打开。"},
      {"Use + Graph to create a graph.", "使用 + 图 新建一张图。"},
      {"Start", "开始"},
      {"Command", "命令"},
      {"Keybinding", "键位"},
      {"When", "条件"},
      {"Undo/Redo", "撤销/重做"},

      // Properties。
      {"Name", "名称"},
      {"Type", "类型"},
      {"Value", "值"},
      {"enum", "枚举"},
      {"file", "文件"},
      {"directory", "目录"},
      {"No editable properties.", "无可编辑属性。"},
      // 图信息块的「Graph · 1 node / N nodes」后缀。中文都是「个节点」。
      {"node", "个节点"},
      {"nodes", "个节点"},

      // Output 工具栏、表头与日志标签。
      {"Detail", "细节"},
      {"Categories", "类别"},
      {"Clear", "清空"},
      {"Auto-scroll", "自动滚动"},
      {"Filter context or message", "过滤上下文或消息"},
      {"Custom", "自定义"},
      {"Level", "级别"},
      {"Category", "类别"},
      {"Context", "上下文"},
      {"Message", "消息"},
      {"Trace", "跟踪"},
      {"Debug", "调试"},
      {"Info", "信息"},
      {"Warn", "警告"},
      {"Error", "错误"},
      {"Off", "关闭"},
      {"App", "应用"},
      {"Graph", "图"},
      {"Node", "节点"},
      {"Data", "数据"},
      {"Timing", "计时"},
      {"IO", "输入输出"},
      {"Registration", "注册"},
      {"Build", "构建"},
      {"Errors", "仅错误"},
      {"Summary", "摘要"},
      {"Detailed", "详细"},
      {"Everything", "全部"},
      {"Dropped", "已丢弃"},

      // Monitor。
      {"Source", "来源"},
      {"Follow Selection", "跟随选中"},
      {"Filter outputs", "过滤输出"},
      {"Run the graph to compute an output.", "运行图以计算一个输出。"},
      {"No node selected.", "没有选中节点。"},
      {"Selected node has no matching output.", "选中节点没有匹配的输出。"},
      {"Pinned node has no matching output.", "固定节点没有匹配的输出。"},
      {"This monitor kind is no longer registered.", "此监视器种类已不再注册。"},
      {"No source", "没有来源"},
      {"Missing kind", "缺少种类"},

      // 状态栏。
      {"Running", "运行中"},
      {"Last run", "上次运行"},
      {"Run failed", "运行失败"},
      {"Join Strength", "Join 强度"},
      {"Strong", "强"},
      {"Weak", "弱"},
      {"Weak (locked)", "弱（锁定）"},

      // 工作台动作提示。
      {"Maximize Panel Size", "最大化面板"},
      {"Restore Panel Size", "还原面板"},
      {"Close Panel", "关闭面板"},
      {"Maximize Secondary Side Bar", "最大化辅助侧栏"},
      {"Restore Secondary Side Bar", "还原辅助侧栏"},
      {"Close Secondary Side Bar", "关闭辅助侧栏"},

      // 快捷键命令名与 When 条件；模型保留英文原文，显示处翻译。
      {"Frame", "框选全部"},
      {"Frame with Margin", "带边距框选"},
      {"Delete Wire", "删除连线"},
      {"Pan", "平移"},
      {"Zoom", "缩放"},
      {"Disable Grid Snap", "关闭网格吸附"},
      {"Delete Node or Graph", "删除节点或图"},
      {"Cancel Placement", "取消放置"},
      {"Editor focused, not placing a node", "编辑区获得焦点且未在放置节点"},
      {"Dragging a node in the editor", "在编辑区拖动节点"},
      {"Explorer focused", "资源管理器获得焦点"},
      {"Placing a node", "正在放置节点"},

      // 工程默认值。
      {"Untitled", "未命名"},
  };
  return table;
}

}  // namespace i18n_detail

inline const char* Tr(const char* english) {
  if (english == nullptr) {
    return "";
  }
  if (CurrentLanguage() == Language::English) {
    return english;
  }
  const auto& table = i18n_detail::ChineseTable();
  const auto found = table.find(english);
  return found == table.end() ? english : found->second.c_str();
}

inline std::string Tr(std::string_view english) {
  if (CurrentLanguage() == Language::English) {
    return std::string(english);
  }
  const auto& table = i18n_detail::ChineseTable();
  const auto found = table.find(english);
  return found == table.end() ? std::string(english) : found->second;
}

// 后注册覆盖先注册；允许覆盖内置项。
inline void RegisterTranslations(std::initializer_list<Translation> entries) {
  auto& table = i18n_detail::ChineseTable();
  for (const Translation& entry : entries) {
    table[std::string(entry.english)] = std::string(entry.chinese);
  }
}

// 可见标题本地化，### 之后的稳定 ID 不变。
inline std::string LocalizedWindowName(std::string_view visible_title,
                                       std::string_view stable_id) {
  std::string localized = Tr(visible_title);
  // 英文下可见名等于稳定 ID 时保持原样，避免多出 ###。
  if (localized == stable_id) {
    return localized;
  }
  localized += "###";
  localized += stable_id;
  return localized;
}

inline std::string ProjectWindowName() {
  return LocalizedWindowName("Nodes", "Project");
}

inline std::string CanvasWindowName() {
  return LocalizedWindowName("Canvas", "Canvas");
}

inline std::string PropertiesWindowName() {
  return LocalizedWindowName("Properties", "Properties");
}

inline std::string NodeDescriptionWindowName() {
  return LocalizedWindowName("Description", "NodeDescription");
}

inline std::string OutputWindowName() {
  return LocalizedWindowName("Output", "Output View");
}

inline std::string StatusBarWindowName() {
  return LocalizedWindowName("Status Bar", "Status Bar");
}

inline std::string ActivityBarWindowName() {
  return LocalizedWindowName("Activity Bar", "ActivityBar");
}

}  // namespace tg::ui
