#include "preview.h"
#include <QPainter>
#include <QColor>
#include <QMouseEvent>
#include <algorithm>
Preview::Preview(Collage &m,QWidget *parent):QWidget(parent),model(m) {setMinimumSize(320,180);setCursor(Qt::OpenHandCursor);}
QRectF Preview::frame() const {
    if(model.empty()) return {};
    double scale=std::min(double(width())/model.size().width(),double(height())/model.size().height());
    QSizeF size(model.size().width()*scale,model.size().height()*scale);
    return QRectF(QPointF((width()-size.width())/2,(height()-size.height())/2),size);
}
int Preview::hit(QPointF pos) const {
    auto f=frame(); if(!f.contains(pos)||f.isEmpty()) return -1;
    double scale=f.width()/model.size().width(); QPointF canvas=(pos-f.topLeft())/scale;
    for(int i=0;i<model.tiles().size();++i) if(QRectF(model.tiles()[i].rect).contains(canvas)) return i;
    return -1;
}
void Preview::paintEvent(QPaintEvent *) {
    QPainter painter(this); painter.fillRect(rect(),QColor("#101014"));
    if(model.empty()) {painter.setPen(Qt::white);painter.drawText(rect(),Qt::AlignCenter,"Generate a collage to preview it here.");return;}
    auto f=frame(); double scale=f.width()/model.size().width();
    painter.save(); painter.translate(f.topLeft());painter.scale(scale,scale);model.paint(painter);
    if(selected>=0 && selected<model.tiles().size()) {QPen pen(QColor("#6cdcf6"),2);pen.setCosmetic(true);painter.setPen(pen);painter.setBrush(Qt::NoBrush);painter.drawRect(QRectF(model.tiles()[selected].rect).adjusted(1/scale,1/scale,-1/scale,-1/scale));}
    painter.restore();
}
void Preview::mousePressEvent(QMouseEvent *e) {
    if(e->button()!=Qt::LeftButton) return;
    selected=hit(e->position());dragging=selected>=0;previous=e->position();if(dragging)setCursor(Qt::ClosedHandCursor);update();emit selectionChanged();
}
void Preview::mouseMoveEvent(QMouseEvent *e) {
    if(!dragging || model.empty() || frame().isEmpty()) return;
    double scale=frame().width()/model.size().width();model.pan(selected,(e->position()-previous)/scale);previous=e->position();update();
}
void Preview::mouseReleaseEvent(QMouseEvent *e) {if(e->button()==Qt::LeftButton){dragging=false;setCursor(Qt::OpenHandCursor);}}
void Preview::mouseDoubleClickEvent(QMouseEvent *e) {if(e->button()==Qt::LeftButton && hit(e->position())>=0){selected=hit(e->position());emit selectionChanged();emit cycleRequested();}}
void Preview::clearSelection(){selected=-1;dragging=false;setCursor(Qt::OpenHandCursor);update();emit selectionChanged();}
