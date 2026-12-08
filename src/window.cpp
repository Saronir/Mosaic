#include "window.h"
#include "preview.h"
#include <QtWidgets>
#include <QProcess>
#include <QUrl>
#include <QScreen>
#include <QUuid>
#include <QDateTime>
#include <QSaveFile>
#include <QSettings>
#include <QDir>
#include <QImageReader>
#include <stdexcept>

static QSpinBox *spin(int lo,int hi,int value) {auto *s=new QSpinBox; s->setRange(lo,hi);s->setValue(value);return s;}
Window::Window():db(Database::defaultRoot()) {
    setWindowTitle("Mosaic 0.2 — wallpaper collage"); resize(1250,850);
    auto *root=new QHBoxLayout(this); auto *left=new QVBoxLayout; auto *right=new QVBoxLayout; root->addLayout(left,1);root->addLayout(right,2);
    auto *heading=new QLabel("Collections"); QFont font=heading->font();font.setPointSize(16);font.setBold(true);heading->setFont(font);left->addWidget(heading);
    list=new QListWidget; left->addWidget(list,1);
    auto *form=new QFormLayout; name=new QLineEdit; name->setPlaceholderText("Dark anime"); keywords=new QLineEdit;keywords->setPlaceholderText("dark, anime, horror");
    rejected=new QLineEdit;rejected->setPlaceholderText("text, watermark, bright");
    wallhaven=new QCheckBox("Wallhaven");wallhaven->setChecked(true);openverse=new QCheckBox("Openverse");
    auto *sources=new QHBoxLayout;sources->addWidget(wallhaven);sources->addWidget(openverse);
    target=spin(1,1000,200);independent=new QCheckBox("Search keywords independently");
    form->addRow("Name",name);form->addRow("Keywords",keywords);form->addRow("Reject keywords",rejected);form->addRow("Sources",sources);form->addRow("Target images",target);form->addRow(independent);left->addLayout(form);
    auto *note=new QLabel("Select neither source for a local-only collection. Exclusions apply to future internet fetches.");note->setWordWrap(true);left->addWidget(note);
    add=new QPushButton("Add as new");edit=new QPushButton("Save changes to selected");auto *edits=new QHBoxLayout;edits->addWidget(add);edits->addWidget(edit);left->addLayout(edits);
    fetch=new QPushButton("Fetch selected collection");importFiles=new QPushButton("Import local images");cancel=new QPushButton("Cancel job");library=new QPushButton("Browse / remove library images");
    left->addWidget(fetch);left->addWidget(importFiles);left->addWidget(library);left->addWidget(cancel);
    bar=new QProgressBar;left->addWidget(bar);log=new QPlainTextEdit;log->setReadOnly(true);log->setMaximumBlockCount(200);log->setMaximumHeight(100);left->addWidget(log);
    auto *settings=new QFormLayout;all=new QCheckBox("Use entire image library");all->setChecked(true);tiles=spin(1,64,12);gap=spin(0,100,8);
    auto *screen=QApplication::primaryScreen(); QSize resolution=screen?screen->size()*screen->devicePixelRatio():QSize(1920,1080);
    width=spin(320,7680,resolution.width());height=spin(240,4320,resolution.height());
    settings->addRow(all);settings->addRow("Images per collage",tiles);settings->addRow("Width (px)",width);settings->addRow("Height (px)",height);settings->addRow("Gap (px)",gap);
    QSettings prefs;saveFolder=new QLineEdit(prefs.value("wallpaperFolder",Database::defaultRoot()+"/wallpapers").toString());saveFolder->setReadOnly(true);
    auto *browse=new QPushButton("Browse…");auto *folderRow=new QHBoxLayout;folderRow->addWidget(saveFolder,1);folderRow->addWidget(browse);settings->addRow("Save folder",folderRow);right->addLayout(settings);
    preview=new Preview(collage);right->addWidget(preview,1);
    auto *hint=new QLabel("Click a tile to select it. Drag to reposition its crop; double-click to replace it. Changes to layout settings take effect on Generate.");hint->setWordWrap(true);right->addWidget(hint);
    auto *buttons=new QHBoxLayout;generate=new QPushButton("Generate / shuffle");cycle=new QPushButton("Cycle selected image");reset=new QPushButton("Reset crop");buttons->addWidget(generate);buttons->addWidget(cycle);buttons->addWidget(reset);right->addLayout(buttons);
    auto *exports=new QHBoxLayout;save=new QPushButton("Save wallpaper");apply=new QPushButton("Save & apply GNOME wallpaper");exports->addWidget(save);exports->addWidget(apply);right->addLayout(exports);
    auto *location=new QLabel("Data: "+Database::defaultRoot());location->setWordWrap(true);location->setTextInteractionFlags(Qt::TextSelectableByMouse);right->addWidget(location);
    connect(add,&QPushButton::clicked,this,[this]{saveCollection(false);});connect(edit,&QPushButton::clicked,this,[this]{saveCollection(true);});
    connect(list,&QListWidget::currentRowChanged,this,[this]{loadSelection();updateButtons();});connect(all,&QCheckBox::toggled,this,[this]{updateButtons();});
    connect(fetch,&QPushButton::clicked,this,[this]{start();});connect(importFiles,&QPushButton::clicked,this,[this]{auto files=QFileDialog::getOpenFileNames(this,"Import into selected collection",{},"Images (*.jpg *.jpeg *.png *.webp)");if(!files.isEmpty())start(files);});
    connect(cancel,&QPushButton::clicked,this,[this]{if(worker){worker->requestInterruption();cancel->setEnabled(false);}});
    connect(library,&QPushButton::clicked,this,[this]{browseLibrary();});
    connect(generate,&QPushButton::clicked,this,[this]{try {int id=all->isChecked()?-1:collections.at(list->currentRow()).id;collage.generate(db.paths(id),QSize(width->value(),height->value()),tiles->value(),gap->value());collageCollection=id;preview->clearSelection();updateButtons();}catch(const std::exception &e){QMessageBox::warning(this,"Collage",e.what());}});
    connect(preview,&Preview::selectionChanged,this,[this]{updateButtons();});connect(preview,&Preview::cycleRequested,this,[this]{cycleTile();});connect(cycle,&QPushButton::clicked,this,[this]{cycleTile();});
    connect(reset,&QPushButton::clicked,this,[this]{collage.reset(preview->selection());preview->update();});
    connect(browse,&QPushButton::clicked,this,[this]{auto path=QFileDialog::getExistingDirectory(this,"Wallpaper save folder",saveFolder->text());if(!path.isEmpty()){saveFolder->setText(path);QSettings().setValue("wallpaperFolder",path);}});
    connect(save,&QPushButton::clicked,this,[this]{saveWallpaper(false);});connect(apply,&QPushButton::clicked,this,[this]{saveWallpaper(true);});reload();
}
Window::~Window(){if(worker){worker->requestInterruption();worker->wait();delete worker;}}
void Window::loadSelection(){int row=list->currentRow();if(row<0||row>=collections.size())return;const auto &c=collections[row];name->setText(c.name);keywords->setText(c.keywords);rejected->setText(c.rejected);target->setValue(c.target);independent->setChecked(c.independent);wallhaven->setChecked(c.provider.contains("Wallhaven"));openverse->setChecked(c.provider.contains("Openverse"));}
void Window::saveCollection(bool update){try{
    QString n=name->text().trimmed(),k=keywords->text().trimmed();QStringList sources;if(wallhaven->isChecked())sources<<"Wallhaven";if(openverse->isChecked())sources<<"Openverse";if(sources.isEmpty())sources<<"Local only";
    bool hasTerm=false;for(const auto &term:k.split(','))if(!term.trimmed().isEmpty())hasTerm=true;
    if(n.isEmpty()||(!hasTerm&&sources.first()!="Local only"))throw std::runtime_error("Enter a collection name and at least one internet search keyword.");
    QString providers=sources.join(',');if(update){if(list->currentRow()<0)return;db.updateCollection({collections.at(list->currentRow()).id,n,k,providers,target->value(),independent->isChecked(),rejected->text()});}
    else db.addCollection(n,k,providers,target->value(),independent->isChecked(),rejected->text());
    reload();for(int i=0;i<collections.size();++i)if(collections[i].name==n){list->setCurrentRow(i);break;}
}catch(const std::exception &e){QMessageBox::warning(this,"Collection",e.what());}}
void Window::reload(){int previous=list->currentRow();if(previous>=0 && previous<collections.size())previous=collections[previous].id;else previous=-1;
    collections=db.collections();list->clear();int row=0,select=-1;for(const auto &c:collections){list->addItem(QString("%1  (%2/%3)\n%4 · %5").arg(c.name).arg(db.count(c.id)).arg(c.target).arg(c.provider,c.keywords));if(c.id==previous)select=row;++row;}if(!collections.isEmpty())list->setCurrentRow(select>=0?select:0);updateButtons();}
void Window::updateButtons(){int row=list->currentRow();bool selected=row>=0 && row<collections.size();add->setEnabled(!worker);edit->setEnabled(!worker&&selected);fetch->setEnabled(!worker&&selected&&collections[row].provider!="Local only");importFiles->setEnabled(!worker&&selected);cancel->setEnabled(worker!=nullptr);library->setEnabled(!worker);generate->setEnabled(all->isChecked()||selected);save->setEnabled(!collage.empty());apply->setEnabled(!collage.empty());bool tile=!collage.empty()&&preview->selection()>=0;cycle->setEnabled(tile);reset->setEnabled(tile);}
void Window::start(QStringList files){if(worker||list->currentRow()<0)return;worker=new FetchWorker(Database::defaultRoot(),collections.at(list->currentRow()),files,this);bar->setValue(0);updateButtons();
    connect(worker,&FetchWorker::progress,this,[this](int n,int max,QString message){bar->setRange(0,max);bar->setValue(n);bar->setFormat(message);});
    connect(worker,&FetchWorker::report,this,[this](QString message){log->appendPlainText(message);});
    connect(worker,&QThread::finished,this,[this]{auto *done=worker;worker=nullptr;done->deleteLater();try{reload();}catch(const std::exception &e){log->appendPlainText(e.what());updateButtons();}});worker->start();}
void Window::cycleTile(){try{if(!collage.cycle(preview->selection(),db.paths(collageCollection)))QMessageBox::information(this,"Cycle image","No unused readable images remain in this collage's source library.");preview->update();}catch(const std::exception &e){QMessageBox::warning(this,"Cycle image",e.what());}}
void Window::browseLibrary(){
    try {
        QDialog dialog(this);dialog.setWindowTitle("Image library");dialog.resize(900,560);auto *outer=new QVBoxLayout(&dialog);
        auto *scope=new QComboBox;scope->addItem("Entire library",-1);for(const auto &c:collections)scope->addItem(c.name,c.id);outer->addWidget(scope);
        auto *body=new QHBoxLayout;auto *entries=new QListWidget;body->addWidget(entries,1);auto *image=new QLabel;image->setAlignment(Qt::AlignCenter);image->setMinimumSize(400,320);body->addWidget(image,2);outer->addLayout(body,1);
        auto *block=new QCheckBox("Also block this image from future downloads");block->setChecked(true);outer->addWidget(block);
        auto *actions=new QHBoxLayout;auto *remove=new QPushButton("Remove selected image everywhere");auto *close=new QPushButton("Close");actions->addWidget(remove);actions->addWidget(close);outer->addLayout(actions);
        QList<LibraryImage> rows;
        auto populate=[&]{rows=db.library(scope->currentData().toInt());entries->clear();for(const auto &r:rows)entries->addItem(QString("%1 · %2 × %3\n%4").arg(r.id).arg(r.width).arg(r.height).arg(r.title));image->clear();remove->setEnabled(false);if(!rows.isEmpty())entries->setCurrentRow(0);};
        connect(entries,&QListWidget::currentRowChanged,&dialog,[&](int row){remove->setEnabled(row>=0&&row<rows.size());image->clear();if(row<0||row>=rows.size())return;QImageReader reader(rows[row].path);reader.setAutoTransform(true);QImage decoded=reader.read();if(decoded.isNull())image->setText("Image file is missing or unreadable");else image->setPixmap(QPixmap::fromImage(decoded.scaled(400,360,Qt::KeepAspectRatio,Qt::SmoothTransformation)));});
        connect(scope,&QComboBox::currentIndexChanged,&dialog,[&]{try{populate();}catch(const std::exception &e){QMessageBox::warning(&dialog,"Library",e.what());}});
        connect(close,&QPushButton::clicked,&dialog,&QDialog::accept);
        connect(remove,&QPushButton::clicked,&dialog,[&]{int row=entries->currentRow();if(row<0||row>=rows.size())return;auto entry=rows[row];if(QMessageBox::question(&dialog,"Remove image?","Delete this image from every collection and remove the stored file? Existing exported wallpapers are unchanged.")!=QMessageBox::Yes)return;
            try{db.removeImage(entry.id,block->isChecked());}catch(const std::exception &e){QMessageBox::warning(&dialog,"Remove image",e.what());}
            // If the selected collage contains the deleted image, replace only that tile, or clear if no spare is available.
            try{auto available=db.paths(collageCollection);for(int i=0;i<collage.tiles().size();++i)if(collage.tiles()[i].path==entry.path&&!available.contains(entry.path)){if(!collage.cycle(i,available)){collage.clear();preview->clearSelection();log->appendPlainText("Collage cleared: no replacement image available.");break;}}preview->update();populate();updateButtons();}catch(const std::exception &e){QMessageBox::warning(&dialog,"Library",e.what());}
        });
        populate();dialog.exec();reload();
    }catch(const std::exception &e){QMessageBox::warning(this,"Library",e.what());}
}
void Window::saveWallpaper(bool applyDesktop){try{
    if(collage.empty())return;
    QString folder=saveFolder->text();if(!QDir().mkpath(folder))throw std::runtime_error("Cannot create wallpaper directory");
    QString path=QDir(folder).filePath("mosaic-"+QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss")+"-"+QUuid::createUuid().toString(QUuid::WithoutBraces).left(8)+".jpg");
    QImage output=collage.render();QSaveFile file(path);if(!file.open(QIODevice::WriteOnly)||!output.save(&file,"JPG",94)||!file.commit())throw std::runtime_error("Could not save collage");
    log->appendPlainText("Saved: "+path);if(!applyDesktop)return;
    const QString uri=QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded);QStringList failed;
    for(const QString &key:{QString("picture-uri"),QString("picture-uri-dark")}){
        QProcess p;p.start("gsettings",{"set","org.gnome.desktop.background",key,uri});if(!p.waitForFinished(4000)){p.kill();p.waitForFinished();failed<<key;}else if(p.exitStatus()!=QProcess::NormalExit||p.exitCode()!=0)failed<<key;}
    if(!failed.isEmpty())QMessageBox::warning(this,"Wallpaper","Saved: "+path+"\nCould not set: "+failed.join(", ")+". Apply manually in desktop settings.");else log->appendPlainText("Applied: "+path);
}catch(const std::exception &e){QMessageBox::warning(this,"Wallpaper",e.what());}}
