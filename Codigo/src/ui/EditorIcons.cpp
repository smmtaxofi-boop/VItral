#include "EditorIcons.h"
#include "Theme.h"
#include <QApplication>
#include <QFont>
#include <QIconEngine>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>

namespace compositor::ui {
namespace {
class EditorIconEngine final : public QIconEngine {
public:
    explicit EditorIconEngine(EditorIcon icon) : icon_(icon) {}
    QIconEngine* clone() const override { return new EditorIconEngine(icon_); }
    void paint(QPainter* p, const QRect& rect, QIcon::Mode mode, QIcon::State state) override {
        const QColor color(mode==QIcon::Disabled?theme::secondary:state==QIcon::On?theme::white:theme::icon);
        switch(icon_){
        case EditorIcon::Move:paintToolSymbol(*p,"move",rect,color);return;
        case EditorIcon::Brush:paintToolSymbol(*p,"brush",rect,color);return;
        case EditorIcon::Eraser:paintToolSymbol(*p,"eraser",rect,color);return;
        case EditorIcon::Crop:paintToolSymbol(*p,"crop",rect,color);return;
        case EditorIcon::Type:paintToolSymbol(*p,"type",rect,color);return;
        case EditorIcon::Undo:paintToolSymbol(*p,"undo",rect,color);return;
        case EditorIcon::Redo:paintToolSymbol(*p,"redo",rect,color);return;
        case EditorIcon::Clone:paintToolSymbol(*p,"clone",rect,color);return;
        case EditorIcon::Shape:paintToolSymbol(*p,"shape",rect,color);return;
        case EditorIcon::Heal:paintToolSymbol(*p,"heal",rect,color);return;
        case EditorIcon::Gradient:paintToolSymbol(*p,"gradient",rect,color);return;
        case EditorIcon::Retouch:paintToolSymbol(*p,"retouch",rect,color);return;
        case EditorIcon::Hand:paintToolSymbol(*p,"hand",rect,color);return;
        case EditorIcon::Lasso:paintToolSymbol(*p,"lasso",rect,color);return;
        case EditorIcon::Wand:paintToolSymbol(*p,"wand",rect,color);return;
        case EditorIcon::Marquee:paintToolSymbol(*p,"marquee",rect,color);return;
        default:break;
        }
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        const auto side = qMin(rect.width(), rect.height());
        p->translate(rect.center().x() - side / 2.0, rect.center().y() - side / 2.0);
        p->scale(side / 24.0, side / 24.0);
        p->setPen(QPen(color, 1.75, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->setBrush(Qt::NoBrush);
        auto line = [&](double x1, double y1, double x2, double y2) { p->drawLine(QPointF(x1,y1), QPointF(x2,y2)); };
        auto path = [&](std::initializer_list<QPointF> points) {
            QPainterPath shape; bool first = true;
            for (const auto& point : points) { if (first) shape.moveTo(point); else shape.lineTo(point); first = false; }
            p->drawPath(shape);
        };
        switch (icon_) {
        case EditorIcon::EllipseMarquee: {
            auto pen=p->pen();pen.setDashPattern({2,2});p->setPen(pen);
            p->drawEllipse(QRectF(3,3,18,18));break;
        }
        case EditorIcon::Rectangle: p->drawRoundedRect(QRectF(3,5,18,14),1.5,1.5); break;
        case EditorIcon::Ellipse: p->drawEllipse(QRectF(3,5,18,14)); break;
        case EditorIcon::Line: line(5,19,19,5); break;
        default:break;
        case EditorIcon::Group:
            path({{3,20},{3,5},{10,5},{12,8},{21,8},{21,20},{3,20}});
            line(12,11,12,17); line(9,14,15,14); break;
        case EditorIcon::Mask: {
            QPainterPath shape; shape.setFillRule(Qt::OddEvenFill); shape.addRoundedRect(QRectF(3,5,18,14),2,2);
            shape.addEllipse(QRectF(8,8,8,8)); p->setBrush(color); p->setPen(Qt::NoPen); p->drawPath(shape); break;
        }
        case EditorIcon::Delete:
            path({{5,7},{6,21},{18,21},{19,7}}); line(3,5,21,5);
            path({{9,5},{9,2},{15,2},{15,5}}); line(10,9,10,17); line(14,9,14,17); break;
        case EditorIcon::Close: line(7,7,17,17); line(7,17,17,7); break;
        case EditorIcon::Minus: line(6,12,18,12); break;
        case EditorIcon::Maximize: p->drawRoundedRect(QRectF(5,5,14,14),2,2); break;
        case EditorIcon::Plus: line(5,12,19,12);line(12,5,12,19);break;
        case EditorIcon::Folder: path({{3,20},{3,5},{10,5},{12,8},{21,8},{21,20},{3,20}}); break;
        case EditorIcon::File: path({{5,3},{14,3},{19,8},{19,21},{5,21},{5,3}});path({{14,3},{14,8},{19,8}});break;
        case EditorIcon::ChevronDown: path({{7,10},{12,15},{17,10}});break;
        case EditorIcon::ChevronUp: path({{7,14},{12,9},{17,14}});break;
        case EditorIcon::ChevronLeft: path({{14,7},{9,12},{14,17}});break;
        case EditorIcon::ChevronRight: path({{10,7},{15,12},{10,17}});break;
        case EditorIcon::Object: {
            auto pen = p->pen(); pen.setDashPattern({2,2}); p->setPen(pen);
            p->drawRoundedRect(QRectF(3,3,15,15),1,1);
            pen.setStyle(Qt::SolidLine); p->setPen(pen); p->setBrush(QApplication::palette().color(QPalette::Window));
            path({{11,11},{22,15},{17,17},{15,22},{11,11}}); break;
        }
        case EditorIcon::Link:
            p->translate(12,12);p->rotate(-35);p->drawRoundedRect(QRectF(-4,-10,8,12),4,4);
            p->drawRoundedRect(QRectF(-4,-2,8,12),4,4);break;
        }
        p->restore();
    }
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        QPixmap result(size); result.fill(Qt::transparent); QPainter painter(&result);
        paint(&painter, QRect(QPoint{},size), mode, state); return result;
    }
private:
    EditorIcon icon_;
};
}
QIcon editorIcon(EditorIcon icon) { return QIcon(new EditorIconEngine(icon)); }
}
