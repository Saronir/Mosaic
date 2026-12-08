#pragma once
#include "database.h"
#include "fetchworker.h"
#include "collage.h"
#include <QWidget>
class QListWidget; class QLineEdit; class QSpinBox; class QCheckBox; class QPushButton; class QProgressBar; class QPlainTextEdit; class Preview;
class Window final : public QWidget {
    Database db;
    QList<Collection> collections;
    QListWidget *list; QLineEdit *name,*keywords,*rejected,*saveFolder;
    QSpinBox *target,*tiles,*width,*height,*gap;
    QCheckBox *independent,*all,*wallhaven,*openverse;
    Preview *preview;
    QPushButton *add,*edit,*fetch,*importFiles,*cancel,*generate,*apply,*save,*cycle,*reset,*library;
    QProgressBar *bar; QPlainTextEdit *log;
    FetchWorker *worker=nullptr; Collage collage; int collageCollection=-1;
    void reload(); void start(QStringList files={}); void updateButtons(); void loadSelection();
    void saveCollection(bool update); void browseLibrary(); void cycleTile(); void saveWallpaper(bool applyDesktop);
public:
    Window(); ~Window() override;
};
