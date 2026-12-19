#pragma once
#include <QIcon>

namespace compositor::ui {
enum class EditorIcon {
    Move, Marquee, EllipseMarquee, Lasso, Polygon, Wand, Crop, Brush, Eraser,
    Heal, Clone, Retouch, Gradient, Shape, Hand, Type, Group, Mask, Delete,
    Close, Minus, Maximize, Plus, Folder, File, ChevronDown, ChevronUp, ChevronLeft, ChevronRight, Link, Object,
    Rectangle, Ellipse, Line, Undo, Redo
};
void paintToolSymbol(QPainter&, const QString&, QRectF, const QColor&);
QIcon editorIcon(EditorIcon icon);
}
