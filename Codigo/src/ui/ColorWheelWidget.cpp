#include "ColorWheelWidget.h"
#include "Theme.h"
#include <QRegularExpressionValidator>
#include <QPainter>
#include <QMouseEvent>
#include <QSettings>
#include <algorithm>
#include <cmath>
#include <numbers>

namespace compositor::ui {
namespace {
constexpr auto key="palette/recent";
const QPointF center(116,100);
const QRectF tone(59,43,114,114);
QPointF spot(int index){return {14.+28*(index%6),274.+28*(index/6)};}
}
ColorWheelWidget::ColorWheelWidget(QWidget* parent):QWidget(parent){
    setFixedSize(232,316);
    hex_=new QLineEdit(this);
    hex_->setGeometry(36,208,196,28);
    hex_->setAccessibleName("Color HEX");
    hex_->setValidator(new QRegularExpressionValidator(QRegularExpression("#?[0-9a-fA-F]{6}"),hex_));
    connect(hex_,&QLineEdit::editingFinished,this,[this]{
        QString text=hex_->text();
        if(!text.startsWith('#'))text.prepend('#');
        QColor next(text);next.setAlpha(alpha_);
        if(next.isValid())choose(next);
    });
    setAccessibleName("Hue, saturation, brightness and recent colors");
    for(const auto& name:QSettings().value(key).toStringList()){
        const QColor c(name);
        if(c.isValid()&&!recent_.contains(c.name(QColor::HexArgb)))recent_.append(c.name(QColor::HexArgb));
        if(recent_.size()==12)break;
    }
}
void ColorWheelWidget::sync(QColor c){
    if(drag_!=Drag::None)return;
    active_=c.toRgb();
    hex_->setText(c.name().toUpper());
    if(c.hsvHue()>=0)hue_=c.hsvHue();
    saturation_=c.hsvSaturation();value_=c.value();alpha_=c.alpha();update();
}
void ColorWheelWidget::remember(QColor c){
    const auto name=c.name(QColor::HexArgb);
    if(!recent_.isEmpty()&&recent_.first()==name)return;
    recent_.removeAll(name);recent_.prepend(name);
    if(recent_.size()>12)recent_.removeLast();
    QSettings().setValue(key,recent_);update();
}
void ColorWheelWidget::paintEvent(QPaintEvent*){
    QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
    QConicalGradient hues(center,0);
    for(int i=0;i<=6;++i)hues.setColorAt(i/6.,QColor::fromHsv(i*60%360,255,255));
    p.setPen(QPen(QBrush(hues),12));p.drawEllipse(center,94,94);
    QLinearGradient sat(tone.topLeft(),tone.topRight());
    sat.setColorAt(0,Qt::white);sat.setColorAt(1,QColor::fromHsv(hue_,255,255));p.fillRect(tone,sat);
    QLinearGradient light(tone.topLeft(),tone.bottomLeft());
    light.setColorAt(0,Qt::transparent);light.setColorAt(1,Qt::black);p.fillRect(tone,light);
    const double a=hue_*std::numbers::pi/180.;
    for(auto point:{center+QPointF(94*std::cos(a),-94*std::sin(a)),tone.topLeft()+QPointF(114*saturation_/255.,114*(255-value_)/255.)}){
        p.setPen(QPen(Qt::black,4));p.drawEllipse(point,5.,5.);
        p.setPen(QPen(Qt::white,2));p.drawEllipse(point,5.,5.);
    }
    p.setBrush(active_);p.setPen(QColor(theme::border));p.drawEllipse(QPointF(14,222),12,12);
    auto label=font();label.setPixelSize(theme::section);label.setLetterSpacing(QFont::AbsoluteSpacing,.6);
    p.setFont(label);p.setPen(QColor(theme::secondary));p.drawText(0,255,"RECIENTES");
    for(int i=0;i<recent_.size();++i){
        const QColor color(recent_[i]);
        p.setBrush(color);p.setPen(QColor(theme::border));p.drawEllipse(spot(i),10,10);
        if(color==active_){p.setBrush(Qt::NoBrush);p.setPen(QPen(QColor(theme::white),2));p.drawEllipse(spot(i),12,12);}
    }
}
void ColorWheelWidget::select(QPointF point){
    const auto d=point-center;
    if(drag_==Drag::Hue)hue_=(360+qRound(std::atan2(-d.y(),d.x())*180/std::numbers::pi))%360;
    else if(drag_==Drag::Tone){
        saturation_=std::clamp(qRound((point.x()-tone.left())*255/114),0,255);
        value_=255-std::clamp(qRound((point.y()-tone.top())*255/114),0,255);
    }
    active_=QColor::fromHsv(hue_,saturation_,value_,alpha_).toRgb();
    hex_->setText(active_.name().toUpper());update();
    if(property("previewWhileDragging").toBool())choose(active_);
}
void ColorWheelWidget::mousePressEvent(QMouseEvent* e){
    if(e->button()!=Qt::LeftButton)return;
    const auto pt=e->position(),d=pt-center;
    if(tone.contains(pt))drag_=Drag::Tone;
    else if(std::abs(std::hypot(d.x(),d.y())-94)<=7)drag_=Drag::Hue;
    else{
        for(int i=0;i<recent_.size();++i)if(QLineF(pt,spot(i)).length()<=11){
            choose(QColor(recent_[i]));
            break;
        }
        return;
    }
    select(pt);
}
void ColorWheelWidget::mouseMoveEvent(QMouseEvent* e){if(drag_!=Drag::None)select(e->position());}
void ColorWheelWidget::mouseReleaseEvent(QMouseEvent* e){
    if(drag_==Drag::None||e->button()!=Qt::LeftButton)return;
    select(e->position());drag_=Drag::None;
    choose(QColor::fromHsv(hue_,saturation_,value_,alpha_));
}
}
