#include "MainWindow.h"
#include "effects/Adjustments.h"
#include "SmartFilters.h"
#include "SmartPixelSettings.h"
#include <QListWidget>
#include "core/DeepImage.h"
#include <QCheckBox>
#include "VisualStyle.h"
#include "persistence/ProjectStore.h"
#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QTimer>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QDir>
#include <QFile>
#include <QScreen>
#include <QSettings>
#include <QDockWidget>
#include <QToolButton>
#include <QMenu>
#include <QLineEdit>
#include <QSlider>
#include "ColorWheelWidget.h"
#include <QPainter>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QDateTime>
#include <QTest>
#include <icm.h>
#include <cmath>

namespace {
QColor monitorExpectedColor(compositor::platform::DisplayProfile& destination,QColor canonical=QColor(35,65,90)){
    // The canonical fixture remains sRGB. Use Windows' CPU color engine as an
    // independent expectation for the displayed opaque pixel, not the D2D path.
    auto require=[](bool ok,const char* why){if(!ok)throw std::runtime_error(why);};
    wchar_t system[MAX_PATH]{};require(GetSystemDirectoryW(system,MAX_PATH)!=0,"Cannot locate the sRGB profile");
    auto source=compositor::platform::loadDisplayProfile(std::filesystem::path(system)/L"spool/drivers/color/sRGB Color Space Profile.icm");
    require(source.kind==compositor::platform::DisplayProfileKind::Icc,"System sRGB profile is invalid");
    PROFILE s{PROFILE_MEMBUFFER,source.icc.data(),DWORD(source.icc.size())},d{PROFILE_MEMBUFFER,destination.icc.data(),DWORD(destination.icc.size())};
    struct OpenProfile{HPROFILE value{};~OpenProfile(){if(value)CloseColorProfile(value);}};
    OpenProfile from{OpenColorProfileW(&s,PROFILE_READ,FILE_SHARE_READ,OPEN_EXISTING)},to{OpenColorProfileW(&d,PROFILE_READ,FILE_SHARE_READ,OPEN_EXISTING)};
    require(from.value&&to.value,"WCS cannot open the profile pair");
    HPROFILE profiles[]{from.value,to.value};DWORD intents[]{INTENT_RELATIVE_COLORIMETRIC,INTENT_RELATIVE_COLORIMETRIC};
    struct OpenTransform{HTRANSFORM value{};~OpenTransform(){if(value)DeleteColorTransform(value);}};
    OpenTransform transform{CreateMultiProfileTransform(profiles,2,intents,2,BEST_MODE,INDEX_DONT_CARE)};
    require(transform.value,"WCS cannot create the CPU profile transform");COLOR input{},output{};input.rgb={WORD(canonical.red()*257),WORD(canonical.green()*257),WORD(canonical.blue()*257)};
    require(TranslateColors(transform.value,&input,1,COLOR_RGB,&output,COLOR_RGB),"WCS CPU color translation failed");
    return {int(std::lround(output.rgb.red/257.)),int(std::lround(output.rgb.green/257.)),int(std::lround(output.rgb.blue/257.))};
}
}

namespace compositor {
void MainWindow::exerciseNativeUi(const QString&dir){
    QDir().mkpath(dir);if(!canvas())addFeasibilityDocument();QTest::qWait(150);
    auto require=[](bool ok,const char*error){if(!ok)throw std::runtime_error(error);};
    QJsonArray checks;auto passed=[&](const char*name){checks.append(name);QFile progress(dir+"/native-ui-progress.json");require(progress.open(QIODevice::WriteOnly),"UI progress evidence output failed");progress.write(QJsonDocument(QJsonObject{{"status","running"},{"completed_checks",checks}}).toJson());};
    canvas()->repaint();QTest::qWait(30);
    {
        auto* button=findChild<QToolButton*>("vitralFunctions");
        require(button&&button->isVisible()&&button->menu(),"Functions button missing");
        auto* menu=button->menu();
        menu->popup(button->mapToGlobal(QPoint(0,button->height())));
        QTest::qWait(100);
        menu->grab().save(dir+"/functions.png");
        menu->close();
        int count=0;
        const auto bound=commands_->listCommands();
        for(auto* item:menu->findChildren<QAction*>()){
            const auto id=item->data().toString();
            if(id.isEmpty())continue;
            if(std::none_of(bound.begin(),bound.end(),[&](const auto& cmd){return cmd.id==id;}))
                throw std::runtime_error(("Unbound function: "+id).toStdString());
            ++count;
        }
        require(count==29,"Missing quick actions");
        if(qEnvironmentVariableIsSet("VITRAL_TEST_LOCAL_PIPE")){
            auto* local=menu->actions().last();
            local->setChecked(true);
            QTest::qWait(5000);
            local->setChecked(false);
        }
        passed("Functions menu / 29 registered commands");
    }
    {
        auto* toggle=findChild<QToolButton*>("workspacePanels");
        auto* colors=findChild<QDockWidget*>("colorWheelDock");
        auto* layersDock=findChild<QDockWidget*>("layersDock");
        require(toggle&&toggle->isVisible()&&colors&&layersDock,"Missing sidebar toggle");
        const bool initialState=toggle->isChecked();
        const auto previousTool=tool_;
        auto toggleTo=[&](bool visible){
            if(toggle->isChecked()!=visible)QTest::mouseClick(toggle,Qt::LeftButton);
            QTest::qWait(220);
            require(colors->isVisible()==visible&&layersDock->isVisible()==visible,"Sidebar visibility mismatch");
        };
        toggleTo(false);
        const int expandedWidth=canvas()->width();
        grab().save(dir+"/sidebar-hidden.png");
        toggleTo(true);
        grab().save(dir+"/sidebar-open.png");
        require(canvas()->width()<expandedWidth&&tool_==previousTool,"Sidebar did not resize canvas or changed tool");
        toggleTo(initialState);
        passed("Color, brush and layers sidebar toggle / canvas width / tool preserved");
    }
    if(!canvas()->deviceReady())throw std::runtime_error("Native graphics device unavailable: "+canvas()->deviceError().toStdString());
    auto original=active()->transform;auto middle=canvas()->rect().center();
    QTest::mousePress(canvas(),Qt::LeftButton,Qt::NoModifier,middle);QTest::mouseMove(canvas(),middle+QPoint(23,11));QTest::mouseRelease(canvas(),Qt::LeftButton,Qt::NoModifier,middle+QPoint(23,11));
    require(active()->transform!=original&&current()->history.canUndo(),"Native pointer transaction failed");undo_->trigger();require(active()->transform==original,"Native undo failed");redo_->trigger();passed("mouse move / undo / redo");
    auto viewPoint=[&](Point p){auto at=canvas()->viewMapping().toView(p);return QPointF(at.x,at.y).toPoint();};
    if(qEnvironmentVariableIsSet("VITRAL_PICKER_CHECK")){
        selectTool(Tool::Brush);QTest::qWait(200);
        const auto count=current()->history.undoCount();
        const auto target=viewPoint({90,100});
        QTest::mouseMove(canvas(),target);
        QTest::keyPress(canvas(),Qt::Key_Control);QTest::qWait(50);
        QTest::mousePress(canvas(),Qt::LeftButton,Qt::ControlModifier,target);
        QTest::qWait(270);
        require(canvas()->dropper.pressed(),"Ctrl did not open picker");
        require(canvas()->captureRendered().save(dir+"/drop.png"),"Picker readback failed");
        QTest::mouseRelease(canvas(),Qt::LeftButton,Qt::ControlModifier,target);
        require(foreground_.rgb()==QColor(35,65,90).rgb(),"Incorrect exact color");
        const auto edge=viewPoint({450,200});
        QTest::mousePress(canvas(),Qt::LeftButton,Qt::ControlModifier,edge);QTest::qWait(280);
        require(canvas()->captureRendered().save(dir+"/arc.png"),"Arc readback failed");
        auto workspace=grab();
        { QPainter painter(&workspace);painter.drawImage(QRect(canvas()->mapTo(this,QPoint()),canvas()->size()),canvas()->captureRendered()); }
        require(workspace.save(dir+"/workspace.png"),"Workspace capture failed");
        require(canvas()->dropper.pressed(),"Rapid second press failed");
        QTest::mouseMove(canvas(),edge+QPoint(0,-72));
        QTest::mouseRelease(canvas(),Qt::LeftButton,Qt::ControlModifier,edge+QPoint(0,-72));
        QTest::keyRelease(canvas(),Qt::Key_Control);QTest::qWait(100);
        require(!canvas()->dropper.visible()&&!canvas()->dropper.pressed(),"Picker stuck after Ctrl");
        require(current()->history.undoCount()==count,"Eyedropper started a brush stroke");
        Document chart;chart.id=newId();chart.width=320;chart.height=240;
        Layer layer;layer.id=newId();layer.name="Colores";layer.transform={0,0,320,240};
        const Pixel stripes[]={{255,0,0,255},{255,128,0,255},{255,255,0,255},{0,255,0,255},
                               {0,255,255,255},{0,0,255,255},{128,0,255,255},{255,0,255,255}};
        std::vector<Pixel> pixels(320*240);
        for(size_t i=0;i<pixels.size();++i)pixels[i]=stripes[(i%320/12)%8];
        layer.raster=Raster::filled(320,240)->replacing(0,0,320,240,pixels.data(),320);
        chart.layers.push_back(layer);addProject(chart,"Paleta");
        selectTool(Tool::Brush);QTest::qWait(180);
        auto* view=canvas();view->zoomAt(1.6,view->rect().center());view->panBy({13,8});QTest::qWait(150);
        const QPoint anchor=viewPoint({160,120});
        QTest::keyPress(view,Qt::Key_Control);
        QTest::mousePress(view,Qt::LeftButton,Qt::ControlModifier,anchor);
        QTest::qWait(300);
        require(view->captureRendered().save(dir+"/eight.png"),"Eight-color arc capture failed");
        const QPoint first=anchor+QPoint(-68,-25);
        QTest::mouseMove(view,first);QTest::qWait(50);
        require(view->captureRendered().save(dir+"/highlight.png"),"Highlight capture failed");
        QTest::mouseRelease(view,Qt::LeftButton,Qt::ControlModifier,first);
        require(foreground_.rgb()==QColor(Qt::red).rgb(),"Drag did not pick the first hue");
        require(wheel_->findChild<QLineEdit*>()->text()=="#FF0000","HEX did not sync");
        require(QSettings().value("palette/recent").toStringList().value(0)=="#ffff0000","Missing recent color");
        QTest::mousePress(view,Qt::LeftButton,Qt::ControlModifier,anchor);
        QTest::keyClick(view,Qt::Key_Escape);
        QTest::mouseRelease(view,Qt::LeftButton,Qt::ControlModifier,anchor);
        require(!view->dropper.visible()&&foreground_.rgb()==QColor(Qt::red).rgb(),"Escape did not cancel");
        QTest::keyRelease(view,Qt::Key_Control);
        findChild<QSlider*>("sidebarSize")->setValue(67);
        findChild<QSlider*>("sidebarOpacity")->setValue(73);
        require(brushSettings_.radius==33.5&&std::abs(brushSettings_.opacity-.73)<.001,"Brush sliders not synchronized");
        passed("native picker");return;
    }
    selectTool(Tool::Marquee);auto start=viewPoint({20,20}),end=viewPoint({120,100});
    QTest::mousePress(canvas(),Qt::LeftButton,Qt::NoModifier,start);QTest::mouseMove(canvas(),end);QTest::mouseRelease(canvas(),Qt::LeftButton,Qt::NoModifier,end);
    require(current()->document->selection&&current()->document->selection->coverage->pixel(60,50)==255&&current()->document->selection->coverage->pixel(200,150)==0,"Native marquee coverage failed");
    undo_->trigger();require(!current()->document->selection,"Selection undo failed");redo_->trigger();require(current()->document->selection.has_value(),"Selection redo failed");passed("native marquee and selection history");
    edit("Deselect",[](Document&d){d.selection.reset();});
    selectTool(Tool::Brush);brushSettings_.radius=16;brushSettings_.hardness=.2;brushSettings_.opacity=.5;
    auto source=active()->raster;auto historyCount=current()->history.undoCount();Raster::resetMaterializationCount();
    for(int stroke=0;stroke<2;++stroke){auto a=viewPoint({260.+stroke*30,180}),b=viewPoint({290.+stroke*30,205});QTest::mousePress(canvas(),Qt::LeftButton,Qt::NoModifier,a);for(int i=1;i<=8;++i)QTest::mouseMove(canvas(),a+(b-a)*i/8);QTest::mouseRelease(canvas(),Qt::LeftButton,Qt::NoModifier,b);QTest::qWait(20);}
    require(active()->raster!=source&&current()->history.undoCount()==historyCount+2,"Native brush commits failed");
    const auto flattenCount=Raster::materializationCount();require(flattenCount==0,"Brush/UI forced full raster materialization");passed("two native brush strokes, one history step each, zero rgba materializations");
    // A tab switch cancels the original tab's live edit before its project changes.
    selectTool(Tool::Move);auto*owner=current();auto beforeMove=*owner->document;pointerBegin(QPointF(200,160),Qt::NoModifier);pointerUpdate(QPointF(240,180),Qt::NoModifier);Document blank;blank.id=newId();blank.width=32;blank.height=32;addProject(blank);
    require(*owner->document==beforeMove,"Tab switch did not cancel original transaction");closeProject(tabs_->currentIndex());passed("tab switch cancels captured transaction");
    {
        Document fixture;fixture.id=newId();fixture.width=fixture.height=32;
        Layer red;red.id=newId();red.transform={0,0,32,32};red.raster=Raster::filled(32,32,{160,0,0,255});
        fixture.layers={red};
        auto coverage=std::make_shared<GrayRaster>();coverage->width=coverage->height=32;
        coverage->pixels.assign(1024,255);coverage->pixels[0]=0;
        fixture.selection=Selection{coverage};
        auto& testProject=addProject(fixture);
        selectTool(Tool::Brush);
        const auto initial=*testProject.document;
        adjust("Replace Color",true);
        editPanel_->cancel();
        require(*testProject.document==initial&&!testProject.history.canUndo(),"New adjustment Cancel created history");
        auto replace=[&](bool layer){
            adjust("Replace Color",false);
            require(bool(editPanel_),"Replace Color panel unavailable");
            auto* window=editPanel_->panel();
            canvas()->fit();QTest::qWait(60);
            QTest::mouseClick(canvas(),Qt::LeftButton,Qt::ControlModifier,viewPoint({12,12}));
            window->findChild<ui::ColorWheelWidget*>()->choose(Qt::blue);
            for(auto* check:window->findChildren<QCheckBox*>())if(check->text()=="Como capa de ajuste")check->setChecked(layer);
            auto* confirm=window->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Apply);
            require(QTest::qWaitFor([&]{return confirm->isEnabled();},5000),"Replacement preview failed");
            require(*testProject.document==initial,"Preview mutated original");
            const auto shown=editPanel_->previewDocument();
            require(shown&&SoftwareRenderer().render(*shown,0,0,32,32)->pixel(2,2)==Pixel{0,0,160,255},"Replacement preview did not render");
            if(layer)window->grab().save(dir+"/replace-color.png");
            confirm->click();
            require(QTest::qWaitFor([&]{return !editPanel_;},5000),"Replace Color failed to commit");
        };
        replace(false);
        require(active()->raster->pixel(2,2)==Pixel{0,0,160,255}&&active()->raster->pixel(0,0)==Pixel{160,0,0,255},"Direct replacement / selection failed");
        undo_->trigger();require(*testProject.document==initial,"Replace Color undo failed");
        replace(true);
        require(testProject.document->layers.size()==2&&active()->mask&&active()->mask->raster->pixel(0,0)==0,"Replacement layer missing mask");
        auto json=active()->adjustmentJson;
        auto renderMode=[&](int mode,bool preserve,bool mask=false,bool exclude=false){
            auto root=QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
            auto data=root["replacement"].toObject();
            data["preserve"]=preserve;data["mode"]=mode;data["previewMask"]=mask;
            if(exclude)data["exclude"]=data["include"];
            root["replacement"]=data;
            root["hue"]=120;
            return effects::applyAdjustment(red.raster,QJsonDocument(root).toJson().toStdString())->pixel(0,0);
        };
        require(renderMode(0,false)==Pixel{0,0,255,255},"Exact color failed");
        require(renderMode(1,true)==Pixel{0,0,160,255},"Hue replacement failed");
        require(renderMode(2,true)==Pixel{160,0,0,255},"Saturation replacement failed");
        require(renderMode(3,true)==Pixel{255,0,0,255},"Lightness replacement failed");
        require(renderMode(4,true)==Pixel{0,160,0,255},"Relative replacement failed");
        require(renderMode(0,true,true)==Pixel{255,255,255,255}&&renderMode(0,true,true,true)==Pixel{0,0,0,255},"Range mask or exclusion failed");
        passed("Replace Color five modes / mask / sample exclusion");
        auto deep=makeDeep(1,1,DeepImage::Format::Unorm16);
        deep->setPixel(0,0,{.626f,0,0,1});
        auto result=effects::applyAdjustment(deep,json)->pixel(0,0);
        require(result[0]==0&&std::abs(result[2]-.626f)<.00003f,"16-bit replacement lost precision");
        ProjectStore disk(makeWicProjectCodec());
        auto file=std::filesystem::path(dir.toStdWString())/L"replace-color.compositor";
        disk.save(file,*testProject.document,testProject.active);
        auto loaded=disk.load(file);
        require(loaded.document.layers.back().adjustmentJson==json,"Replacement settings changed after reload");
        const auto composite=SoftwareRenderer().render(loaded.document,0,0,32,32);
        require(composite->pixel(2,2)==Pixel{0,0,160,255}&&composite->pixel(0,0)==Pixel{160,0,0,255},"Live adjustment mask mismatch");
        adjust({},true,true);
        editPanel_->panel()->findChild<ui::ColorWheelWidget*>()->choose(Qt::green);
        editPanel_->cancel();
        require(active()->adjustmentJson==json,"Cancel changed live replacement");
        undo_->trigger();require(*testProject.document==initial,"Replacement layer undo failed");
        redo_->trigger();require(active()->adjustmentJson==json,"Replacement layer redo failed");
        undo_->trigger();closeProject(tabs_->currentIndex());
        passed("Replace Color direct / selection / shadows / 16-bit / layer / save / reopen / cancel / undo / redo");
    }
    {
        Document fixture;fixture.id=newId();fixture.width=fixture.height=32;
        Layer item;item.id=newId();item.transform={0,0,32,32};item.raster=Raster::filled(32,32,{100,30,10,255});
        fixture.layers={item};
        auto& parentProject=addProject(fixture);
        makeSmartObject();
        require(active()&&active()->smartContent&&active()->raster==item.raster,"Smart source lost original");
        edit("Scale to 10%",[&](Document&){active()->transform.width=active()->transform.height=3.2;});
        edit("Restore scale",[&](Document&){active()->transform.width=active()->transform.height=32;});
        require(SoftwareRenderer().render(*parentProject.document,0,0,32,32)->rgba()==item.raster->rgba(),"Smart scale round trip");
        layerCommand(3);
        require(parentProject.document->layers.size()==2&&active()->smartContent,"Linked duplication failed");
        openSmartObject();
        require(current()!=&parentProject&&current()->smartOwner==parentProject.canvas,"Smart tab failed");
        edit("Change source",[&](Document&){active()->raster=Raster::filled(32,32,{5,120,90,255});});
        require(saveProject(),"Smart source save failed");
        closeProject(tabs_->currentIndex());
        require(current()==&parentProject,"Wrong smart owner after close");
        for(const auto& instance:parentProject.document->layers)
            require(instance.raster->pixel(5,5)==Pixel{5,120,90,255},"Linked content stale");
        undo_->trigger();require(active()->raster==item.raster,"Smart undo failed");
        redo_->trigger();
        ProjectStore storeSmart(makeWicProjectCodec());
        auto package=std::filesystem::path(dir.toStdWString())/L"smart.comp";
        storeSmart.save(package,*parentProject.document,parentProject.active);
        auto loaded=storeSmart.load(package);
        require(loaded.readVersion==25&&loaded.document.layers.front().smartContent&&
                loaded.document.layers.front().smartContent==loaded.document.layers.back().smartContent,"Missing embedded link");
        adjust("Invert",false);
        require(bool(editPanel_),"Smart adjustment did not open");
        auto* confirmSmart=editPanel_->panel()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Apply);
        require(QTest::qWaitFor([&]{return confirmSmart->isEnabled();},5000),"Smart preview timeout");
        confirmSmart->click();
        require(QTest::qWaitFor([&]{return !editPanel_;},5000),"Smart apply timeout");
        require(active()->smartFilters.size()==1&&active()->raster->pixel(0,0)==Pixel{250,135,165,255},"Smart inversion failed");
        auto* stackList=findChild<QListWidget*>("smartFilterList");
        require(stackList&&stackList->count()==1,"Missing smart filter controls");
        const auto smartOriginal=active()->smartContent;
        const auto waitStack=[&]{require(QTest::qWaitFor([&]{return !parentProject.projectBusy;},5000),"Smart stack timeout");};
        stackList->item(0)->setCheckState(Qt::Unchecked);waitStack();
        require(active()->raster->pixel(0,0)==Pixel{5,120,90,255},"Hidden effect did not recover source");
        auto stack=active()->smartFilters;
        auto mask=std::make_shared<GrayRaster>();mask->width=mask->height=32;
        mask->pixels.assign(1024,255);mask->pixels[0]=0;
        stack[0].visible=true;stack[0].mask=mask;stack[0].opacity=.5;
        changeSmartFilters(stack);waitStack();
        require(active()->raster->pixel(0,0)==Pixel{5,120,90,255}&&active()->raster->pixel(1,0).r==128,"Mask or opacity failed");
        require(active()->smartContent==smartOriginal&&smartOriginal->layers.front().raster->pixel(1,0)==Pixel{5,120,90,255},"Original pixels changed");
        for(const auto& instance:parentProject.document->layers)if(instance.id!=parentProject.active)
            require(instance.smartFilters.empty()&&instance.raster->pixel(1,0)==Pixel{5,120,90,255},"Linked copy inherited effect");
        storeSmart.save(package,*parentProject.document,parentProject.active);
        auto reopened=storeSmart.load(package);
        auto filtered=std::find_if(reopened.document.layers.begin(),reopened.document.layers.end(),[](const Layer& l){return !l.smartFilters.empty();});
        require(reopened.readVersion==26&&filtered!=reopened.document.layers.end()&&filtered->smartFilters.front().mask,"Lost smart mask");
        ui::renderSmartFilters(*filtered,{});
        require(filtered->raster->rgba()==active()->raster->rgba(),"Reloaded stack rendered differently");
        auto exposure=QJsonDocument::fromJson(QByteArray::fromStdString(effects::defaultAdjustmentJson("Exposure"))).object();
        exposure["exposureSettings"]=QJsonObject{{"exposure",1},{"offset",0},{"gamma",1}};
        stack[0].opacity=1;
        stack.push_back({newId(),"Exposure",QJsonDocument(exposure).toJson().toStdString()});
        changeSmartFilters(stack);waitStack();
        const auto firstOrder=active()->raster->pixel(1,0);
        require(stackList->model()->moveRow({},0,{},2),"Reorder rejected");waitStack();
        require(active()->raster->pixel(1,0)!=firstOrder,"Filter order ignored");
        editSmartFilter(0);
        require(editPanel_&&editPanel_->panel()->windowTitle()=="Exposure","Edit smart effect failed");
        editPanel_->cancel();
        changeSmartFilters({});waitStack();
        require(active()->raster->pixel(1,0)==Pixel{5,120,90,255},"Removing effects failed");
        undo_->trigger();require(active()->smartFilters.size()==2,"Undo stack failed");
        redo_->trigger();require(active()->smartFilters.empty(),"Redo stack failed");
        passed("Smart adjustments / linked independence / visibility / opacity / mask / reload / reorder / edit / undo");
        runFilter(int(filters::Kind::AddNoise));
        require(bool(editPanel_),"Missing smart noise panel");
        auto* applyNoise=editPanel_->panel()->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Apply);
        require(QTest::qWaitFor([&]{return applyNoise->isEnabled();},5000),"Smart noise preview timeout");
        applyNoise->click();
        require(QTest::qWaitFor([&]{return !editPanel_;},5000),"Smart noise apply timeout");
        require(active()->smartFilters.size()==1&&active()->raster->rgba()!=smartOriginal->layers.front().raster->rgba(),"Smart noise missing");
        auto replay=*active();
        ui::renderSmartFilters(replay,{});
        require(replay.raster->rgba()==active()->raster->rgba(),"Noise seed not reproducible");
        editSmartFilter(0);
        require(editPanel_&&editPanel_->panel()->windowTitle()=="Add Noise","Missing smart noise editor");
        editPanel_->cancel();
        changeSmartFilters({});waitStack();
        passed("Smart noise / repeatable seed / reopen settings / remove");
        for(int code=0;code<=int(filters::Kind::ReduceNoise);++code){
            filters::Request job;
            job.kind=filters::Kind(code);
            require(ui::stackablePixelFilter(job.kind),"Filter excluded from stack");
            job.seed=42;job.settings.ditherLevels=4;job.settings.distortion=.2;
            job.settings.scanline=30;job.settings.vignette=40;job.settings.bloom=25;job.settings.tonal=35;
            job.settings.lens.flareAmount=40;
            auto candidate=*active();
            using K=filters::Kind;
            if(job.kind==K::CameraRaw||job.kind==K::ContentAwareFill||job.kind==K::RimLight||job.kind==K::VolumetricLight){
                auto image=Raster::filled(32,32,{20,30,45,255});
                std::vector<Pixel> square(16*16,Pixel{220,120,60,255});
                image=image->replacing(8,8,16,16,square.data(),16);
                auto embedded=std::make_shared<Document>(*candidate.smartContent);
                embedded->layers.front().raster=image;
                candidate.smartContent=embedded;candidate.raster=image;
                job.source=image;job.canvasWidth=32;job.canvasHeight=32;job.transform={0,0,32,32};
                job.cameraRaw.exposure=.5;job.cameraRaw.mixer.hue[2]=12;
                job.cameraRaw.curve.rgb={{0,0},{.5,.6},{1,1}};
                job.cameraRaw.geometry.guides.push_back({.1,.2,.8,.2});
                job.cameraRaw.mixer.points.push_back({});
                job.cameraRawView.scopeLimit=-1;
                auto shape=ui::smartSubject(*image,{});
                require(shape->pixel(0,0)==0&&shape->pixel(12,12)==255,"Opaque subject estimation");
                if(job.kind==K::RimLight)job.subjectMask=shape;
                if(job.kind==K::VolumetricLight){
                    auto scene=std::make_shared<filters::VolumetricLightInputs>();scene->subject=shape;job.volumetric=scene;
                    job.settings.volumetric.haze=35;job.settings.volumetric.length=20;
                }
                if(job.kind==K::ContentAwareFill)job.selection=filters::SourceSelection{shape};
                candidate.smartFilters={{newId(),filterKindDisplayName(job.kind).toStdString(),ui::pixelSettings(job)}};
                if(job.selection)candidate.smartFilters.front().mask=shape;
                filters::Request decoded;
                require(ui::readPixelSettings(candidate.smartFilters.front(),decoded)&&decoded.kind==job.kind,"Invalid replay kind");
                if(job.kind==K::CameraRaw)require(decoded.cameraRaw==job.cameraRaw,"Camera Raw settings changed");
                ui::renderSmartFilters(candidate,{});
                const auto reference=filters::apply(job).raster;
                require(candidate.raster->rgba()==reference->rgba(),"Special smart filter replay differs");
                require(candidate.raster->rgba()!=image->rgba(),"Special filter had no effect");
                Document saved=fixture;saved.layers={candidate};
                storeSmart.save(package,saved,candidate.id);
                auto reopenedSpecial=storeSmart.load(package).document.layers.front();
                ui::renderSmartFilters(reopenedSpecial,{});
                require(reopenedSpecial.raster->rgba()==reference->rgba(),"Special filter project round trip");
                edit("Special effect fixture",[&](Document&){*active()=reopenedSpecial;});
                const auto revision=parentProject.history.revision();
                editSmartFilter(0);
                require(editPanel_&&editPanel_->panel()->isVisible(),"Special smart editor did not open");
                const auto standard=job.kind==K::CameraRaw?QDialogButtonBox::Ok:QDialogButtonBox::Apply;
                require(QTest::qWaitFor([&]{
                    if(!editPanel_)return false;
                    for(auto* box:editPanel_->panel()->findChildren<QDialogButtonBox*>())
                        if(auto* button=box->button(standard);button&&button->isEnabled())return true;
                    return false;
                },5000),"Special smart editor preview unavailable");
                editPanel_->cancel();
                require(QTest::qWaitFor([&]{return !editPanel_;},3000)&&parentProject.history.revision()==revision&&
                        *active()==reopenedSpecial,"Cancel changed special effect");
                undo_->trigger();
                passed(job.kind==K::CameraRaw?"Camera Raw smart editor / save / reload / cancel":
                       job.kind==K::RimLight?"Rim Light smart editor / save / reload / cancel":
                       job.kind==K::VolumetricLight?"Volumetric Light smart editor / save / reload / cancel":
                       "Content-Aware Fill smart editor / save / reload / cancel");
                continue;
            }
            candidate.smartFilters={{newId(),"Test",ui::pixelSettings(job)}};
            ui::renderSmartFilters(candidate,{});
            auto expected=filters::runPixels(job.kind,*active()->raster,job.settings,1.,job.seed,nullptr,{},{true,true,true,true});
            require(candidate.raster->rgba()==expected->rgba(),"Smart filter and pixel kernel disagree");
        }
        passed("Smart filter settings replay against pixel kernels");
        unpackSmartObject();
        require(!active()->smartContent&&active()->raster->pixel(5,5)==Pixel{5,120,90,255},"Unpack failed");
        parentProject.selected.clear();
        for(const auto& instance:parentProject.document->layers)parentProject.selected.push_back(instance.id);
        makeSmartObject();
        require(parentProject.document->layers.size()==1&&active()->smartContent->layers.size()==2,"Multiple smart layers failed");
        unpackSmartObject();
        require(parentProject.document->layers.size()==3,"Smart group unpack failed");
        parentProject.history.markSaved();closeProject(tabs_->currentIndex());
        passed("Smart objects / scale / linked edits / undo / redo / project reload / unpack / multiple layers");
    }
    const auto beforeAdjustment=*current()->document;
    bool applied=false,timedOut=false;
    auto driveAdjustment=[&](const QString& kind,bool commit){
        QPointer<QDialog> panel;bool finished=false,submitted=false;QEventLoop wait;QMetaObject::Connection completion;
        QElapsedTimer elapsed;elapsed.start();QTimer drive;drive.setInterval(40);
        connect(&drive,&QTimer::timeout,this,[&]{
            if(elapsed.elapsed()>30000){timedOut=true;if(panel)panel->reject();wait.quit();return;}
            if(!panel){
                for(auto* object:findChildren<QObject*>())if(auto* session=dynamic_cast<ui::EditPanelSession*>(object))
                    if(session->canvas()==canvas()&&session->panel()&&session->panel()->isVisible()){panel=session->panel();break;}
                if(panel)completion=connect(panel,&QDialog::finished,&wait,[&]{finished=true;wait.quit();});
            }
            auto* d=panel.data();if(!d)return;
            if(!commit){if(elapsed.elapsed()>=180){auto name=kind;name.replace('/', '-');d->grab().save(dir+"/panel-"+name+".png");d->reject();}return;}
            for(auto*spin:d->findChildren<QDoubleSpinBox*>())if(spin->accessibleName()=="Exposure"&&!applied){spin->setValue(1);applied=true;}
            for(auto*box:d->findChildren<QDialogButtonBox*>())if(auto*button=box->button(QDialogButtonBox::Apply);button&&button->isEnabled()&&applied&&!submitted){submitted=true;button->click();}
        });
        adjust(kind,false);drive.start();if(!finished)wait.exec();drive.stop();disconnect(completion);
        if(!finished)throw std::runtime_error("Owned adjustment panel did not finish within the30-second limit");
    };
    driveAdjustment("Exposure",true);require(!timedOut&&applied&&*current()->document!=beforeAdjustment,"Native adjustment Apply failed");undo_->trigger();require(*current()->document==beforeAdjustment,"Adjustment undo failed");passed("Exposure dialog Apply / undo");
    for(const QString kind:{"Hue/Saturation","Levels","Curves","Exposure","Gradient Map","Grain"}){auto before=*current()->document;driveAdjustment(kind,false);require(*current()->document==before,"Adjustment Cancel changed document");}passed("six adjustment dialogs Cancel preserve document");
    auto gesture=[&](Tool tool,Point a,Point b){selectTool(tool);QTest::qWait(30);auto start=viewPoint(a),end=viewPoint(b);QTest::mousePress(canvas(),Qt::LeftButton,Qt::NoModifier,start);QTest::mouseMove(canvas(),end);QTest::mouseRelease(canvas(),Qt::LeftButton,Qt::NoModifier,end);};
    {auto before=*current()->document;auto count=current()->history.undoCount();gesture(Tool::Shape,{40,40},{130,110});require(current()->document->layers.size()==before.layers.size()+1&&current()->history.undoCount()==count+1&&!active()->shapeJson.empty(),"Native shape transaction failed");undo_->trigger();require(*current()->document==before,"Shape undo failed");passed("shape mouse gesture / live metadata / one undo");}
    {auto before=*current()->document;const auto history=current()->history.undoCount();gesture(Tool::Gradient,{220,160},{330,240});require(*current()->document==before&&current()->gradientPreview&&current()->history.undoCount()==history,"Native pending gradient failed");findChild<QAction*>("applyGradient")->trigger();require(current()->history.undoCount()==history+1,"Native gradient Apply failed");undo_->trigger();require(*current()->document==before,"Gradient undo failed");passed("gradient mouse gesture / exact undo");}
    {auto before=*current()->document;current()->maskSelected=true;maskPaintWhite_=false;gesture(Tool::Brush,{280,190},{310,210});require(active()->mask!=before.layers.back().mask&&active()->raster==before.layers.back().raster,"Native mask brush failed");undo_->trigger();require(*current()->document==before,"Mask brush undo failed");current()->maskSelected=false;passed("mask brush preserves image / exact undo");}
    {auto before=*current()->document;gesture(Tool::Crop,{30,25},{200,180});require(cropDraft_.has_value()&&*current()->document==before,"Crop preview mutated document");applyCrop();require(current()->document->width<before.width&&current()->document->height<before.height,"Native crop Apply failed");undo_->trigger();require(*current()->document==before,"Crop undo failed");canvas()->fit();passed("crop preview / Apply / exact undo");}
    {auto before=*current()->document;selectTool(Tool::Wand);wandAllLayers_=true;wandTolerance_=0;runWand({20,20},Qt::NoModifier);require(current()->document->selection&&current()->document->selection->coverage->pixel(20,20)>0,"Native wand result failed");undo_->trigger();require(*current()->document==before,"Wand undo failed");passed("asynchronous wand / exact undo");}
    {auto paletteBefore=foreground_;openPalette();require(colorPicker_,"Floating picker failed to open");pointerBegin({100,350},Qt::NoModifier);pointerEnd({100,350},Qt::NoModifier);auto sample=colorPicker_->color();require(sample==effects_tools::PaletteColor{35/255.,65/255.,90/255.}&&foreground_==paletteBefore,"Picker sampling changed palette before Apply");colorPicker_->grab().save(dir+"/panel-Palette.png");colorPicker_->reject();require(foreground_==paletteBefore,"Palette Cancel changed foreground");openPalette();pointerBegin({100,350},Qt::NoModifier);pointerEnd({100,350},Qt::NoModifier);colorPicker_->accept();require(foreground_.red()==35&&foreground_.green()==65&&foreground_.blue()==90,"Palette Apply failed");foreground_=paletteBefore;passed("floating palette original-composite sampling / Cancel / Apply");}
    {auto zoom=canvas()->zoom;auto point=canvas()->rect().center();auto before=canvas()->documentPoint(point);canvas()->zoomAt(zoom*2,point);require(QLineF(canvas()->documentPoint(point),before).length()<1e-6,"Anchored zoom failed");canvas()->zoomAt(zoom,point);passed("anchored zoom");}
    {Document large;large.id=newId();large.width=large.height=30000;Layer emptyLayer;emptyLayer.id=newId();emptyLayer.name="Layer 1";emptyLayer.transform={0,0,30000,30000};large.layers.push_back(emptyLayer);QElapsedTimer clock;clock.start();Raster::resetMaterializationCount();addProject(large);canvas()->repaint();
    const bool initialized=QTest::qWaitFor([this]{return canvas()->deviceReady()||!canvas()->deviceError().isEmpty();},3000);
    if(!initialized||!canvas()->deviceReady()||!canvas()->deviceError().isEmpty())
        throw std::runtime_error("Large blank canvas presentation failed: "+canvas()->deviceError().toStdString());
    auto frame=canvas()->captureRendered();require(!frame.isNull(),"Large blank canvas readback failed");QFile timing(dir+"/large-canvas.json");if(timing.open(QIODevice::WriteOnly))timing.write(QJsonDocument(QJsonObject{{"width",30000},{"height",30000},{"create_and_present_ms",double(clock.elapsed())},{"display_tile_budget",64},{"rgba_materializations",double(Raster::materializationCount())}}).toJson());require(Raster::materializationCount()==0,"Blank canvas presentation flattened pixels");closeProject(tabs_->currentIndex());passed("30000-square blank canvas native presentation with bounded viewport tiles");}
    {
        // A real mouse stroke publishes a renderer-only source before commit.
        // Capture the D3D back buffer while the canonical Layer is still intact.
        Document document;document.id=newId();document.width=64;document.height=32;
        Layer layer;layer.id=newId();layer.name="Native retouch extent witness";layer.transform={8,8,16,16};layer.raster=Raster::filled(16,16,{70,180,120,255});document.layers={layer};
        auto& project=addProject(document);selectTool(Tool::CloneStamp);cloneSettings_.radius=4;cloneSettings_.hardness=1;cloneSettings_.opacity=1;project.cloneSampleAllLayers=false;refreshRetouchControls();canvas()->fit();QTest::qWait(60);
        const auto sourcePoint=viewPoint({16,16}),destination=viewPoint({40,16}),endpoint=viewPoint({44,16});
        QTest::mouseClick(canvas(),Qt::LeftButton,Qt::AltModifier,sourcePoint);
        require(project.cloneAlignment.source().has_value()&&project.history.undoCount()==0,"Native Clone source sampling changed history");
        const auto canonical=project.document;const auto originalRaster=active()->raster;
        auto probe=[&](const QImage& image){auto point=viewPoint({40.5,16.5})*canvas()->devicePixelRatioF();require(image.rect().contains(point),"Native retouch sample outside viewport");return image.pixelColor(point);};
        auto beforeFrame=canvas()->captureRendered();require(!beforeFrame.isNull()&&beforeFrame.save(dir+"/retouch-before.png"),"Native retouch baseline capture failed");const auto beforeColor=probe(beforeFrame);
        QTest::mousePress(canvas(),Qt::LeftButton,Qt::NoModifier,destination);QTest::qWait(40);
        require(retouch_&&project.retouchPreview&&project.document==canonical&&active()->raster==originalRaster&&project.history.undoCount()==0,"Native retouch live preview mutated canonical state");
        auto liveFrame=canvas()->captureRendered();require(!liveFrame.isNull()&&liveFrame.save(dir+"/retouch-live.png"),"Native retouch live D3D capture failed");
        require(retouch_&&project.retouchPreview&&project.document==canonical,"Native presentation committed the retouch stroke");
        auto profile=platform::discoverDisplayProfile(reinterpret_cast<void*>(canvas()->winId()));
        require(canvas()->presentationProfileHash()==QString::fromStdString(profile.sha256),"Monitor profile changed during retouch readback");
        const auto expected=canvas()->presentationConvertsColor()?monitorExpectedColor(profile,QColor(70,180,120)):QColor(70,180,120);
        require(canvas()->presentationConvertsColor()||!canvas()->presentationDiagnostic().isEmpty(),"Retouch sRGB fallback lacks diagnostic");
        const auto liveColor=probe(liveFrame);auto matches=[&](QColor actual,QColor wanted){return std::abs(actual.red()-wanted.red())<=1&&std::abs(actual.green()-wanted.green())<=1&&std::abs(actual.blue()-wanted.blue())<=1;};
        require(matches(liveColor,expected),"Presented live Clone pixels differ from profile-qualified source color");
        require(!matches(beforeColor,expected),"Native retouch baseline lacks a distinct exterior precondition");
        QTest::qWait(40);auto liveWindow=screen()->grabWindow(0,mapToGlobal(QPoint(0,0)).x(),mapToGlobal(QPoint(0,0)).y(),width(),height());require(!liveWindow.isNull()&&liveWindow.save(dir+"/retouch-window-live.png"),"Live retouch window screenshot failed");
        QTest::mouseMove(canvas(),endpoint);require(project.document==canonical&&project.retouchPreview,"Native Clone motion changed canonical layer");
        QTest::mouseRelease(canvas(),Qt::LeftButton,Qt::NoModifier,endpoint);QTest::mouseMove(canvas(),sourcePoint);QTest::qWait(30);
        require(!retouch_&&!project.retouchPreview&&project.history.undoCount()==1&&project.history.undoName()=="Clone Stamp","Native Clone did not commit one history transaction");
        require(active()->transform.x==8&&active()->transform.y==8&&active()->transform.width>16&&active()->raster!=originalRaster,"Native Clone commit lost grown placement");
        require(SoftwareRenderer().render(*project.document,0,0,64,32)->pixel(40,16)==Pixel{70,180,120,255}&&originalRaster->pixel(8,8)==Pixel{70,180,120,255},"Native Clone committed pixels or immutable input differ");
        const auto committed=project.document;auto commitFrame=canvas()->captureRendered();require(!commitFrame.isNull()&&commitFrame.save(dir+"/retouch-committed.png"),"Native Clone commit capture failed");const auto committedColor=probe(commitFrame);require(matches(committedColor,expected),"Native Clone commit presentation lost live pixels");
        undo_->trigger();require(project.document==canonical&&!project.retouchPreview,"Native growing Clone undo lost original layer metadata");auto undoFrame=canvas()->captureRendered();require(!undoFrame.isNull()&&undoFrame.save(dir+"/retouch-undone.png"),"Native Clone undo capture failed");const auto undoneColor=probe(undoFrame);require(matches(undoneColor,beforeColor),"Native Clone undo retained exterior preview pixels");
        redo_->trigger();require(project.document==committed&&!project.retouchPreview,"Native growing Clone redo differs from committed layer");undo_->trigger();require(project.document==canonical,"Native Clone cleanup undo differs");
        auto rgb=[](QColor c){return QJsonArray{c.red(),c.green(),c.blue()};};QFile evidence(dir+"/retouch-pixel-oracle.json");require(evidence.open(QIODevice::WriteOnly),"Retouch pixel evidence output failed");
        evidence.write(QJsonDocument(QJsonObject{{"canonical_rgb",QJsonArray{70,180,120}},{"expected_display_rgb",rgb(expected)},{"before_rgb",rgb(beforeColor)},{"live_rgb",rgb(liveColor)},{"committed_rgb",rgb(committedColor)},{"undone_rgb",rgb(undoneColor)},{"tolerance",1},{"canvas",QJsonArray{64,32}},{"original_layer_bounds",QJsonArray{8,8,16,16}},{"sample_source",QJsonArray{16,16}},{"stroke_begin",QJsonArray{40,16}},{"stroke_end",QJsonArray{44,16}},{"live_canonical_unchanged",true},{"history_transactions",1},{"undo_redo_exact",true},{"profile_sha256",canvas()->presentationProfileHash()},{"converted",canvas()->presentationConvertsColor()},{"oracle",canvas()->presentationConvertsColor()?"Windows WCS CPU profile transform":"explicit sRGB fallback"}}).toJson());
        project.history.markSaved();closeProject(tabs_->currentIndex());passed("native Clone extent growth / immutable live D3D presentation / commit / undo / redo");
    }
    selectTool(Tool::Move);
    auto rendered=SoftwareRenderer().render(*current()->document,0,0,current()->document->width,current()->document->height)->rgba();
    current()->path=dir+"/Project 実証 test.comp";require(saveProject()&&waitForProjectSave(*current()),"Native save failed");auto path=current()->path;
    ProjectStore store(makeWicProjectCodec());const auto persisted=store.load(std::filesystem::path(path.toStdWString()));
    auto reopened=SoftwareRenderer().render(persisted.document,0,0,persisted.document.width,persisted.document.height)->rgba();
    require(rendered==reopened&&persisted.activeLayer==current()->active&&!current()->history.modified(),"Persisted project changed rendered pixels, active layer or dirty state");
    auto* savedProject=current();const auto tabCount=tabs_->count();const auto savedDocument=current()->document;openPath(path);
    require(current()==savedProject&&tabs_->count()==tabCount&&current()->document==savedDocument&&!current()->history.modified(),"Opening an existing project did not preserve its tab and state");
    passed("native save/load Unicode directory package, exact composite round trip and existing-tab reuse");
    QAbstractButton* maximize=nullptr;for(auto* button:findChildren<QAbstractButton*>())if(button->accessibleName()=="Maximize or restore window")maximize=button;
    if(ui::macTitleBarEnabled()){
        require(maximize&&windowFlags().testFlag(Qt::FramelessWindowHint),"Custom window controls missing");maximize->click();QTest::qWait(50);require(isMaximized(),"Custom maximize failed");maximize->click();QTest::qWait(50);require(!isMaximized(),"Custom restore failed");
    }else{
        const auto hwnd=reinterpret_cast<HWND>(winId());const auto style=GetWindowLongPtrW(hwnd,GWL_STYLE);
        require((style&(WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_MAXIMIZEBOX|WS_THICKFRAME))==(WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX|WS_MAXIMIZEBOX|WS_THICKFRAME),"Native caption or window controls missing");
        SendMessageW(hwnd,WM_SYSCOMMAND,SC_MAXIMIZE,0);QTest::qWait(50);require(isMaximized(),"Native maximize failed");SendMessageW(hwnd,WM_SYSCOMMAND,SC_RESTORE,0);QTest::qWait(50);require(!isMaximized(),"Native restore failed");
    }
    passed("selected title bar maximize and restore");
    canvas()->recreateDevice();resize(1100,740);QTest::qWait(100);require(canvas()->deviceReady(),"Device recreation failed");canvas()->repaint();QTest::qWait(120);
    auto gpu=canvas()->captureRendered();require(!gpu.isNull()&&gpu.save(dir+"/canvas-readback.png"),"GPU capture failed");
    auto sample=viewPoint({100,350})*devicePixelRatioF();require(gpu.rect().contains(sample),"GPU sample is outside the resized viewport");auto color=gpu.pixelColor(sample);
    auto profile=platform::discoverDisplayProfile(reinterpret_cast<void*>(canvas()->winId()));
    require(canvas()->presentationProfileHash()==QString::fromStdString(profile.sha256),"Monitor profile changed during the native pixel check");
    const auto expected=canvas()->presentationConvertsColor()?monitorExpectedColor(profile):QColor(35,65,90);
    require(canvas()->presentationConvertsColor()||!canvas()->presentationDiagnostic().isEmpty(),"Native sRGB fallback lacks a diagnostic");
    QFile pixelEvidence(dir+"/pixel-oracle.json");require(pixelEvidence.open(QIODevice::WriteOnly),"Pixel oracle evidence output failed");
    pixelEvidence.write(QJsonDocument(QJsonObject{{"canonical_rgb",QJsonArray{35,65,90}},{"expected_display_rgb",QJsonArray{expected.red(),expected.green(),expected.blue()}},{"actual_display_rgb",QJsonArray{color.red(),color.green(),color.blue()}},{"tolerance",1},{"profile_sha256",canvas()->presentationProfileHash()},{"converted",canvas()->presentationConvertsColor()},{"oracle",canvas()->presentationConvertsColor()?"Windows WCS CPU profile transform":"explicit sRGB fallback"}}).toJson());
    require(std::abs(color.red()-expected.red())<=1&&std::abs(color.green()-expected.green())<=1&&std::abs(color.blue()-expected.blue())<=1,"GPU background pixels differ from the profile-qualified canonical composite");passed("WARP readback pixel invariant, resize and device recreation");
    auto screenshot=screen()->grabWindow(0,mapToGlobal(QPoint(0,0)).x(),mapToGlobal(QPoint(0,0)).y(),width(),height());require(!screenshot.isNull()&&screenshot.save(dir+"/native-window.png"),"Native screenshot failed");
    auto widgetLayout=grab();
    {QPainter painter(&widgetLayout);painter.drawImage(QRect(canvas()->mapTo(this,QPoint{}),canvas()->size()),gpu);}
    require(widgetLayout.save(dir+"/widget-layout.png"),"Widget layout capture failed");
    addEmptyProject(false);QTest::qWait(30);require(grab().save(dir+"/welcome.png"),"Welcome capture failed");
    const auto demo=qEnvironmentVariable("COMPOSITOR_UI_DEMO");
    if(!demo.isEmpty()){
        openPath(demo);require(current()&&current()->document,"Demo capture project failed to open");resize(1440,900);canvas()->fit();QTest::qWait(150);
        auto demoFrame=canvas()->captureRendered();require(!demoFrame.isNull(),"Demo D3D readback failed");auto demoLayout=grab();
        {QPainter painter(&demoLayout);painter.drawImage(QRect(canvas()->mapTo(this,QPoint{}),canvas()->size()),demoFrame);}
        require(demoLayout.save(dir+"/demo-workspace.png"),"Demo workspace capture failed");
    }
    QFile report(dir+"/native-ui.json");require(report.open(QIODevice::WriteOnly),"UI evidence output failed");report.write(QJsonDocument(QJsonObject{{"status","passed"},{"checks",checks},{"devicePixelRatio",devicePixelRatioF()},{"brush_full_raster_materializations",double(flattenCount)},{"human_acceptance",false},{"timestamp",QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}}).toJson());for(auto&p:projects_)p->history.markSaved();
}
}
