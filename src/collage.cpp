#include "collage.h"
#include <QRandomGenerator>
#include <QPainter>
#include <QColor>
#include <QImageReader>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

// Recursive binary space partition: each leaf is a tile, and the leaves cover the canvas.
static void split(QRect r,int n,QList<QRect> &out) {
    if(n==1) {out << r; return;}
    int left=n/2, right=n-left;
    bool vertical=r.width()>=r.height();
    // Perturb the proportional split to produce differently sized tiles.
    double ratio=std::clamp(double(left)/n + (QRandomGenerator::global()->generateDouble()-.5)*.26,.30,.70);
    int dim=vertical?r.width():r.height(); int cut=std::clamp(int(dim*ratio),1,dim-1);
    if(vertical) {split(QRect(r.x(),r.y(),cut,r.height()),left,out);split(QRect(r.x()+cut,r.y(),r.width()-cut,r.height()),right,out);}
    else {split(QRect(r.x(),r.y(),r.width(),cut),left,out);split(QRect(r.x(),r.y()+cut,r.width(),r.height()-cut),right,out);}
}
QList<QRect> Collage::layout(QRect canvas,int count) {
    if(count<1 || count>64 || canvas.width()<320 || canvas.height()<240) throw std::runtime_error("Unsupported layout dimensions or tile count");
    QList<QRect> tiles; split(canvas,count,tiles); return tiles;
}
QRectF Collage::cropRect(QSize source,QSize target,QPointF anchor) {
    double scale=std::max(double(target.width())/source.width(),double(target.height())/source.height());
    double w=std::min(double(source.width()),target.width()/scale), h=std::min(double(source.height()),target.height()/scale);
    return QRectF((source.width()-w)*anchor.x(),(source.height()-h)*anchor.y(),w,h);
}
bool Collage::load(Tile &tile,const QString &path) {
    QImageReader reader(path); reader.setAutoTransform(true);
    QImage image=reader.read(); if(image.isNull()) return false;
    tile.path=path; tile.sourceSize=image.size(); tile.anchor=QPointF(.5,.5);
    const int bound=std::clamp(std::max(tile.rect.width(),tile.rect.height()),256,1600);
    tile.preview=(image.width()>bound || image.height()>bound)?image.scaled(bound,bound,Qt::KeepAspectRatio,Qt::SmoothTransformation):image;
    return true;
}
void Collage::generate(const QStringList &paths,QSize size,int count,int gap) {
    if(paths.size()<count) throw std::runtime_error("Not enough images in selected library");
    auto rects=layout(QRect(QPoint(0,0),size),count); QList<Tile> nextItems; int next=0;
    for(QRect rect:rects) {
        int inset=std::min({gap/2,(rect.width()-1)/2,(rect.height()-1)/2}); rect.adjust(inset,inset,-inset,-inset);
        Tile tile; tile.rect=rect;
        while(next<paths.size() && !load(tile,paths[next++])) {}
        if(tile.preview.isNull()) throw std::runtime_error("Not enough readable images; check the library files");
        nextItems << tile;
    }
    canvas=size; items=std::move(nextItems);
}
bool Collage::cycle(int index,const QStringList &paths) {
    if(index<0 || index>=items.size()) return false;
    for(const auto &path:paths) {
        bool used=false; for(const auto &tile:items) if(tile.path==path) {used=true;break;}
        if(!used && load(items[index],path)) return true;
    }
    return false;
}
void Collage::pan(int index,QPointF delta) {
    if(index<0 || index>=items.size()) return;
    auto &tile=items[index]; auto crop=cropRect(tile.sourceSize,tile.rect.size(),tile.anchor);
    // Convert preview canvas displacement to normalized source crop displacement.
    double sx=crop.width()/tile.rect.width(), sy=crop.height()/tile.rect.height();
    double tx=tile.sourceSize.width()-crop.width(),ty=tile.sourceSize.height()-crop.height();
    if(tx>1e-6) tile.anchor.setX(std::clamp(tile.anchor.x()-delta.x()*sx/tx,0.0,1.0));
    if(ty>1e-6) tile.anchor.setY(std::clamp(tile.anchor.y()-delta.y()*sy/ty,0.0,1.0));
}
void Collage::reset(int index) {if(index>=0 && index<items.size()) items[index].anchor=QPointF(.5,.5);}
void Collage::paint(QPainter &painter) const {
    painter.fillRect(QRect(QPoint(0,0),canvas),QColor("#17171b"));
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    for(const auto &tile:items) painter.drawImage(QRectF(tile.rect),tile.preview,cropRect(tile.preview.size(),tile.rect.size(),tile.anchor));
}
QImage Collage::render() const {
    if(empty()) throw std::runtime_error("Generate a collage first");
    QImage result(canvas,QImage::Format_RGB32); if(result.isNull()) throw std::runtime_error("Cannot allocate collage");
    result.fill(QColor("#17171b")); QPainter painter(&result); painter.setRenderHint(QPainter::SmoothPixmapTransform);
    for(const auto &tile:items) {
        QImageReader reader(tile.path); reader.setAutoTransform(true); QImage image=reader.read();
        if(image.isNull()) throw std::runtime_error("Cannot read image: "+tile.path.toStdString());
        painter.drawImage(QRectF(tile.rect),image,cropRect(image.size(),tile.rect.size(),tile.anchor));
    }
    painter.end(); return result;
}
