#pragma once
#include <QImage>
#include <QStringList>
#include <QRect>
#include <QList>
class Collage {
public:
    static QList<QRect> layout(QRect canvas,int count);
    static QImage render(const QStringList &randomPaths,QSize size,int count,int gap);
};
