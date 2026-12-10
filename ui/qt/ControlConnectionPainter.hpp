#pragma once

#include <QtNodes/AbstractConnectionPainter>

class TaskGraphModel;
class QPainter;
class QPainterPath;

namespace QtNodes {
class ConnectionGraphicsObject;
}

/** \brief 画布连接绘制：控制边用主题控制色，数据边退回 QtNodes 默认绘制。
 *
 *  Strategy: 只替换控制边的颜色与端点，点击命中仍由默认 painter 的 stroke 决定。
 */
class ControlConnectionPainter : public QtNodes::AbstractConnectionPainter {
 public:
  explicit ControlConnectionPainter(const TaskGraphModel& model);

  void paint(QPainter* painter,
             QtNodes::ConnectionGraphicsObject const& cgo) const override;
  QPainterPath getPainterStroke(
      QtNodes::ConnectionGraphicsObject const& cgo) const override;

 private:
  const TaskGraphModel& _model;
};
