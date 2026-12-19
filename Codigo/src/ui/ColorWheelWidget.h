#pragma once
#include <QWidget>
#include <QLineEdit>
#include <QColor>
#include <QStringList>

namespace compositor::ui {
class ColorWheelWidget final : public QWidget {
    Q_OBJECT
public:
    explicit ColorWheelWidget(QWidget* parent);
    void sync(QColor);
    void remember(QColor);
    void choose(QColor color){emit colorChanged(color);}
signals:
    void colorChanged(QColor color);
protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
private:
    enum class Drag { None, Hue, Tone } drag_=Drag::None;
    void select(QPointF);
    int hue_=0, saturation_=0, value_=0, alpha_=255;
    QStringList recent_;
    QLineEdit* hex_{};
    QColor active_;
};
}
