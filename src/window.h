#pragma once
#include "database.h"
#include "fetchworker.h"
#include <QWidget>
#include <QImage>
class QListWidget; class QLineEdit; class QComboBox; class QSpinBox; class QCheckBox; class QLabel; class QPushButton; class QProgressBar; class QPlainTextEdit;
class Window final : public QWidget {
    Database db;
    QList<Collection> collections;
    QListWidget *list; QLineEdit *name,*keywords; QComboBox *provider; QSpinBox *target,*tiles,*width,*height,*gap;
    QCheckBox *independent,*all; QLabel *preview; QPushButton *add,*fetch,*importFiles,*cancel,*generate,*apply; QProgressBar *bar; QPlainTextEdit *log;
    FetchWorker *worker=nullptr; QImage collage;
    void reload(); void start(QStringList files={}); void updateButtons(); void renderPreview(); void setWallpaper();
protected:
    void resizeEvent(QResizeEvent *event) override;
public:
    Window(); ~Window() override;
};
