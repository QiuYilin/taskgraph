#pragma once
#include <GLFW/glfw3.h>

#include <hello_imgui/hello_imgui.h>

// 无边框窗口拖边缘时，边缘感应宽度。
inline constexpr float kUndecoratedResizeBorderEpx = 6.0f;
inline constexpr int kMinClientWidth = 640;
inline constexpr int kMinClientHeight = 480;
inline constexpr int kRestoredClientWidth = 1280;
inline constexpr int kRestoredClientHeight = 720;
inline constexpr const char* kWindowTitle = "Default Ui";

// Hello ImGui 运行器适配器：窗口、ImGui 上下文和渲染循环都交给 Hello ImGui。
// UiBase 只保留无边框窗口的贴工作区/还原状态，派生类通过 ConfigureRunner 填参数和回调。
template <typename Derived>
class UiBase {
 public:
  UiBase() = default;

  UiBase(const UiBase&) = delete;
  UiBase& operator=(const UiBase&) = delete;
  UiBase(UiBase&&) = delete;
  UiBase& operator=(UiBase&&) = delete;

  // 阻塞运行到窗口关闭；启动参数和每帧回调由派生类 ConfigureRunner 提供。
  void Run() {
    ConfigureRunnerDefaults();
    static_cast<Derived*>(this)->ConfigureRunner(_runner_params);
    HelloImGui::Run(_runner_params);
  }

 protected:
  HelloImGui::RunnerParams& RunnerParams() { return _runner_params; }

  GLFWwindow* Window() const {
    return static_cast<GLFWwindow*>(_runner_params.backendPointers.glfwWindow);
  }

  bool CoveringWorkArea() const { return _covering_work_area; }

  void CoverWorkArea() {
    // 已经铺满工作区就不用再记一次还原位置。
    if (_covering_work_area) {
      return;
    }
    GLFWwindow* window = Window();
    // 运行器还没建出窗口时不铺满。
    if (window == nullptr) {
      return;
    }
    GLFWmonitor* monitor = glfwGetPrimaryMonitor();
    // 没有主显示器就保持当前大小。
    if (monitor == nullptr) {
      return;
    }
    int area_x = 0;
    int area_y = 0;
    int area_w = 0;
    int area_h = 0;
    glfwGetMonitorWorkarea(monitor, &area_x, &area_y, &area_w, &area_h);
    // 工作区无效时不铺满，避免把窗口收成 0。
    if (area_w <= 0 || area_h <= 0) {
      return;
    }
    glfwGetWindowPos(window, &_restored_x, &_restored_y);
    glfwGetWindowSize(window, &_restored_w, &_restored_h);
    glfwSetWindowPos(window, area_x, area_y);
    glfwSetWindowSize(window, area_w, area_h);
    _covering_work_area = true;
  }

  void RestoreFramedWindow() {
    // 没铺满就不用还原。
    if (!_covering_work_area) {
      return;
    }
    GLFWwindow* window = Window();
    // 窗口已经销毁时只清状态。
    if (window != nullptr) {
      glfwSetWindowPos(window, _restored_x, _restored_y);
      glfwSetWindowSize(window, _restored_w, _restored_h);
    }
    _covering_work_area = false;
  }

  void ToggleWorkAreaCover() {
    // 铺满和还原来回切，对应标题栏上的最大化按钮。
    if (_covering_work_area) {
      RestoreFramedWindow();
    } else {
      CoverWorkArea();
    }
  }

 private:
  void ConfigureRunnerDefaults() {
    _runner_params.platformBackendType = HelloImGui::PlatformBackendType::Glfw;
    _runner_params.rendererBackendType = HelloImGui::RendererBackendType::OpenGL3;

    _runner_params.appWindowParams.windowTitle = kWindowTitle;
    _runner_params.appWindowParams.windowGeometry.size = {
        kRestoredClientWidth, kRestoredClientHeight};
    _runner_params.appWindowParams.windowGeometry.positionMode =
        HelloImGui::WindowPositionMode::MonitorCenter;
    _runner_params.appWindowParams.windowGeometry.fullScreenMode =
        HelloImGui::FullScreenMode::NoFullScreen;
    _runner_params.appWindowParams.restorePreviousGeometry = false;
    _runner_params.appWindowParams.borderless = true;
    // 拖动 / 边缘缩放 / 关闭都由自绘标题栏负责，关掉 Hello ImGui 自带的感应区。
    _runner_params.appWindowParams.borderlessMovable = false;
    _runner_params.appWindowParams.borderlessResizable = false;
    _runner_params.appWindowParams.borderlessClosable = false;
    _runner_params.appWindowParams.resizable = true;

    _runner_params.imGuiWindowParams.defaultImGuiWindowType =
        HelloImGui::DefaultImGuiWindowType::ProvideFullScreenDockSpace;
    _runner_params.imGuiWindowParams.showMenuBar = false;
    _runner_params.imGuiWindowParams.showMenu_App = false;
    _runner_params.imGuiWindowParams.showMenu_View = false;
    _runner_params.imGuiWindowParams.showStatusBar = false;
    _runner_params.imGuiWindowParams.enableViewports = true;
    _runner_params.imGuiWindowParams.rememberTheme = true;
    _runner_params.imGuiWindowParams.tweakedTheme.Theme =
        ImGuiTheme::ImGuiTheme_ImGuiColorsDark;

    _runner_params.iniFolderType = HelloImGui::IniFolderType::CurrentFolder;
    _runner_params.iniFilename = "imgui.ini";
    _runner_params.iniFilename_useAppWindowTitle = false;

    // 空闲时交给 Hello ImGui 降帧；有图在跑时 Ui::Update 会临时关掉 idling。
    _runner_params.fpsIdling.enableIdling = true;
  }

  HelloImGui::RunnerParams _runner_params;

  bool _covering_work_area = false;
  int _restored_x = 0;
  int _restored_y = 0;
  int _restored_w = kRestoredClientWidth;
  int _restored_h = kRestoredClientHeight;
};
