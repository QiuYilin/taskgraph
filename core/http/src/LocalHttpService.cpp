#include "taskgraph/LocalHttpService.hpp"

#include <crow.h>

#include <cstdint>
#include <memory>
#include <utility>

#include "taskgraph/Controller.hpp"
#include "taskgraph/NodeRegistry.hpp"

namespace {

constexpr const char* kBindHost = "127.0.0.1";

#if defined(_WIN32)
// Windows 的 SO_REUSEADDR 允许重复绑定同一端口；Crow 监听前先用不启用复用的 socket 探测占用。
bool IsPortAvailable(std::uint16_t port) {
  asio::io_context io_context;
  asio::ip::tcp::acceptor acceptor(io_context);
  asio::error_code error;
  const asio::ip::tcp::endpoint endpoint(
      asio::ip::make_address(kBindHost, error), port);
  if (error) {
    return false;
  }
  acceptor.open(endpoint.protocol(), error);
  if (error) {
    return false;
  }
  acceptor.set_option(asio::ip::tcp::acceptor::reuse_address(false), error);
  if (error) {
    return false;
  }
  acceptor.bind(endpoint, error);
  if (error) {
    return false;
  }
  acceptor.close(error);
  return !error;
}
#endif

}  // namespace

namespace tg {

class LocalHttpService::Impl {
 public:
  Impl(Controller& controller, std::uint16_t port)
      : controller_(controller), port_(port) {}

  bool run() {
    crow::SimpleApp app;
    CROW_ROUTE(app, "/api/health")([] {
      crow::json::wvalue body;
      body["ok"] = true;
      return body;
    });

    CROW_ROUTE(app, "/api/node-types")([this] {
      crow::json::wvalue::list items;
      for (const NodeTypeInfo& info : controller_.nodeTypes()) {
        crow::json::wvalue item;
        item["typeId"] = info.type_id;
        item["caption"] = info.caption;
        item["category"] = info.category;
        items.emplace_back(std::move(item));
      }
      crow::json::wvalue body;
      body["nodeTypes"] = std::move(items);
      return body;
    });

#if defined(_WIN32)
    if (!IsPortAvailable(port_)) {
      return false;
    }
#endif
    app.bindaddr(kBindHost).port(port_);
    app.run();
    return app.is_bound();
  }

 private:
  Controller& controller_;
  std::uint16_t port_;
};

LocalHttpService::LocalHttpService(Controller& controller, std::uint16_t port)
    : impl_(std::make_unique<Impl>(controller, port)) {}

LocalHttpService::~LocalHttpService() = default;

bool LocalHttpService::run() {
  return impl_->run();
}

}  // namespace tg
