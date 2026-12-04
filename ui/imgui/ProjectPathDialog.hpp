#pragma once

#include "I18n.hpp"
#include "UiScale.hpp"

// 工程路径模态。由 Update 直接 BeginPopupModal。

inline void Ui::ShowProjectPathDialog() {
  const std::string dialog_name =
      tg::ui::LocalizedWindowName("Project Path", "ProjectPathDialog");
  if (_path_dialog_open) {
    ImGui::OpenPopup(dialog_name.c_str());
    _path_dialog_open = false;
  }
  const ImVec2 center = ImGui::GetMainViewport()->GetCenter();
  ImGui::SetNextWindowPos(center, ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
  if (!ImGui::BeginPopupModal(dialog_name.c_str(), nullptr,
                              ImGuiWindowFlags_AlwaysAutoResize)) {
    return;
  }
  const char* prompt = tg::ui::Tr("Project path");
  if (_path_action == ProjectPathAction::New) {
    prompt = tg::ui::Tr("New project path");
  } else if (_path_action == ProjectPathAction::Open) {
    prompt = tg::ui::Tr("Open project path");
  } else if (_path_action == ProjectPathAction::SaveAs) {
    prompt = tg::ui::Tr("Save project path");
  }
  ImGui::TextUnformatted(prompt);
  if (_path_focus) {
    ImGui::SetKeyboardFocusHere();
    _path_focus = false;
  }
  const float ui_scale = UiScale();
  const std::string browse_label = tg::ui::Tr(kBrowseActionLabel);
  const float browse_width = ButtonWidth(browse_label.c_str());
  const float path_input_width = kProjectPathInputWidthEpx * ui_scale -
                                 browse_width -
                                 ImGui::GetStyle().ItemSpacing.x;
  ImGui::SetNextItemWidth(path_input_width > 0.0f
                              ? path_input_width
                              : kProjectPathInputWidthEpx * ui_scale);
  constexpr std::size_t kTextTerminatorSize = 1;
  const std::size_t text_buffer_size =
      _path_buffer.capacity() + kTextTerminatorSize;
  const bool enter = ImGui::InputText(
      "##ProjectPath", _path_buffer.data(), text_buffer_size,
      ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_EnterReturnsTrue,
      ResizePropertyText, &_path_buffer);
  ImGui::SameLine();
  if (Button(browse_label.c_str())) {
    const std::string default_path = NativePathDialog::resolveDefaultPath(
        _path_buffer, _session.last_browse_dir);
    const std::optional<std::string> picked = NativePathDialog::pickDirectory(
        tg::ui::Tr(kPickProjectDirectoryTitle), default_path);
    if (NativePathDialog::applyPickedPath(_path_buffer, picked)) {
      RememberBrowseDir(*picked);
    }
  }
  if (Button(tg::ui::Tr("OK"), ButtonKind::Primary) || enter) {
    ApplyProjectPathDialog();
    ImGui::CloseCurrentPopup();
  }
  ImGui::SameLine();
  if (Button(tg::ui::Tr("Cancel"))) {
    _path_action = ProjectPathAction::None;
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndPopup();
}
