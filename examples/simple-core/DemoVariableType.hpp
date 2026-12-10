#pragma once
#include "IntNodeData.hpp"
#include "taskgraph/Controller.hpp"
#include "taskgraph/VariableTypeInfo.hpp"

#include <memory>
#include <string>

/** \brief 示例：把 IntData 注册成图级变量类型。
 *
 *  taskgraph 只提供接口；具体类型、默认值与初值的序列化由应用注册。
 */
inline void RegisterIntVariableType(tg::Controller& project) {
  tg::VariableTypeInfo info;
  info.type = IntData_t{}.type();
  info.caption = "Int";
  info.create_default = [] { return std::make_shared<IntData_t>(0); };
  info.serialize = [](const tg::NodeData& data) {
    const auto* const typed = dynamic_cast<const IntData_t*>(&data);
    return typed != nullptr ? std::to_string(typed->data()) : std::string{};
  };
  info.deserialize = [](const std::string& text)
      -> std::shared_ptr<tg::NodeData> {
    try {
      return std::make_shared<IntData_t>(std::stoi(text));
    } catch (...) {
      return nullptr;
    }
  };
  project.registerVariableType(std::move(info));
}
