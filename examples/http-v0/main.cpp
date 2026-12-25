#include "taskgraph/LocalHttpService.hpp"
#include "taskgraph/Controller.hpp"

#include <charconv>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string_view>
#include <system_error>

#include "DemoSetup.hpp"

namespace {

constexpr std::uint16_t kDefaultPort = 8787;
constexpr unsigned long kMinPort = 1;
constexpr unsigned long kMaxPort = 65535;

// 把 --port 的文本解析成 1-65535 的端口号。
bool ParsePort(std::string_view text, std::uint16_t& port) {
  unsigned long value = 0;
  const auto result = std::from_chars(text.data(), text.data() + text.size(),
                                      value);
  if (result.ec != std::errc{} ||
      result.ptr != text.data() + text.size() || value < kMinPort ||
      value > kMaxPort) {
    return false;
  }
  port = static_cast<std::uint16_t>(value);
  return true;
}

// 打印参数用法。
void PrintUsage() {
  std::cerr << "Usage: tg-http-v0 [--port <1-65535>]\n";
}

}  // namespace

int main(int argc, char** argv) {
  std::uint16_t port = kDefaultPort;
  for (int index = 1; index < argc; ++index) {
    const std::string_view arg(argv[index]);
    // 只接受 --port <n>；其它参数直接报用法。
    if (arg == "--port") {
      if (index + 1 >= argc || !ParsePort(argv[++index], port)) {
        PrintUsage();
        return EXIT_FAILURE;
      }
    } else {
      PrintUsage();
      return EXIT_FAILURE;
    }
  }

  tg::Controller project;
  simple::RegisterDemoNodes(project);

  tg::LocalHttpService service(project, port);
  // 绑定失败通常是端口被占用；直接返回错误。
  if (!service.run()) {
    std::cerr << "Failed to bind http://127.0.0.1:" << port << '\n';
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
