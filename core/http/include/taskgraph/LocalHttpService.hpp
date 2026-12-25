#pragma once

#include <cstdint>
#include <memory>

namespace tg {
class Controller;

/** \brief 本地 HTTP 服务：在 127.0.0.1 提供节点类型只读接口。
 *
 *  Controller 的生命周期必须长于服务；服务开始后不要修改节点注册表。
 *  用 Pimpl（Proxy）隐藏 Crow，调用方不需要包含 Crow 头文件。
 */
class LocalHttpService {
 public:
  LocalHttpService(Controller& controller, std::uint16_t port);
  ~LocalHttpService();
  LocalHttpService(const LocalHttpService&) = delete;
  LocalHttpService& operator=(const LocalHttpService&) = delete;

  /** \brief 绑定 127.0.0.1 的指定端口并阻塞监听，直到 SIGINT/SIGTERM。
   *
   *  \return 绑定成功并正常停止返回 true；端口占用或绑定失败返回 false。
   */
  bool run();

 private:
  class Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace tg
