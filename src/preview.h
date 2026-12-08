#pragma once
#include <QWidget>
#include "collage.h"
class Preview final : public QWidget {
    Q_OBJECT
    Collage &model;
    int selected=-1;
    bool dragging=false;
    QPointF previous;
    QRectF frame() const;
    int hit(QPointF position) const;
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
public:
    explicit Preview(Collage &model,QWidget *parent=nullptr);
    int selection() const {return selected;}
    void clearSelection();
signals:
    void selectionChanged();
    void cycleRequested();
};
