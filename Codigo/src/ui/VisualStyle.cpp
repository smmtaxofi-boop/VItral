#include "VisualStyle.h"
#include "Theme.h"
#include <QFile>
#include <QToolButton>
#include <QStatusBar>
#include "CommandRegistry.h"
#include "EditorIcons.h"
#include "AccentColor.h"
#include "GlassDialog.h"
#include "LayerPanelTokens.h"
#include "LayerPanelWidgets.h"
#include "NumberScrub.h"
#include "PaletteDialog.h"
#include "ToolbarControls.h"
#include <QApplication>
#include <QAbstractButton>
#include <QColorDialog>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileIconProvider>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProxyStyle>
#include <QPushButton>
#include <QLineEdit>
#include <QSpinBox>
#include <QStyleFactory>
#include <QStyleOption>
#include <QToolBar>
#include <QTreeWidget>
#include <QWindow>
#include <QSettings>
#include <QPointer>
#include <QSignalBlocker>
#include <Windows.h>
#include <dwmapi.h>

static void initializeVisualResources() { Q_INIT_RESOURCE(visual_assets); Q_INIT_RESOURCE(workspace); }

namespace compositor::ui {
namespace {
constexpr auto ink=theme::text,muted=theme::secondary;
class StudioStyle final : public QProxyStyle {
public:
    StudioStyle() : QProxyStyle(QStyleFactory::create("Fusion")) {}
    int styleHint(StyleHint hint,const QStyleOption* option=nullptr,const QWidget* widget=nullptr,QStyleHintReturn* data=nullptr) const override {
        if(hint==SH_UnderlineShortcut)return false;
        return QProxyStyle::styleHint(hint,option,widget,data);
    }
    int pixelMetric(PixelMetric metric, const QStyleOption* option=nullptr, const QWidget* widget=nullptr) const override {
        if(metric==PM_SmallIconSize)return 18;
        if(metric==PM_ScrollBarExtent)return 10;
        if(metric==PM_ToolBarHandleExtent)return 0;
        if(metric==PM_DockWidgetSeparatorExtent)return 1;
        return QProxyStyle::pixelMetric(metric,option,widget);
    }
    QIcon standardIcon(StandardPixmap icon,const QStyleOption* option=nullptr,const QWidget* widget=nullptr) const override {
        switch(icon) {
        case SP_ToolBarHorizontalExtensionButton: return editorIcon(EditorIcon::ChevronRight);
        case SP_ToolBarVerticalExtensionButton: return editorIcon(EditorIcon::ChevronDown);
        case SP_TitleBarCloseButton: case SP_DockWidgetCloseButton: case SP_DialogCloseButton: case SP_TabCloseButton:
            return editorIcon(EditorIcon::Close);
        case SP_TitleBarMinButton: return editorIcon(EditorIcon::Minus);
        case SP_TitleBarMaxButton: case SP_TitleBarNormalButton: return editorIcon(EditorIcon::Maximize);
        case SP_DirIcon: case SP_DirOpenIcon: case SP_DirClosedIcon: case SP_DirHomeIcon: case SP_DriveHDIcon:
            return editorIcon(EditorIcon::Folder);
        case SP_FileIcon: return editorIcon(EditorIcon::File);
        case SP_TrashIcon: return editorIcon(EditorIcon::Delete);
        case SP_ArrowDown: return editorIcon(EditorIcon::ChevronDown);
        case SP_ArrowUp: return editorIcon(EditorIcon::ChevronUp);
        case SP_ArrowLeft: case SP_ArrowBack: return editorIcon(EditorIcon::ChevronLeft);
        case SP_ArrowRight: case SP_ArrowForward: return editorIcon(EditorIcon::ChevronRight);
        default: return QProxyStyle::standardIcon(icon,option,widget);
        }
    }
    void drawPrimitive(PrimitiveElement element,const QStyleOption* option,QPainter* painter,const QWidget* widget=nullptr) const override {
        const bool eye=element==PE_IndicatorItemViewItemCheck&&widget&&
            (widget->objectName()=="layersTree"||(widget->parentWidget()&&widget->parentWidget()->objectName()=="layersTree"));
        if(eye) {
            painter->save(); painter->setRenderHint(QPainter::Antialiasing);
            auto r=QRectF(option->rect);r.adjust(0,2,0,-2);
            painter->setPen(QPen(option->state&State_Selected?QColor(Qt::white):QColor(option->state&State_On?ink:muted),1.2));painter->setBrush(Qt::NoBrush);
            QPainterPath path;path.moveTo(r.left(),r.center().y());path.quadTo(r.center().x(),r.top()-2,r.right(),r.center().y());path.quadTo(r.center().x(),r.bottom()+2,r.left(),r.center().y());
            painter->drawPath(path);painter->drawEllipse(r.center(),2,2);
            if(!(option->state&State_On))painter->drawLine(r.topLeft(),r.bottomRight());
            painter->restore();return;
        }
        if(element==PE_IndicatorCheckBox) {
            paintCheckBoxIndicator(painter,QRectF(option->rect),option->state&(State_On|State_NoChange),option->state&State_Enabled,option->state&State_MouseOver);
            return;
        }
        if(element==PE_IndicatorRadioButton) {
            painter->save();painter->setRenderHint(QPainter::Antialiasing);
            auto r=QRectF(option->rect).adjusted(1.5,1.5,-1.5,-1.5);
            const bool on=option->state&(State_On|State_NoChange);
            painter->setOpacity(option->state&State_Enabled?1:.35);
            painter->setPen(QPen(on?QColor(accentBlue):QColor("#54565c"),1));painter->setBrush(on?QColor(accentBlue):QColor("#303136"));
            painter->drawEllipse(r);
            if(on){painter->setPen(QPen(Qt::white,1.5,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));painter->setBrush(Qt::white);painter->drawEllipse(r.center(),2,2);}
            painter->restore();return;
        }
        if(element==PE_IndicatorMenuCheckMark) {
            // The same check mark as the current choice in a glass list.
            if(!(option->state&State_On))return;
            painter->save();painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(QPen(option->state&State_Enabled?QColor(Qt::white):QColor(layer_panel::disabled),2,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            const QPointF c=QRectF(option->rect).center()+QPointF(4,0);
            painter->drawPolyline(QPolygonF{c+QPointF(-4,0),c+QPointF(-1,3),c+QPointF(4,-4)});
            painter->restore();return;
        }
        if(element==PE_IndicatorArrowDown||element==PE_IndicatorArrowUp||element==PE_IndicatorArrowLeft||element==PE_IndicatorArrowRight) {
            const auto icon=element==PE_IndicatorArrowDown?EditorIcon::ChevronDown:element==PE_IndicatorArrowUp?EditorIcon::ChevronUp:element==PE_IndicatorArrowLeft?EditorIcon::ChevronLeft:EditorIcon::ChevronRight;
            painter->save();painter->setRenderHint(QPainter::Antialiasing);painter->setPen(QPen(option->palette.color(option->state&State_Enabled?QPalette::Active:QPalette::Disabled,QPalette::ButtonText),1.3,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            painter->translate(option->rect.center());QPainterPath arrow;
            if(icon==EditorIcon::ChevronDown){arrow.moveTo(-3,-1.5);arrow.lineTo(0,1.5);arrow.lineTo(3,-1.5);}
            else if(icon==EditorIcon::ChevronUp){arrow.moveTo(-3,1.5);arrow.lineTo(0,-1.5);arrow.lineTo(3,1.5);}
            else if(icon==EditorIcon::ChevronLeft){arrow.moveTo(1.5,-3);arrow.lineTo(-1.5,0);arrow.lineTo(1.5,3);}
            else{arrow.moveTo(-1.5,-3);arrow.lineTo(1.5,0);arrow.lineTo(-1.5,3);}
            painter->drawPath(arrow);painter->restore();return;
        }
        if(element==PE_FrameFocusRect||element==PE_FrameTabBarBase)return;
        QProxyStyle::drawPrimitive(element,option,painter,widget);
    }
};

class WindowDot final : public QAbstractButton {
public:
    WindowDot(QWidget* owner,int kind):QAbstractButton(owner),kind_(kind) {
        setFixedSize(22,28);setCursor(Qt::ArrowCursor);
        setAccessibleName(kind==0?"Close window":kind==1?"Minimize window":"Maximize or restore window");setToolTip(accessibleName());
        connect(this,&QAbstractButton::clicked,owner,[owner,kind]{auto* window=owner->window();if(kind==0)window->close();else if(kind==1)window->showMinimized();else if(window->isMaximized())window->showNormal();else window->showMaximized();});
    }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
        const QColor colors[]{QColor("#ef7770"),QColor("#e2b85a"),QColor("#78bb82")};
        p.setPen(Qt::NoPen);p.setBrush(isEnabled()?colors[kind_]:QColor("#44464b"));p.drawEllipse(QPointF(width()/2.,height()/2.),5.5,5.5);
        if(underMouse()&&isEnabled()){p.setPen(QPen(QColor("#27282c"),1.2,Qt::SolidLine,Qt::RoundCap));const auto c=QPointF(width()/2.,height()/2.);
            if(kind_==0){p.drawLine(c+QPointF(-2,-2),c+QPointF(2,2));p.drawLine(c+QPointF(-2,2),c+QPointF(2,-2));}
            else{p.drawLine(c+QPointF(-2.5,0),c+QPointF(2.5,0));if(kind_==2)p.drawLine(c+QPointF(0,-2.5),c+QPointF(0,2.5));}}
    }
    void enterEvent(QEnterEvent* event) override{update();QAbstractButton::enterEvent(event);}
    void leaveEvent(QEvent* event) override{update();QAbstractButton::leaveEvent(event);}
private:int kind_;
};

class FileIcons final : public QFileIconProvider {
public:
    QIcon icon(const QFileInfo& info) const override{return editorIcon(info.isDir()?EditorIcon::Folder:EditorIcon::File);}
    QIcon icon(IconType type) const override{return editorIcon(type==File?EditorIcon::File:EditorIcon::Folder);}
};

void nativeTitleColor(QWidget* window) {
    if(QGuiApplication::platformName()!="windows"||window->windowFlags().testFlag(Qt::FramelessWindowHint))return;
    const auto hwnd=reinterpret_cast<HWND>(window->effectiveWinId());if(!hwnd)return;
    const BOOL dark=TRUE;DwmSetWindowAttribute(hwnd,DWMWA_USE_IMMERSIVE_DARK_MODE,&dark,sizeof(dark));
    const QColor title(theme::window);const COLORREF color=RGB(title.red(),title.green(),title.blue());DwmSetWindowAttribute(hwnd,DWMWA_CAPTION_COLOR,&color,sizeof(color));
}

void applyTitleBar(QWidget* window,bool mac) {
    if(!window->property("studioNativeFlags").isValid())window->setProperty("studioNativeFlags",int(window->windowFlags()&~Qt::FramelessWindowHint));
    auto flags=Qt::WindowFlags::fromInt(window->property("studioNativeFlags").toInt());
    if(mac)flags|=Qt::FramelessWindowHint;
    const bool visible=window->isVisible();const auto state=window->windowState();
    const auto bounds=window->isMaximized()||window->isMinimized()?window->normalGeometry():window->geometry();
    QPointer<QWidget> focus=window->focusWidget();
    if(auto* main=qobject_cast<QMainWindow*>(window)){if(auto* identity=main->menuBar()->findChild<QWidget*>("macControls"))identity->setVisible(mac);}
    else if(auto* title=window->findChild<QWidget*>("dialogTitle",Qt::FindDirectChildrenOnly))title->setVisible(mac);
    if(window->windowFlags()!=flags){
        window->setWindowFlags(flags);
        if(bounds.isValid())window->setGeometry(bounds);
        window->setWindowState(state);
        if(visible)window->show();
        if(focus&&visible)focus->setFocus(Qt::OtherFocusReason);
    }
    nativeTitleColor(window);
}

// Both color windows, the one behind every color button and the Compositor picker, take the edit-panel controls.
void styleColorWindow(QDialog* dialog) {
    auto* buttons=dialog->findChild<QDialogButtonBox*>();auto* confirm=buttons?buttons->button(QDialogButtonBox::Ok):nullptr;
    for(auto* button:dialog->findChildren<QPushButton*>())markDialogPill(button,button==confirm);
    for(auto* spin:dialog->findChildren<QSpinBox*>())styleAsPanelNumberField(spin);
    for(auto* line:dialog->findChildren<QLineEdit*>())if(!qobject_cast<QAbstractSpinBox*>(line->parentWidget()))line->setProperty("numberField",true);
    for(auto* name:dialog->findChildren<QLabel*>())if(auto* spin=qobject_cast<QSpinBox*>(name->buddy()))attachScrub(name,spin);
}

class ChromeEvents final : public QObject {
public:
    using QObject::QObject;
    bool eventFilter(QObject* object,QEvent* event) override {
        auto* widget=qobject_cast<QWidget*>(object);if(!widget)return false;
        if(event->type()==QEvent::Polish) {
            if(widget->inherits("QTipLabel")&&!widget->property("studioGlassTooltip").toBool()) {
                widget->setProperty("studioGlassTooltip",true);makeGlassTooltip(widget);
            }
            if(qobject_cast<QColorDialog*>(widget)||dynamic_cast<PaletteDialog*>(widget))styleColorWindow(static_cast<QDialog*>(widget));
            if(auto* picker=qobject_cast<QFileDialog*>(widget)){static FileIcons icons;picker->setOption(QFileDialog::DontUseNativeDialog);picker->setIconProvider(&icons);}
            if(auto* dialog=qobject_cast<QDialog*>(widget);dialog&&dialog->isWindow()&&!dialog->property("studioChrome").toBool()) {
                dialog->setProperty("studioChrome",true);
                auto* content=new QWidget(dialog);content->setObjectName("dialogContent");if(dialog->layout())content->setLayout(dialog->layout());
                auto* layout=new QVBoxLayout(dialog);layout->setContentsMargins(1,1,1,1);layout->setSpacing(0);
                auto* title=new QWidget(dialog);title->setObjectName("dialogTitle");title->setProperty("studioDrag",true);
                auto* row=new QHBoxLayout(title);row->setContentsMargins(10,5,16,5);row->setSpacing(9);row->addWidget(new WindowDot(title,0));
                auto* text=new QLabel(dialog->windowTitle(),title);text->setAttribute(Qt::WA_TransparentForMouseEvents);row->addWidget(text);row->addStretch();
                QObject::connect(dialog,&QWidget::windowTitleChanged,text,&QLabel::setText);
                layout->addWidget(title);layout->addWidget(content);
                applyTitleBar(dialog,macTitleBarEnabled());
            }
        }
        if((event->type()==QEvent::Show||event->type()==QEvent::WinIdChange)&&widget->isWindow()&&widget->property("studioChrome").toBool())nativeTitleColor(widget);
        if(event->type()==QEvent::MouseButtonPress||event->type()==QEvent::MouseButtonDblClick) {
            auto* mouse=static_cast<QMouseEvent*>(event);if(mouse->button()!=Qt::LeftButton)return false;
            // A frameless popup list is not a window to resize: a click outside it must reach the popup so that it closes.
            auto* top=widget->window();if(top->windowType()==Qt::Popup||!top->windowFlags().testFlag(Qt::FramelessWindowHint)||!top->windowHandle())return false;
            const auto point=top->mapFromGlobal(mouse->globalPosition().toPoint());
            Qt::Edges edges;if(point.x()<5)edges|=Qt::LeftEdge;if(point.x()>top->width()-5)edges|=Qt::RightEdge;
            if(point.y()<5)edges|=Qt::TopEdge;if(point.y()>top->height()-5)edges|=Qt::BottomEdge;
            if(edges&&!top->isMaximized()&&event->type()==QEvent::MouseButtonPress){top->windowHandle()->startSystemResize(edges);return true;}
            auto* menu=qobject_cast<QMenuBar*>(widget);
            if(widget->property("studioDrag").toBool()||(menu&&!menu->actionAt(mouse->position().toPoint()))) {
                if(event->type()==QEvent::MouseButtonDblClick&&qobject_cast<QMainWindow*>(top)){if(top->isMaximized())top->showNormal();else top->showMaximized();}
                else top->windowHandle()->startSystemMove();return true;
            }
        }
        return false;
    }
};
}

bool macTitleBarEnabled() {return qApp->property("studioMacTitleBar").toBool();}

void setMacTitleBarEnabled(bool enabled) {
    qApp->setProperty("studioMacTitleBar",enabled);
    QSettings settings;settings.setValue("appearance/macTitleBar",enabled);settings.sync();
    QList<QPointer<QWidget>> windows;
    for(auto* window:QApplication::topLevelWidgets())if(window->property("studioChrome").toBool())windows.append(window);
    for(const auto& window:windows)if(window){
        applyTitleBar(window,enabled);
        if(auto* action=window->findChild<QAction*>("macTitleBarAction")){QSignalBlocker block(action);action->setChecked(enabled);}
    }
}

void installVisualStyle() {
    if(qApp->property("studioVisualStyle").toBool())return;
    qApp->setProperty("studioVisualStyle",true);initializeVisualResources();
    qApp->setProperty("studioMacTitleBar",QSettings().value("appearance/macTitleBar",false).toBool());
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    // Qt fades or rolls a tooltip in from an opaque snapshot, which would replace its glass.
    QApplication::setEffectEnabled(Qt::UI_FadeTooltip,false);QApplication::setEffectEnabled(Qt::UI_AnimateTooltip,false);
    const auto family=QFontDatabase::families().contains("Segoe UI Variable")?QString("Segoe UI Variable"):QString("Segoe UI");
    qApp->setStyle(new StudioStyle);
    QFont font(family);font.setPixelSize(theme::body);qApp->setFont(font);qApp->setProperty("studioFontFamily",family);
    QPalette palette;
    palette.setColor(QPalette::Window,QColor(theme::window));
    for(auto role:{QPalette::Base,QPalette::ToolTipBase})palette.setColor(role,QColor(theme::panel));
    for(auto role:{QPalette::AlternateBase,QPalette::Button})palette.setColor(role,QColor(theme::surface));
    for(auto role:{QPalette::Text,QPalette::ButtonText,QPalette::WindowText,QPalette::ToolTipText}){
        palette.setColor(role,QColor(theme::text));palette.setColor(QPalette::Disabled,role,QColor(theme::secondary));
    }
    palette.setColor(QPalette::Highlight,QColor(theme::accent));palette.setColor(QPalette::HighlightedText,QColor(theme::window));
    palette.setColor(QPalette::Mid,QColor(theme::border));palette.setColor(QPalette::Light,QColor(theme::scrollHover));
    palette.setColor(QPalette::Dark,QColor(theme::surround));qApp->setPalette(palette);
    QFile file(":/workspace.qss");
    if(!file.open(QIODevice::ReadOnly))qFatal("Missing workspace style");
    auto sheet=QString::fromUtf8(file.readAll());
    sheet.replace("@font",family)
        .replace("@text",theme::text)
        .replace("@window",theme::window)
        .replace("@panel",theme::panel)
        .replace("@surface",theme::surface)
        .replace("@border",theme::border)
        .replace("@secondary",theme::secondary)
        .replace("@accent",theme::accent)
        .replace("@hover",theme::hover)
        .replace("@scrollHover",theme::scrollHover)
        .replace("@surround",theme::surround)
        .replace("@white",theme::white)
        .replace("@radius",QString::number(theme::radius))
        .replace("@panelRadius",QString::number(theme::panelRadius))
        .replace("@label",QString::number(theme::label))
        .replace("@body",QString::number(theme::body))
        .replace("@section",QString::number(theme::section));
    qApp->setStyleSheet(sheet);
    qApp->installEventFilter(new ChromeEvents(qApp));
}

void styleWorkspace(QMainWindow* window) {
    window->setProperty("studioChrome",true);
    auto* menu=window->menuBar();
    auto* identity=new QWidget(menu);identity->setProperty("studioDrag",true);
    auto* row=new QHBoxLayout(identity);row->setContentsMargins(5,0,19,0);row->setSpacing(0);
    for(int i=0;i<3;++i)row->addWidget(new WindowDot(identity,i));
    auto* header=new QWidget(menu);header->setFixedHeight(40);
    auto* left=new QHBoxLayout(header);left->setContentsMargins(12,0,0,0);left->setSpacing(8);
    identity->setObjectName("macControls");left->addWidget(identity);
    auto* file=new QLabel(header);file->setObjectName("documentName");file->setMaximumWidth(300);left->addWidget(file);
    menu->setCornerWidget(header,Qt::TopLeftCorner);
    menu->setFixedHeight(40);window->statusBar()->hide();
    applyTitleBar(window,macTitleBarEnabled());
    for(auto* bar:window->findChildren<QToolBar*>()){bar->setMovable(false);bar->setFloatable(false);}
    for(auto* dock:window->findChildren<QDockWidget*>()) {
        dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
        if(!dock->titleBarWidget()){
            auto* title=new QWidget(dock);title->setObjectName("sectionTitle");auto* layout=new QHBoxLayout(title);
            layout->setContentsMargins(16,8,16,4);
            auto* heading=new QLabel(dock->windowTitle().toUpper(),title);heading->setObjectName("sectionLabel");
            auto font=heading->font();font.setLetterSpacing(QFont::AbsoluteSpacing,.6);heading->setFont(font);
            layout->addWidget(heading);layout->addStretch();dock->setTitleBarWidget(title);
        }
        if(dock->objectName()=="colorWheelDock"||dock->objectName()=="layersDock")dock->setFixedWidth(theme::sidebar);
        if(dock->objectName()!="colorWheelDock"&&dock->objectName()!="layersDock"&&dock->widget()&&dock->widget()->layout())dock->widget()->layout()->setContentsMargins(12,10,12,12);
    }
    auto menus=menu->actions();auto findMenu=[&](const QString& label)->QMenu*{for(auto* action:menus)if(action->text().remove('&')==label)return action->menu();return nullptr;};
    if(auto* view=findMenu("View")){
        view->addSeparator();auto* appearance=view->addMenu("Appearance");
        auto* mac=appearance->addAction("Mac-style title bar");mac->setObjectName("macTitleBarAction");mac->setCheckable(true);mac->setChecked(macTitleBarEnabled());if(const auto* spec=ui::commandSpec("Appearance","Mac-style title bar"))mac->setProperty("commandId",spec->id);
        mac->setToolTip("Use colored window controls on the left. Turn off for the native Windows title bar.");
        QObject::connect(mac,&QAction::toggled,window,[](bool enabled){setMacTitleBarEnabled(enabled);});
    }
    for(const auto& pair:{std::pair{"Clipboard","Edit"},std::pair{"Adjustments","Image"},std::pair{"Canvas","Image"},std::pair{"Transform","Layer"}})
        if(auto* child=findMenu(pair.first))if(auto* parent=findMenu(pair.second)){menu->removeAction(child->menuAction());parent->addSeparator();parent->addMenu(child);}
    for(const auto* title:{"File","Edit","View","Select","Image","Filters","Layer","Help"})if(auto* item=findMenu(title)){menu->removeAction(item->menuAction());menu->addMenu(item);}
    auto* right=new QWidget(menu);right->setFixedHeight(40);
    auto* buttons=new QHBoxLayout(right);buttons->setContentsMargins(0,0,12,0);buttons->setSpacing(8);
    auto* zoom=new QToolButton(right);zoom->setObjectName("zoomReset");zoom->setToolTip("Restablecer zoom al 100%");
    buttons->addWidget(zoom);
    auto* more=new QToolButton(right);more->setObjectName("headerAction");more->setFixedSize(32,32);
    more->setText("•••");more->setToolTip("Menú");more->setPopupMode(QToolButton::InstantPopup);
    auto* overflow=new QMenu(more);
    for(auto* action:menu->actions()){menu->removeAction(action);overflow->addAction(action);}
    overflow->addSeparator();
    auto* options=overflow->addAction("Opciones de herramienta");
    options->setObjectName("toolOptionsVisible");options->setCheckable(true);
    if(auto* transform=window->findChild<QDockWidget*>("transformDock")){
        overflow->addAction(transform->toggleViewAction());transform->hide();
    }
    more->setMenu(overflow);buttons->addWidget(more);menu->setCornerWidget(right,Qt::TopRightCorner);
}
}
