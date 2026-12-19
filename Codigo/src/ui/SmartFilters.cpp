#include "SmartFilters.h"
#include "SmartPixelSettings.h"
#include "MainWindow.h"
#include "AdjustmentDialog.h"
#include "LastFilterJob.h"
#include "editing/Selection.h"
#include "effects/Adjustments.h"
#include <QComboBox>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>
#include <QLabel>
#include <QTimer>
#include <cmath>

namespace compositor {
namespace {
void restorePixels(Layer& layer,const std::function<bool()>& cancelled){
    const auto& doc=*layer.smartContent;
    if(doc.layers.size()==1){
        const auto& original=doc.layers.front();
        if(original.visible&&original.opacity==1&&!original.mask&&!original.effects.active()&&original.raster&&
           original.raster->width==doc.width&&original.raster->height==doc.height&&
           original.transform==Transform{0,0,double(doc.width),double(doc.height)}){
            layer.raster=original.raster;layer.deep=original.deep;return;
        }
    }
    if(std::any_of(doc.layers.begin(),doc.layers.end(),[](const Layer& l){return bool(l.deep);})){
        layer.deep=SoftwareRenderer().renderDeep(doc,0,0,doc.width,doc.height,cancelled);
        layer.raster=rasterFromDeep(*layer.deep,cancelled);
    }else{
        layer.deep.reset();
        auto raster=std::make_shared<Raster>(*Raster::filled(doc.width,doc.height));
        size_t index=0;
        for(int y=0;y<doc.height;y+=256)for(int x=0;x<doc.width;x+=256){
            if(cancelled&&cancelled())throw std::runtime_error("Cancelado");
            auto tile=SoftwareRenderer().render(doc,x,y,std::min(256,doc.width-x),std::min(256,doc.height-y));
            raster->tiles[index++]=tile->tiles.front();
        }
        layer.raster=raster;
    }
}

WidePixel mixEffect(const SmartFilter& effect,int x,int y,int w,int h,WidePixel input,WidePixel output){
    double weight=effect.opacity;
    if(effect.mask){
        const auto& mask=*effect.mask;
        weight*=mask.pixel(int((x+.5)*mask.width/w),int((y+.5)*mask.height/h))/255.;
    }
    if(weight<=0)return input;
    if(effect.blend!=Blend::Normal&&input[3]>0&&output[3]>0){
        auto a=input,b=output;
        for(int i=0;i<3;++i){a[i]/=a[3];b[i]/=b[3];}
        a[3]=b[3]=1;
        const auto mixed=blendWidePixel(a,b,effect.blend);
        for(int i=0;i<3;++i)output[i]=mixed[i]*output[3];
    }
    for(int i=0;i<4;++i)output[i]=float(input[i]+weight*(output[i]-input[i]));
    return output;
}
}

std::shared_ptr<const GrayRaster> ui::smartSubject(const Raster& input,const std::function<bool()>& cancelled){
    auto mask=std::make_shared<GrayRaster>();
    mask->width=input.width;mask->height=input.height;
    mask->pixels.resize(size_t(input.width)*input.height);
    bool transparent=false;
    for(int y=0;y<input.height;++y){
        if(cancelled&&cancelled())throw std::runtime_error("Cancelado");
        for(int x=0;x<input.width;++x){
            const auto alpha=input.pixel(x,y).a;
            mask->pixels[size_t(y)*input.width+x]=alpha;
            transparent|=alpha<255;
        }
    }
    if(transparent)return mask;
    // Opaque photos have no silhouette. Estimate a background from the border.
    std::array<std::vector<int>,3> channels;
    auto sample=[&](int x,int y){
        const auto p=input.pixel(x,y);
        channels[0].push_back(p.r);channels[1].push_back(p.g);channels[2].push_back(p.b);
    };
    for(int x=0;x<input.width;++x){sample(x,0);sample(x,input.height-1);}
    for(int y=0;y<input.height;++y){sample(0,y);sample(input.width-1,y);}
    std::array<int,3> background{};
    for(int i=0;i<3;++i){
        auto& values=channels[i];auto middle=values.begin()+values.size()/2;
        std::nth_element(values.begin(),middle,values.end());background[i]=*middle;
    }
    for(int y=0;y<input.height;++y){
        if(cancelled&&cancelled())throw std::runtime_error("Cancelado");
        for(int x=0;x<input.width;++x){
            const auto p=input.pixel(x,y);
            const double distance=std::hypot(p.r-background[0],p.g-background[1],p.b-background[2]);
            mask->pixels[size_t(y)*input.width+x]=uint8_t(std::clamp((distance-12)*4.,0.,255.));
        }
    }
    return mask;
}

void ui::renderSmartFilters(Layer& layer,const std::function<bool()>& cancelled,bool restoreSource){
    if(!layer.smartContent)throw std::runtime_error("Falta el objeto inteligente");
    if(restoreSource)restorePixels(layer,cancelled);
    const int w=layer.raster->width,h=layer.raster->height;
    auto check=[&]{if(cancelled&&cancelled())throw std::runtime_error("Cancelado");};
    const size_t start=restoreSource||layer.smartFilters.empty()?0:layer.smartFilters.size()-1;
    for(size_t index=start;index<layer.smartFilters.size();++index){
        check();
        const auto& effect=layer.smartFilters[index];
        if(!effect.visible||effect.opacity==0)continue;
        const bool mix=effect.mask||effect.opacity!=1||effect.blend!=Blend::Normal;
        filters::Request job;
        const bool pixel=readPixelSettings(effect,job);
        job.limits.cancelled=cancelled;
        if(pixel){
            using K=filters::Kind;
            if(layer.deep&&(job.kind==K::LensCorrection||job.kind==K::ReduceNoise||job.kind==K::ContentAwareFill||
                job.kind==K::RimLight||job.kind==K::VolumetricLight||
                (job.kind==K::CameraRaw&&filters::cameraRawNeedsEightBit(job.cameraRaw)))){
                if(layer.deep->isHdr())throw std::runtime_error("Este filtro requiere una copia de 8 bits.");
                layer.raster=rasterFromDeep(*layer.deep,cancelled);
                layer.deep.reset();
            }
            for(auto* point:{&job.settings.progressiveStart,&job.settings.progressiveEnd,&job.settings.rgbSplitCenter,&job.settings.volumetric.center})
                if(*point)*point=Point{(*point)->x*w,(*point)->y*h};
        }
        if(layer.deep){
            job.cameraRawView.seed=job.seed;
            auto output=pixel?filters::runDeepPixels(job.kind,*layer.deep,job.settings,1.,job.seed,nullptr,job.limits,job.cameraRaw,job.cameraRawView,{true,true,true,true})
                             :effects::applyAdjustment(layer.deep,effect.settings,nullptr,{},cancelled);
            if(mix){
                auto mixed=std::make_shared<DeepImage>(*output);
                for(int y=0;y<h;++y){
                    check();
                    for(int x=0;x<w;++x)mixed->setPixel(x,y,mixEffect(effect,x,y,w,h,layer.deep->pixel(x,y),output->pixel(x,y)));
                }
                output=mixed;
            }
            layer.deep=output;
        }else{
            std::shared_ptr<const Raster> output;
            using K=filters::Kind;
            if(!pixel)output=effects::applyAdjustment(layer.raster,effect.settings,nullptr,{},cancelled);
            else if(job.kind==K::CameraRaw||job.kind==K::RimLight||job.kind==K::VolumetricLight||job.kind==K::ContentAwareFill){
                job.source=layer.raster;job.canvasWidth=w;job.canvasHeight=h;job.transform={0,0,double(w),double(h)};
                if(job.kind==K::ContentAwareFill){
                    if(!effect.mask)throw std::runtime_error("Relleno necesita una máscara de selección.");
                    auto area=std::make_shared<GrayRaster>();
                    area->width=w;area->height=h;area->pixels.resize(size_t(w)*h);
                    for(int y=0;y<h;++y){
                        check();
                        for(int x=0;x<w;++x)area->pixels[size_t(y)*w+x]=effect.mask->pixel(
                            int((x+.5)*effect.mask->width/w),int((y+.5)*effect.mask->height/h))?255:0;
                    }
                    job.selection=filters::SourceSelection{area};
                }
                if(job.kind==K::RimLight)job.subjectMask=smartSubject(*job.source,cancelled);
                if(job.kind==K::VolumetricLight){
                    auto scene=std::make_shared<filters::VolumetricLightInputs>();
                    scene->subject=smartSubject(*job.source,cancelled);
                    job.volumetric=scene;
                }
                output=filters::apply(job).raster;
            }else output=filters::runPixels(job.kind,*layer.raster,job.settings,1.,job.seed,nullptr,job.limits,{true,true,true,true});
            if(mix){
                auto mixed=std::make_shared<Raster>(*output);
                auto wide=[](Pixel p){return WidePixel{p.r/255.f,p.g/255.f,p.b/255.f,p.a/255.f};};
                auto byte=[](float value){return uint8_t(std::clamp(std::lround(value*255),0L,255L));};
                size_t n=0;
                for(int top=0;top<h;top+=256)for(int left=0;left<w;left+=256){
                    check();
                    auto tile=std::make_shared<Raster::Tile>();
                    for(int y=top;y<std::min(top+256,h);++y)for(int x=left;x<std::min(left+256,w);++x){
                        auto value=mixEffect(effect,x,y,w,h,wide(layer.raster->pixel(x,y)),wide(output->pixel(x,y)));
                        tile->pixels[size_t(y-top)*256+x-left]={byte(value[0]),byte(value[1]),byte(value[2]),byte(value[3])};
                    }
                    mixed->tiles[n++]=tile;
                }
                output=mixed;
            }
            layer.raster=output;
        }
    }
    if(layer.deep)layer.raster=rasterFromDeep(*layer.deep,cancelled);
}

void MainWindow::changeSmartFilters(std::vector<SmartFilter> stack){
    auto* project=current();
    if(!project||!active()||!active()->smartContent||!canEditLayers()||editPanel_)return;
    auto original=*active();
    if(stack==original.smartFilters)return;
    QPointer<NativeCanvas> token=project->canvas;
    ui::LastFilterJob::Host host;
    host.settled=[this,token,project]{
        if(token){project->projectBusy=false;refresh(false,false);}
    };
    host.error=[this](const QString& message){QMessageBox::warning(this,"Filtros inteligentes",message);};
    host.commit=[this,token,project,original](Layer result){
        if(!token||current()!=project||!active()||*active()!=original)return;
        edit("Filtros inteligentes",[&](Document&){*active()=std::move(result);});
    };
    project->projectBusy=true;
    if(auto* list=findChild<QListWidget*>("smartFilterList"))list->setProperty("pendingStack",true);
    refresh(false,false);
    try{
        new ui::LastFilterJob([original,stack=std::move(stack)](std::function<bool()> cancelled){
            auto result=original;
            result.smartFilters=stack;
            ui::renderSmartFilters(result,cancelled);
            return result;
        },std::move(host),this,project,"Actualizando filtros…");
    }catch(...){project->projectBusy=false;refresh();throw;}
}

ui::EditPanelSession* editPixelStack(QWidget*,const Document&,const Layer&,int,filters::Request,ui::EditPanelHost);
void MainWindow::editSmartFilter(int index){
    if(editPanel_||!active()||!canEditLayers()||index<0||size_t(index)>=active()->smartFilters.size())return;
    auto* project=current();
    const auto effect=active()->smartFilters[size_t(index)];
    AdjustmentDialogOptions options;
    options.smartIndex=index;options.initialAdjustmentJson=effect.settings;
    filters::Request job;
    const bool pixel=ui::readPixelSettings(effect,job);
    auto host=makeEditPanelHost(*project,*project->document,"Editar "+effect.name);
    if(pixel)editPanel_=editPixelStack(this,*project->document,*active(),index,job,std::move(host));
    else editPanel_=openAdjustmentPanel(this,*project->document,project->active,QString::fromStdString(effect.name),
                                   false,false,options,std::move(host));
    if(effect.name=="Replace Color"){
        editPanel_->setProperty("samplesReplacement",true);
        setPickMode(false);project->canvas->dropper.cancel();
    }
    refresh(false,false);
}

namespace {
class FilterList final:public QListWidget {
public:
    std::string owner;
    std::vector<SmartFilter> shown;
    QComboBox* blend{};
    QSpinBox* opacity{};
    void syncRow(){
        const int row=currentRow();
        if(row<0||size_t(row)>=shown.size())return;
        QSignalBlocker blockBlend(blend),blockOpacity(opacity);
        blend->setCurrentIndex(int(shown[size_t(row)].blend));
        opacity->setValue(int(std::lround(shown[size_t(row)].opacity*100)));
    }
};
}

void MainWindow::setupSmartFilters(QVBoxLayout* layout){
    auto* panel=new QWidget;
    panel->setObjectName("smartFiltersPanel");
    auto* column=new QVBoxLayout(panel);
    column->setContentsMargins(8,2,8,2);column->setSpacing(3);
    auto* list=new FilterList;
    list->setObjectName("smartFilterList");
    list->setAccessibleName("Filtros inteligentes");
    list->setToolTip("Doble clic para editar · Arrastra para reordenar");
    list->setDragDropMode(QAbstractItemView::InternalMove);
    list->setDefaultDropAction(Qt::MoveAction);
    list->setFixedHeight(62);
    column->addWidget(new QLabel("FILTROS INTELIGENTES"));
    column->addWidget(list);
    auto* controls=new QHBoxLayout;
    list->blend=new QComboBox;
    list->blend->setAccessibleName("Fusión del filtro");
    list->blend->setMinimumWidth(0);
    list->blend->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    for(auto name:blendNames)list->blend->addItem(name);
    list->opacity=new QSpinBox;
    list->opacity->setRange(0,100);list->opacity->setSuffix("%");
    list->opacity->setAccessibleName("Opacidad del filtro");
    list->opacity->setKeyboardTracking(false);
    controls->addWidget(list->blend,1);controls->addWidget(list->opacity);
    auto* options=new QToolButton;
    options->setText("···");options->setAccessibleName("Opciones de filtro");
    options->setToolTip("Editar, enmascarar o eliminar filtro");
    options->setPopupMode(QToolButton::InstantPopup);
    auto* menu=new QMenu(options);options->setMenu(menu);
    controls->addWidget(options);column->addLayout(controls);
    layout->addWidget(panel);panel->hide();
    auto modify=[this,list](auto apply){
        if(!active()||active()->id!=list->owner||active()->smartFilters!=list->shown)return;
        const int row=list->currentRow();
        auto stack=list->shown;
        if(row<0||size_t(row)>=stack.size())return;
        apply(stack[size_t(row)]);
        changeSmartFilters(std::move(stack));
    };
    connect(list,&QListWidget::currentRowChanged,list,[list]{list->syncRow();});
    connect(list,&QListWidget::itemDoubleClicked,this,[this,list]{editSmartFilter(list->currentRow());});
    connect(list,&QListWidget::itemChanged,this,[this,list](QListWidgetItem* item){
        if(!active()||active()->smartFilters!=list->shown)return;
        auto stack=list->shown;
        int row=list->row(item);
        if(row<0||size_t(row)>=stack.size())return;
        stack[size_t(row)].visible=item->checkState()==Qt::Checked;
        changeSmartFilters(std::move(stack));
    });
    connect(list->model(),&QAbstractItemModel::rowsMoved,this,[this,list](const QModelIndex&,int from,int,const QModelIndex&,int to){
        if(!active()||active()->smartFilters!=list->shown)return;
        auto stack=list->shown;
        auto effect=stack.at(size_t(from));stack.erase(stack.begin()+from);
        stack.insert(stack.begin()+(from<to?to-1:to),std::move(effect));
        changeSmartFilters(std::move(stack));
    });
    connect(list->blend,&QComboBox::activated,this,[modify](int index){modify([&](SmartFilter& f){f.blend=Blend(index);});});
    connect(list->opacity,&QSpinBox::editingFinished,this,[modify,list]{modify([&](SmartFilter& f){f.opacity=list->opacity->value()/100.;});});
    menu->addAction("Editar…",this,[this,list]{editSmartFilter(list->currentRow());});
    auto* mask=menu->addAction("Máscara desde selección",this,[this,modify]{
        if(!current()||!current()->document||!current()->document->selection)return;
        modify([&](SmartFilter& f){f.mask=editing::mappedCoverage(*current()->document,active()->transform,active()->raster->width,active()->raster->height);});
    });
    auto* removeMask=menu->addAction("Quitar máscara",this,[modify]{modify([](SmartFilter& f){f.mask.reset();});});
    connect(menu,&QMenu::aboutToShow,this,[this,mask,removeMask,list]{
        mask->setEnabled(current()&&current()->document&&current()->document->selection.has_value());
        const auto row=list->currentRow();
        const auto* entry=row>=0&&size_t(row)<list->shown.size()?&list->shown[size_t(row)]:nullptr;
        const bool fill=entry&&QJsonDocument::fromJson(QByteArray::fromStdString(entry->settings)).object()
            .value("pixelFilter").toInt(-1)==int(filters::Kind::ContentAwareFill);
        removeMask->setEnabled(entry&&entry->mask&&!fill);
        removeMask->setToolTip(fill?"El relleno requiere una selección. Puedes sustituirla.":"Quitar máscara");
    });
    menu->addAction("Eliminar filtro",this,[this,list]{
        if(!active()||active()->smartFilters!=list->shown||list->currentRow()<0)return;
        auto stack=list->shown;
        stack.erase(stack.begin()+list->currentRow());changeSmartFilters(std::move(stack));
    });
}

void MainWindow::refreshSmartFilters(){
    auto* panel=findChild<QWidget*>("smartFiltersPanel");
    if(!panel)return;
    auto* list=static_cast<FilterList*>(panel->findChild<QListWidget*>("smartFilterList"));
    const auto* layer=active();
    if(!layer||!layer->smartContent||layer->smartFilters.empty()){
        panel->hide();list->shown.clear();list->owner.clear();return;
    }
    panel->show();panel->setEnabled(!current()->projectBusy&&!editPanel_);
    if(current()->projectBusy)return;
    if(list->owner==layer->id&&list->shown==layer->smartFilters&&!list->property("pendingStack").toBool())return;
    list->setProperty("pendingStack",false);
    const auto selected=list->currentItem()?list->currentItem()->data(Qt::UserRole).toString():QString{};
    QSignalBlocker block(list);
    list->owner=layer->id;list->shown=layer->smartFilters;list->clear();
    int row=0;
    for(const auto& effect:list->shown){
        auto* item=new QListWidgetItem(QString::fromStdString(effect.name)+(effect.mask?"  ◩":""),list);
        item->setData(Qt::UserRole,QString::fromStdString(effect.id));
        item->setCheckState(effect.visible?Qt::Checked:Qt::Unchecked);
        item->setFlags(item->flags()&~Qt::ItemIsDropEnabled);
        if(item->data(Qt::UserRole).toString()==selected)row=list->row(item);
    }
    list->setCurrentRow(row);list->syncRow();
}
}
