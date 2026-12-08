#include "collage.h"
#include <QRandomGenerator>
#include <QPainter>
#include <QImageReader>
#include <algorithm>
#include <cmath>
#include <stdexcept>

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
QImage Collage::render(const QStringList &paths,QSize size,int count,int gap) {
    if(paths.size()<count) throw std::runtime_error("Not enough images in selected library");
    auto tiles=layout(QRect(QPoint(0,0),size),count); QImage result(size,QImage::Format_RGB32); if(result.isNull()) throw std::runtime_error("Cannot allocate collage");
    result.fill(QColor("#17171b")); QPainter painter(&result); painter.setRenderHint(QPainter::SmoothPixmapTransform); int next=0;
    for(QRect tile:tiles) {
        int inset=std::min({gap/2,(tile.width()-1)/2,(tile.height()-1)/2}); tile.adjust(inset,inset,-inset,-inset);
        QImage image; while(next<paths.size() && image.isNull()) {QImageReader reader(paths[next++]); reader.setAutoTransform(true); image=reader.read();}
        if(image.isNull()) throw std::runtime_error("Not enough readable images; check the library files");
        // Crop the source to the tile aspect ratio instead of stretching the artwork.
        double scale=std::max(double(tile.width())/image.width(),double(tile.height())/image.height());
        double w=tile.width()/scale,h=tile.height()/scale;
        painter.drawImage(QRectF(tile),image,QRectF((image.width()-w)/2,(image.height()-h)/2,w,h));
    }
    painter.end(); return result;
}
