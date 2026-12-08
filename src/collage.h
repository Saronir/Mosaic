#pragma once
#include <QImage>
#include <QStringList>
#include <QRect>
#include <QList>
#include <QPointF>
class QPainter;
struct Tile {
    QRect rect;           // Fixed canvas rectangle, including the configured gap inset.
    QString path;
    QPointF anchor{0.5,0.5}; // Normalized position within the available crop travel.
    QImage preview;       // Bounded cache; full-resolution files are read only on export.
    QSize sourceSize;
};
class Collage {
    QSize canvas;
    QList<Tile> items;
    static bool load(Tile &tile,const QString &path);
public:
    static QList<QRect> layout(QRect canvas,int count);
    static QRectF cropRect(QSize source,QSize target,QPointF anchor);
    void generate(const QStringList &paths,QSize size,int count,int gap);
    bool cycle(int index,const QStringList &paths);
    void pan(int index,QPointF canvasDelta);
    void reset(int index);
    void clear() {items.clear(); canvas=QSize();}
    bool empty() const {return items.isEmpty();}
    QSize size() const {return canvas;}
    const QList<Tile>& tiles() const {return items;}
    void paint(QPainter &painter) const;
    QImage render() const;
};
