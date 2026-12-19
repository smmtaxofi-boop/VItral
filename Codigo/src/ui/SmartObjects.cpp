#include "MainWindow.h"
#include "SmartFilters.h"
#include "layers/LayerOperations.h"
#include "core/DeepImage.h"
#include "persistence/ProjectStore.h"
#include <QFileDialog>
#include <QMenu>
#include <QMessageBox>
#include <QProgressDialog>
#include <QFutureWatcher>
#include <QtConcurrent/QtConcurrentRun>
#include <QTabWidget>
#include <atomic>
#include <cmath>

namespace compositor {
namespace {
// Keep the original layer tiles when the child has no compositing work.
Layer appearance(Document source,QWidget* window){
    source.selection.reset();
    validateDocument(source);
    Layer result;
    result.smartContent=std::make_shared<const Document>(std::move(source));
    const auto& doc=*result.smartContent;
    if(doc.layers.size()==1){
        const auto& only=doc.layers.front();
        if(only.visible&&only.raster&&only.opacity==1&&!only.mask&&!only.effects.active()&&
           only.transform==Transform{0,0,double(doc.width),double(doc.height)}&&
           only.raster->width==doc.width&&only.raster->height==doc.height){
            result.raster=only.raster;
            result.deep=only.deep;
            return result;
        }
    }
    QProgressDialog progress("Componiendo objeto inteligente…","Cancelar",0,0,window);
    progress.setWindowModality(Qt::ApplicationModal);
    std::atomic_bool stop=false;
    QFutureWatcher<void> job;
    QObject::connect(&progress,&QProgressDialog::canceled,&progress,[&]{stop=true;});
    QObject::connect(&job,&QFutureWatcher<void>::finished,&progress,&QDialog::accept);
    std::exception_ptr error;
    job.setFuture(QtConcurrent::run([&]{
        try{
            auto cancel=[&]{return stop.load();};
            if(std::any_of(doc.layers.begin(),doc.layers.end(),[](const Layer& l){return bool(l.deep);})){
                result.deep=SoftwareRenderer().renderDeep(doc,0,0,doc.width,doc.height,cancel);
                result.raster=rasterFromDeep(*result.deep,cancel);
            }else{
                auto raster=std::make_shared<Raster>(*Raster::filled(doc.width,doc.height,{}));
                size_t index=0;
                for(int y=0;y<doc.height;y+=256)for(int x=0;x<doc.width;x+=256){
                    if(cancel())return;
                    auto tile=SoftwareRenderer().render(doc,x,y,std::min(256,doc.width-x),std::min(256,doc.height-y));
                    raster->tiles[index++]=tile->tiles.front();
                }
                result.raster=raster;
            }
        }catch(...){error=std::current_exception();}
    }));
    if(!job.isFinished()&&progress.exec()!=QDialog::Accepted)stop=true;
    job.waitForFinished();
    if(stop)throw std::runtime_error("Operación cancelada");
    if(error)std::rethrow_exception(error);
    return result;
}

Transform placed(const Transform& outer,const Document& source,Transform inner){
    const auto center=outer.fromUnit({(inner.x+inner.width/2)/source.width,(inner.y+inner.height/2)/source.height});
    const double sx=outer.width/source.width,sy=outer.height/source.height;
    if(std::abs(sx-sy)>1e-7&&std::abs(std::remainder(inner.rotation,180.))>1e-7)
        throw std::runtime_error("Recupera la proporción original antes de separar capas giradas.");
    inner.width*=sx;inner.height*=sy;
    inner.x=center.x-inner.width/2;inner.y=center.y-inner.height/2;
    inner.rotation=outer.rotation+(outer.flipX!=outer.flipY?-inner.rotation:inner.rotation);
    inner.flipX^=outer.flipX;inner.flipY^=outer.flipY;
    return inner;
}
}

void MainWindow::makeSmartObject(){
    auto* project=current();
    if(!project||!project->document||!active()||!canEditLayers())return;
    const auto& doc=*project->document;
    auto selection=layerSelection();
    std::unordered_set<std::string> ids(selection.ids.begin(),selection.ids.end());
    ids.insert(project->active);
    for(const auto& layer:doc.layers)if(layer.group&&ids.contains(layer.id))
        ids.merge(layers::descendants(doc,layer.id));
    Document source;
    source.id=newId();source.width=doc.width;source.height=doc.height;source.resolution=doc.resolution;
    source.cmykProfile=doc.cmykProfile;
    std::optional<std::string> parent;
    size_t position=0;
    for(size_t i=0;i<doc.layers.size();++i){
        auto layer=doc.layers[i];
        if(!layer.maskSourceId.empty()&&ids.contains(layer.id)!=ids.contains(layer.maskSourceId))
            throw std::runtime_error("Incluye la máscara de recorte y sus capas en la selección.");
        if(!ids.contains(layer.id))continue;
        if(!ids.contains(layer.parentId)){
            if(parent&&*parent!=layer.parentId)throw std::runtime_error("Selecciona capas del mismo grupo.");
            parent=layer.parentId;layer.parentId.clear();
        }
        position=i-source.layers.size();
        source.layers.push_back(std::move(layer));
    }
    if(source.layers.empty())return;
    Transform placement{0,0,double(doc.width),double(doc.height)};
    const bool single=source.layers.size()==1&&active()->raster;
    if(single){
        auto& item=source.layers.front();
        placement=item.transform;
        source.width=item.raster->width;source.height=item.raster->height;
        item.transform={0,0,double(source.width),double(source.height)};
        item.opacity=1;item.visible=true;item.blend=Blend::Normal;item.mask.reset();item.effects={};
    }
    if(!single&&source.layers.size()==1&&source.layers.front().group)
        throw std::runtime_error("El grupo está vacío.");
    auto object=appearance(std::move(source),this);
    object.id=newId();object.parentId=parent.value_or("");object.transform=placement;
    object.name=active()->name+" · Objeto inteligente";
    if(single){
        object.visible=active()->visible;object.opacity=active()->opacity;object.blend=active()->blend;
        object.mask=active()->mask;object.effects=active()->effects;
    }
    edit("Crear objeto inteligente",[&](Document& target){
        std::erase_if(target.layers,[&](const Layer& layer){return ids.contains(layer.id);});
        target.layers.insert(target.layers.begin()+std::ptrdiff_t(position),object);
        project->active=object.id;project->selected={object.id};project->maskSelected=false;
    });
}

void MainWindow::openSmartObject(){
    if(!active()||!active()->smartContent)return;
    auto source=active()->smartContent;
    auto* owner=current()->canvas;
    for(const auto& tab:projects_)if(tab->smartOwner==owner&&tab->smartSource==source){
        tabs_->setCurrentWidget(tab->page);return;
    }
    auto& child=addProject(*source,QString::fromStdString(active()->name),false);
    child.smartOwner=owner;child.smartSource=source;
}

void MainWindow::updateSmartObject(EditorProject& owner,const std::shared_ptr<const Document>& previous,Document source){
    if(!owner.document||owner.projectBusy||owner.importing)throw std::runtime_error("El documento de origen está ocupado.");
    source.id=previous->id;
    auto rendered=appearance(std::move(source),this);
    auto next=*owner.document;
    bool found=false;
    for(auto& layer:next.layers)if(layer.smartContent==previous){
        layer.smartContent=rendered.smartContent;layer.raster=rendered.raster;layer.deep=rendered.deep;
        if(!layer.smartFilters.empty())ui::renderSmartFilters(layer,{});
        found=true;
    }
    if(!found)throw std::runtime_error("El original cambió. Guarda una copia del contenido con Guardar como.");
    validateDocument(next);
    owner.history.begin("Actualizar objeto inteligente",owner.document,owner.active);
    try{owner.document=std::move(next);owner.history.end(owner.document,owner.active);}
    catch(...){if(auto old=owner.history.cancel())owner.document=std::move(old->document);throw;}
    if(current()->smartSource==previous)current()->smartSource=rendered.smartContent;
    owner.canvas->invalidateComposite();
    refresh();
}

bool MainWindow::saveSmartObject(EditorProject& child){
    for(const auto& owner:projects_)if(child.smartOwner&&owner->canvas==child.smartOwner){
        updateSmartObject(*owner,child.smartSource,*child.document);
        child.history.markSaved();refresh();return true;
    }
    throw std::runtime_error("El documento de origen está cerrado. Usa Guardar como.");
}

void MainWindow::unpackSmartObject(){
    if(!active()||!active()->smartContent)return;
    const auto original=*active();
    if(!original.smartFilters.empty())throw std::runtime_error("Quita los filtros inteligentes o rasteriza el objeto antes de separarlo.");
    const auto& source=*original.smartContent;
    if(source.layers.empty())throw std::runtime_error("El objeto está vacío.");
    auto children=source.layers;
    std::unordered_map<std::string,std::string> ids;
    for(auto& child:children)ids.emplace(child.id,newId());
    const bool group=children.size()!=1||!children.front().raster;
    if(group&&(original.effects.active()||original.blend!=Blend::Normal||!original.maskSourceId.empty()))
        throw std::runtime_error("Quita los efectos, la fusión o el recorte del objeto antes de separar las capas.");
    for(auto& child:children){
        child.id=ids.at(child.id);
        child.parentId=child.parentId.empty()?(group?original.id:original.parentId):ids.at(child.parentId);
        if(!child.maskSourceId.empty())child.maskSourceId=ids.at(child.maskSourceId);
        child.transform=placed(original.transform,source,child.transform);
        if(child.mask&&child.mask->placement)child.mask->placement=placed(original.transform,source,*child.mask->placement);
    }
    edit("Convertir a capas",[&](Document& doc){
        auto at=std::find_if(doc.layers.begin(),doc.layers.end(),[&](const Layer& layer){return layer.id==original.id;});
        if(group){
            at->group=true;at->smartContent.reset();at->raster.reset();at->deep.reset();
            doc.layers.insert(at+1,children.begin(),children.end());
        }else{
            auto& only=children.front();
            only.id=original.id;only.opacity*=original.opacity;only.visible=only.visible&&original.visible;
            if(original.mask)only.mask=original.mask;
            if(original.effects.active())only.effects=original.effects;
            if(original.blend!=Blend::Normal)only.blend=original.blend;
            only.maskSourceId=original.maskSourceId;
            *at=std::move(only);
        }
    });
}

void MainWindow::setupSmartObjects(QMenu* menu){
    auto* smart=menu->addMenu("Objetos inteligentes");
    auto add=[this,smart](QString title,QString key,auto run){
        auto* command=smart->addAction(title);
        command->setToolTip(title);
        if(!key.isEmpty())command->setShortcut(QKeySequence(key));
        addAction(command);
        connect(command,&QAction::triggered,this,[this,run]{
            if(!canEditLayers())return;
            try{run();}catch(const std::exception& error){QMessageBox::warning(this,"Objeto inteligente",QString::fromUtf8(error.what()));}
        });
        return command;
    };
    auto* make=add("Convertir en objeto inteligente","Ctrl+Alt+Shift+O",[this]{makeSmartObject();});
    add("Editar contenido",{},[this]{openSmartObject();});
    add("Duplicar enlazado",{},[this]{if(active()&&active()->smartContent)layerCommand(3);});
    add("Convertir a capas",{},[this]{unpackSmartObject();});
    add("Rasterizar",{},[this]{
        if(active()&&active()->smartContent)edit("Rasterizar objeto",[this](Document&){active()->smartFilters.clear();active()->smartContent.reset();});
    });
    add("Reemplazar contenido…",{},[this]{
        if(!active()||!active()->smartContent)return;
        auto source=active()->smartContent;
        const auto path=QFileDialog::getOpenFileName(this,"Reemplazar contenido",{},"Imagen (*.png *.jpg *.jpeg *.bmp *.tif *.tiff)");
        if(path.isEmpty())return;
        auto codec=makeWicProjectCodec();
        Layer image;image.id=newId();image.name="Imagen";
        image.raster=codec.readColor(std::filesystem::path(path.toStdWString()));
        if(!image.raster)throw std::runtime_error("No se pudo leer la imagen.");
        Document content;content.width=image.raster->width;content.height=image.raster->height;
        image.transform={0,0,double(content.width),double(content.height)};content.layers={image};
        updateSmartObject(*current(),source,std::move(content));
    });
    connect(smart,&QMenu::aboutToShow,this,[this,smart,make]{
        for(auto* command:smart->actions())command->setEnabled(canEditLayers()&&active()&&(command==make||active()->smartContent));
    });
}
}
