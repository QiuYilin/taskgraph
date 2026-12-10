#include "ControlConnectionPainter.hpp"

#include <QtNodes/ConnectionStyle>
#include <QtNodes/NodeData>
#include <QtNodes/StyleCollection>
#include <QtNodes/internal/ConnectionGraphicsObject.hpp>
#include <QtNodes/internal/ConnectionState.hpp>

#include <QColor>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPen>
#include <QPointF>

#include "TaskGraphModel.hpp"
#include "Theme.hpp"
#include "UiColors.hpp"

namespace {
inline constexpr double kSelectedHaloWidthFactor = 2.0;
inline constexpr double kEndpointRadiusFactor = 0.5;
inline constexpr double kStrokeWidth = 10.0;

QPainterPath CubicPath(QtNodes::ConnectionGraphicsObject const& cgo) {
  const QPointF& out = cgo.endPoint(QtNodes::PortType::Out);
  const QPointF& in = cgo.endPoint(QtNodes::PortType::In);
  const auto controls = cgo.pointsC1C2();
  QPainterPath path(out);
  path.cubicTo(controls.first, controls.second, in);
  return path;
}

void DrawHalo(QPainter* painter,
              QtNodes::ConnectionGraphicsObject const& cgo) {
  const auto& state = cgo.connectionState();
  if (!cgo.isSelected() && !state.hovered()) {
    return;
  }
  const auto& style = QtNodes::StyleCollection::connectionStyle();
  const QColor color = cgo.isSelected() ? style.selectedHaloColor()
                                        : style.hoveredColor();
  QPen pen(color, style.lineWidth() * kSelectedHaloWidthFactor);
  painter->setPen(pen);
  painter->setBrush(Qt::NoBrush);
  painter->drawPath(CubicPath(cgo));
}
}  // namespace

ControlConnectionPainter::ControlConnectionPainter(const TaskGraphModel& model)
    : _model(model) {}

void ControlConnectionPainter::paint(
    QPainter* painter, QtNodes::ConnectionGraphicsObject const& cgo) const {
  const auto& style = QtNodes::StyleCollection::connectionStyle();
  if (cgo.connectionState().requiresPort()) {
    QPen pen(style.constructionColor(), style.constructionLineWidth());
    pen.setStyle(Qt::DashLine);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    painter->drawPath(CubicPath(cgo));
    return;
  }

  const bool control = _model.IsControlConnection(cgo.connectionId());
  const bool weak =
      control &&
      _model.ControlStrengthForConnection(cgo.connectionId()) ==
          tg::ControlStrength::Weak;

  DrawHalo(painter, cgo);

  const auto& tokens = theme_detail::CurrentTokens();
  QColor color = control ? ToQColor(weak ? tokens.control_edge_weak
                                          : tokens.control_edge)
                         : style.normalColor();
  if (!control && style.useDataDefinedColors()) {
    const QtNodes::ConnectionId id = cgo.connectionId();
    const QtNodes::NodeDataType type =
        cgo.graphModel()
            .portData(id.outNodeId, QtNodes::PortType::Out, id.outPortIndex,
                      QtNodes::PortRole::DataType)
            .value<QtNodes::NodeDataType>();
    color = style.normalColor(type.id);
  }
  if (cgo.isSelected()) {
    color = control ? color.darker() : style.selectedColor();
  }
  const double width =
      weak ? style.lineWidth() * kWeakControlEdgeWidthRatio : style.lineWidth();
  QPen pen(color, width);
  painter->setPen(pen);
  painter->setBrush(Qt::NoBrush);
  painter->drawPath(CubicPath(cgo));

  const double radius = style.pointDiameter() * kEndpointRadiusFactor;
  painter->setPen(Qt::NoPen);
  painter->setBrush(color);
  painter->drawEllipse(cgo.endPoint(QtNodes::PortType::Out), radius, radius);
  painter->drawEllipse(cgo.endPoint(QtNodes::PortType::In), radius, radius);
}

QPainterPath ControlConnectionPainter::getPainterStroke(
    QtNodes::ConnectionGraphicsObject const& cgo) const {
  QPainterPathStroker stroker;
  stroker.setWidth(kStrokeWidth);
  return stroker.createStroke(CubicPath(cgo));
}
