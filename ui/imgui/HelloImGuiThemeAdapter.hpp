#pragma once

#include "Theme.hpp"

#include <hello_imgui/imgui_theme.h>
#include <imgui.h>

#include <string>
#include <vector>

// Hello ImGui 主题适配（Adapter）。
// 自绘区域仍只读 ThemeTokens；通用色从 Hello ImGui 已应用的 ImGuiStyle 反推，
// 画布类型色、活动栏强调色等 ImGui 没有对应项的 token 用固定的 Dark/Light 强调表补全。

namespace hello_theme {

inline constexpr const char* kDarkThemeId = "dark-modern";
inline constexpr const char* kLightThemeId = "light-modern";

// 自绘缩进线和网格的透明度；ImGuiCol_* 没有对应项。
inline constexpr float kTreeIndentGuideAlpha = 0.6f;
inline constexpr float kGridAlpha = 0.06f;

inline const char* DisplayName(ThemeKind kind) {
  return kind == ThemeKind::Light ? kLightThemeName : kDarkThemeName;
}

inline const std::vector<Theme>& AvailableThemes() {
  static const std::vector<Theme> themes = [] {
    Theme dark;
    dark.id = kDarkThemeId;
    dark.display_name = DisplayName(ThemeKind::Dark);
    dark.kind = ThemeKind::Dark;
    dark.tokens = theme_detail::FallbackTokens(ThemeKind::Dark);
    dark.tokens.grid = Color{1.0f, 1.0f, 1.0f, kGridAlpha};
    Theme light;
    light.id = kLightThemeId;
    light.display_name = DisplayName(ThemeKind::Light);
    light.kind = ThemeKind::Light;
    light.tokens = theme_detail::FallbackTokens(ThemeKind::Light);
    light.tokens.grid = Color{0.0f, 0.0f, 0.0f, kGridAlpha};
    return std::vector<Theme>{dark, light};
  }();
  return themes;
}

inline bool IsKnownThemeId(const std::string& id) {
  return id == kDarkThemeId || id == kLightThemeId;
}

inline ImGuiTheme::ImGuiTheme_ ThemeOfId(const std::string& id) {
  return id == kLightThemeId ? ImGuiTheme::ImGuiTheme_ImGuiColorsLight
                             : ImGuiTheme::ImGuiTheme_ImGuiColorsDark;
}

inline ThemeKind KindOfTheme(ImGuiTheme::ImGuiTheme_ theme) {
  return theme == ImGuiTheme::ImGuiTheme_ImGuiColorsLight ? ThemeKind::Light
                                                          : ThemeKind::Dark;
}

inline const char* IdOfTheme(ImGuiTheme::ImGuiTheme_ theme) {
  return theme == ImGuiTheme::ImGuiTheme_ImGuiColorsLight ? kLightThemeId
                                                          : kDarkThemeId;
}

// ImGuiColorsDark / Light 没有覆盖画布语义色，按主题补一张强调色表。
struct AccentColors {
  Color type;
  Color focus;
  Color error;
  Color warning;
  Color primary;
  Color primary_hover;
  Color primary_foreground;
  Color grid;
};

inline AccentColors AccentsFor(ThemeKind kind) {
  if (kind == ThemeKind::Light) {
    return AccentColors{
        theme_detail::Rgb255(38, 127, 153),
        theme_detail::Rgb255(0, 95, 184),
        theme_detail::Rgb255(205, 49, 49),
        theme_detail::Rgb255(191, 136, 3),
        theme_detail::Rgb255(0, 95, 184),
        theme_detail::Rgb255(2, 88, 168),
        theme_detail::Rgb255(255, 255, 255),
        Color{0.0f, 0.0f, 0.0f, kGridAlpha},
    };
  }
  return AccentColors{
      theme_detail::Rgb255(78, 201, 176),
      theme_detail::Rgb255(0, 120, 212),
      theme_detail::Rgb255(241, 76, 76),
      theme_detail::Rgb255(204, 167, 0),
      theme_detail::Rgb255(0, 120, 212),
      theme_detail::Rgb255(2, 110, 193),
      theme_detail::Rgb255(255, 255, 255),
      Color{1.0f, 1.0f, 1.0f, kGridAlpha},
  };
}

inline Color FromImVec4(const ImVec4& color) {
  return Color{color.x, color.y, color.z, color.w};
}

inline Color Opaque(Color color) {
  color.a = 1.0f;
  return color;
}

// 把 Hello ImGui 已应用的样式反推成语义 token。
inline Theme BuildTheme(const std::string& id, const ImGuiStyle& style) {
  const ThemeKind kind = id == kLightThemeId ? ThemeKind::Light : ThemeKind::Dark;
  const AccentColors accent = AccentsFor(kind);
  const ImVec4* colors = style.Colors;
  const auto color = [colors](ImGuiCol index) {
    return FromImVec4(colors[index]);
  };

  Theme theme;
  theme.id = id;
  theme.display_name = DisplayName(kind);
  theme.kind = kind;
  ThemeTokens& t = theme.tokens;

  const Color text = color(ImGuiCol_Text);
  const Color text_disabled = color(ImGuiCol_TextDisabled);
  const Color window_bg = Opaque(color(ImGuiCol_WindowBg));
  const Color popup_bg = Opaque(color(ImGuiCol_PopupBg));
  const Color border = color(ImGuiCol_Border);

  t.editor_background = window_bg;
  t.editor_foreground = text;
  t.editor_type_foreground = accent.type;
  t.editor_group_border = border;
  t.grid = accent.grid;
  t.text_selection_background = color(ImGuiCol_TextSelectedBg);

  t.sidebar_background = window_bg;
  t.sidebar_foreground = text;
  t.sidebar_title_foreground = text_disabled;
  t.sidebar_border = border;

  t.panel_background = window_bg;
  t.panel_border = border;

  t.status_bar_background = window_bg;
  t.status_bar_foreground = text;
  t.status_bar_border = border;
  t.status_bar_item_hover = color(ImGuiCol_HeaderHovered);

  t.title_bar_background = Opaque(color(ImGuiCol_TitleBg));
  t.title_bar_foreground = text;
  t.title_bar_border = border;

  t.tab_bar_background = window_bg;
  t.tab_active_background = color(ImGuiCol_TabSelected);
  t.tab_inactive_background = color(ImGuiCol_TabDimmed);
  t.tab_active_foreground = text;
  t.tab_inactive_foreground = text_disabled;
  t.tab_hover_background = color(ImGuiCol_TabHovered);
  t.tab_close_hover_background = color(ImGuiCol_ButtonHovered);
  t.tab_border = border;
  t.tab_active_border_top = color(ImGuiCol_TabSelectedOverline);
  t.tab_unfocused_active_border_top = color(ImGuiCol_TabDimmedSelectedOverline);

  t.list_hover_background = color(ImGuiCol_HeaderHovered);
  t.list_active_selection_background = color(ImGuiCol_Header);
  t.list_active_selection_foreground = text;
  t.list_inactive_selection_background = color(ImGuiCol_HeaderHovered);
  t.list_inactive_selection_foreground = text;
  t.tree_indent_guide = theme_detail::WithAlpha(border, kTreeIndentGuideAlpha);

  t.focus_border = accent.focus;
  t.control_edge = theme_detail::ControlEdgeColorFor(kind);
  t.control_edge_weak =
      theme_detail::WithAlpha(t.control_edge, kControlEdgeWeakAlpha);
  t.error_foreground = accent.error;
  t.warning_foreground = accent.warning;
  t.description_foreground = text_disabled;
  t.disabled_foreground = text_disabled;

  t.input_background = color(ImGuiCol_FrameBg);
  t.input_border = border;
  t.input_foreground = text;
  t.input_active_background = color(ImGuiCol_FrameBgActive);

  t.button_background = color(ImGuiCol_Button);
  t.button_hover_background = color(ImGuiCol_ButtonHovered);
  t.button_foreground = text;
  t.button_border = theme_detail::WithAlpha(text, kButtonBorderAlpha);
  t.button_primary_background = accent.primary;
  t.button_primary_hover_background = accent.primary_hover;
  t.button_primary_foreground = accent.primary_foreground;

  t.scrollbar_background = color(ImGuiCol_ScrollbarBg);
  t.scrollbar_grab = color(ImGuiCol_ScrollbarGrab);
  t.scrollbar_grab_hovered = color(ImGuiCol_ScrollbarGrabHovered);
  t.scrollbar_grab_active = color(ImGuiCol_ScrollbarGrabActive);
  t.resize_grip = color(ImGuiCol_ResizeGrip);
  t.slider_grab_active = color(ImGuiCol_SliderGrabActive);

  t.menu_background = popup_bg;
  t.menu_border = border;
  t.menu_selection_background = color(ImGuiCol_Header);
  t.menu_selection_foreground = text;
  t.menu_separator = color(ImGuiCol_Separator);
  t.quick_input_background = color(ImGuiCol_FrameBg);

  t.border = border;
  t.table_header_background = color(ImGuiCol_TableHeaderBg);
  t.table_border = color(ImGuiCol_TableBorderStrong);
  t.docking_preview = color(ImGuiCol_DockingPreview);

  t.activity_bar_background = window_bg;
  t.activity_bar_foreground = text;
  t.activity_bar_inactive_foreground = text_disabled;
  t.activity_bar_border = border;
  t.activity_bar_active_border = accent.primary;
  t.activity_bar_hover_background = color(ImGuiCol_HeaderHovered);
  t.activity_bar_active_background = color(ImGuiCol_Header);

  return theme;
}

// 把当前 Hello ImGui 样式写回共享 ThemeTokens，自绘区域下一帧即可读到。
inline Theme ActivateThemeFromStyle(const std::string& id,
                                    const ImGuiStyle& style) {
  Theme theme = BuildTheme(id, style);
  theme_detail::SetActiveTheme(theme);
  return theme;
}

}  // namespace hello_theme
