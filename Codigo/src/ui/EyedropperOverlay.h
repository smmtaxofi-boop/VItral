#pragma once
#include <QTimer>
#include <QElapsedTimer>
#include <QColor>
#include <QPointF>
#include <vector>
struct ID2D1DeviceContext;
namespace compositor {
class NativeCanvas;
class EyedropperOverlay {
public:
    explicit EyedropperOverlay(NativeCanvas&);
    void move(QPointF point);
    void press(QPointF point);
    QColor release(QPointF point);
    void cancel();
    void draw(ID2D1DeviceContext*);
    bool pressed() const { return held_; }
    bool visible() const { return active_; }
private:
    NativeCanvas& view_;
    QTimer timer_;
    QElapsedTimer clock_;
    QPointF tip_, anchor_;
    QColor sample_, original_;
    std::vector<QColor> colors_;
    std::vector<QPointF> positions_;
    bool active_=false, held_=false, closing_=false;
    int hover_=-1;
    QColor at(QPointF) const;
    void layout();
    void closeArc();
};
}
