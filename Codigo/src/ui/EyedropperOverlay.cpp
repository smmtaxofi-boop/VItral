#include "NativeCanvas.h"
#include "Theme.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <QLineF>

namespace compositor {
namespace {
using Microsoft::WRL::ComPtr;
struct Lab { double l,a,b; };
Lab lab(QColor c){
    auto linear=[](double v){return v<=.04045?v/12.92:std::pow((v+.055)/1.055,2.4);};
    auto f=[](double v){return v>.008856?std::cbrt(v):7.787*v+16./116;};
    const double r=linear(c.redF()),g=linear(c.greenF()),b=linear(c.blueF());
    const double x=f((.4124564*r+.3575761*g+.1804375*b)/.95047);
    const double y=f(.2126729*r+.7151522*g+.072175*b);
    const double z=f((.0193339*r+.119192*g+.9503041*b)/1.08883);
    return {116*y-16,500*(x-y),200*(y-z)};
}
// The canvas uploads these same premultiplied tiles to Direct2D. Ignore the
// checkerboard, guides and cursor, and convert back to straight RGB.
QColor straight(Pixel p){
    if(!p.a)return {};
    auto channel=[&](int v){return std::min(255,(v*255+p.a/2)/p.a);};
    return QColor(channel(p.r),channel(p.g),channel(p.b));
}
std::vector<QColor> dominant(const Raster& raster,QRect region){
    struct Bin { int n=0; double r=0,g=0,b=0; };
    std::vector<Bin> bins(4096);
    for(int y=region.top();y<=region.bottom();++y)for(int x=region.left();x<=region.right();++x){
        const auto c=straight(raster.pixel(x,y));
        if(!c.isValid())continue;
        auto& bin=bins[(c.red()>>4)*256+(c.green()>>4)*16+(c.blue()>>4)];
        ++bin.n;bin.r+=c.red();bin.g+=c.green();bin.b+=c.blue();
    }
    std::stable_sort(bins.begin(),bins.end(),[](auto& a,auto& b){return a.n>b.n;});
    std::vector<QColor> result;
    std::vector<Lab> selected;
    for(const auto& bin:bins){
        if(!bin.n||selected.size()==8)break;
        const QColor color(qRound(bin.r/bin.n),qRound(bin.g/bin.n),qRound(bin.b/bin.n));
        const auto v=lab(color);
        if(std::any_of(selected.begin(),selected.end(),[&](Lab p){return std::hypot(p.l-v.l,p.a-v.a,p.b-v.b)<12;}))continue;
        selected.push_back(v);result.push_back(color);
    }
    std::sort(result.begin(),result.end(),[](QColor a,QColor b){
        return a.hue()!=b.hue()?a.hue()<b.hue():lab(a).l<lab(b).l;
    });
    return result;
}
constexpr int delay=16, duration=140, fade=80;
}
EyedropperOverlay::EyedropperOverlay(NativeCanvas& view):view_(view){
    timer_.setTimerType(Qt::PreciseTimer);
    QObject::connect(&timer_,&QTimer::timeout,&view_,[this]{
        if(clock_.elapsed()>=(closing_?fade:duration+delay*(int(colors_.size())-1))){
            timer_.stop();
            if(closing_){colors_.clear();positions_.clear();closing_=false;}
        }
        view_.update();
    });
}
QColor EyedropperOverlay::at(QPointF pos) const{
    if(!view_.raster_||!view_.contentRect().contains(pos))return {};
    const auto p=view_.documentPoint(pos);
    if(p.x()<0||p.y()<0||p.x()>=view_.documentWidth_||p.y()>=view_.documentHeight_)return {};
    const int x=int(std::floor((p.x()-view_.rasterX_)/view_.rasterUnits_));
    const int y=int(std::floor((p.y()-view_.rasterY_)/view_.rasterUnits_));
    const auto& image=*view_.raster_;
    if(x<0||y<0||x>=image.width||y>=image.height)return {};
    const auto c=straight(image.pixel(x,y));
    return c.isValid()?c:QColor(Qt::transparent);
}
void EyedropperOverlay::move(QPointF point){
    tip_=point;hover_=-1;
    sample_=at(point);
    if(held_){
        for(size_t i=0;i<positions_.size();++i)
            if(QLineF(point,positions_[i]).length()<=12){hover_=int(i);sample_=colors_[i];break;}
    }
    active_=held_||sample_.isValid();
    if(active_)view_.setCursor(Qt::BlankCursor);
    else view_.setCursor(Qt::CrossCursor);
    view_.update();
}
void EyedropperOverlay::press(QPointF point){
    cancel();move(point);
    if(!active_)return;
    timer_.stop();closing_=false;
    held_=true;anchor_=point;original_=sample_;
    const auto p=view_.documentPoint(point);
    const double units=view_.rasterUnits_;
    // documentPoint already includes backing scale, pan and zoom.
    const QRectF area=QRectF(std::floor(p.x())-48,std::floor(p.y())-48,96,96)
        .intersected(QRectF(0,0,view_.documentWidth_,view_.documentHeight_));
    const QRectF tiles((area.left()-view_.rasterX_)/units,(area.top()-view_.rasterY_)/units,
                       area.width()/units,area.height()/units);
    colors_=dominant(*view_.raster_,tiles.toAlignedRect().intersected(QRect(0,0,view_.raster_->width,view_.raster_->height)));
    layout();clock_.start();timer_.start(16);
}
void EyedropperOverlay::layout(){
    positions_.clear();
    if(colors_.empty())return;
    const auto area=view_.contentRect().adjusted(16,16,-16,-16);
    if(area.isEmpty()){colors_.clear();return;}
    double best=1e20;
    for(int turn=0;turn<72;++turn){
        const double rotation=(turn%2?1:-1)*((turn+1)/2)*5.;
        std::vector<QPointF> trial;
        double dx=0,dy=0;
        for(int i=0;i<int(colors_.size());++i){
            const auto a=(-90+rotation+(colors_.size()==1?0:140.*i/(colors_.size()-1)-70))*std::numbers::pi/180.;
            auto p=anchor_+QPointF(72*std::cos(a),72*std::sin(a));
            trial.push_back(p);
            dx+=std::clamp(p.x(),area.left(),area.right())-p.x();
            dy+=std::clamp(p.y(),area.top(),area.bottom())-p.y();
        }
        const double score=dx*dx+dy*dy+std::abs(rotation)*.01;
        if(score>=best)continue;
        best=score;positions_=std::move(trial);
        if(!turn&&score==0)break;
    }
    // At corners a 140-degree fan cannot fit a 90-degree quadrant. Translate
    // the whole fan just enough to keep the outer circles selectable.
    QRectF bounds(positions_[0],QSizeF(.01,.01));
    for(auto p:positions_)bounds|=QRectF(p,QSizeF(.01,.01));
    const auto shift=QPointF(std::max(0.,area.left()-bounds.left())+std::min(0.,area.right()-bounds.right()),
                              std::max(0.,area.top()-bounds.top())+std::min(0.,area.bottom()-bounds.bottom()));
    for(auto& p:positions_)p+=shift;
}
void EyedropperOverlay::closeArc(){
    held_=false;hover_=-1;
    if(!colors_.empty()){closing_=true;clock_.restart();timer_.start(16);}
}
QColor EyedropperOverlay::release(QPointF point){
    move(point);
    const auto chosen=hover_>=0?colors_[hover_]:original_;
    closeArc();move(point);
    return chosen.alpha()?chosen:QColor{};
}
void EyedropperOverlay::cancel(){
    if(!active_&&!held_)return;
    if(held_)closeArc();
    active_=false;view_.unsetCursor();view_.update();
}
void EyedropperOverlay::draw(ID2D1DeviceContext* dc){
    if(!active_&&!closing_)return;
    ComPtr<ID2D1SolidColorBrush> brush;
    if(FAILED(dc->CreateSolidColorBrush(D2D1::ColorF(0u),&brush)))return;
    dc->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    auto ink=[&](QColor c,float alpha=1.f){
        brush->SetColor(D2D1::ColorF(c.redF(),c.greenF(),c.blueF(),alpha*c.alphaF()));
        return brush.Get();
    };
    const QColor white(ui::theme::white);
    const auto ms=clock_.isValid()?int(clock_.elapsed()):0;
    for(size_t i=0;i<colors_.size();++i){
        const float t=closing_?1.f:std::clamp((ms-delay*int(i))/float(duration),0.f,1.f);
        if(t<=0)continue;
        const auto pos=anchor_+(positions_[i]-anchor_)*(1-(1-t)*(1-t)*(1-t));
        const float r=int(i)==hover_?13.f:10.f;
        auto circle=D2D1::Ellipse(D2D1::Point2F(float(pos.x()),float(pos.y())),r,r);
        const float opacity=closing_?std::max(0.f,1.f-ms/float(fade)):t;
        for(int h=4;h>0;--h)dc->FillEllipse(D2D1::Ellipse({circle.point.x,circle.point.y+1},r+h,r+h),ink(Qt::black,.11f*opacity));
        dc->FillEllipse(circle,ink(colors_[i],opacity));
        dc->DrawEllipse(circle,ink(white,opacity),1.5f);
    }
    if(!active_)return;
    ComPtr<ID2D1Factory> factory;dc->GetFactory(&factory);
    ComPtr<ID2D1PathGeometry> path;ComPtr<ID2D1GeometrySink> sink;
    if(FAILED(factory->CreatePathGeometry(&path))||FAILED(path->Open(&sink)))return;
    const float x=float(tip_.x()),y=float(tip_.y());
    sink->BeginFigure({x,y},D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLine({x+21,y+4});
    sink->AddArc(D2D1::ArcSegment({x+4,y+21},{17,17},0,D2D1_SWEEP_DIRECTION_CLOCKWISE,D2D1_ARC_SIZE_LARGE));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    if(FAILED(sink->Close()))return;
    D2D1_MATRIX_3X2_F old;dc->GetTransform(&old);
    dc->SetTransform(D2D1::Matrix3x2F::Translation(0,1)*old);
    for(int i=4;i>=1;--i)dc->DrawGeometry(path.Get(),ink(Qt::black,.12f),2.f*i);
    dc->SetTransform(old);
    dc->FillGeometry(path.Get(),ink(sample_));
    dc->DrawGeometry(path.Get(),ink(white),2);
}
}
