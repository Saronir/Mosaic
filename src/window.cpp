#include "window.h"
#include "collage.h"
#include <QtWidgets>
#include <QProcess>
#include <QUrl>
#include <QScreen>
#include <QUuid>
#include <QDateTime>
#include <QSaveFile>
#include <stdexcept>

static QSpinBox *spin(int lo,int hi,int value) {auto *s=new QSpinBox; s->setRange(lo,hi);s->setValue(value);return s;}
Window::Window():db(Database::defaultRoot()) {
    setWindowTitle("Mosaic — wallpaper collage"); resize(1100,720);
    auto *root=new QHBoxLayout(this); auto *left=new QVBoxLayout; auto *right=new QVBoxLayout; root->addLayout(left,1);root->addLayout(right,2);
    auto *heading=new QLabel("Collections"); QFont font=heading->font();font.setPointSize(16);font.setBold(true);heading->setFont(font);left->addWidget(heading);
    list=new QListWidget; left->addWidget(list,1);
    auto *form=new QFormLayout; name=new QLineEdit; name->setPlaceholderText("Dark anime"); keywords=new QLineEdit;keywords->setPlaceholderText("dark, anime, horror");
    provider=new QComboBox;provider->addItems({"Wallhaven","Openverse","Local only"}); target=spin(1,1000,200);independent=new QCheckBox("Search keywords independently");
    form->addRow("Name",name);form->addRow("Keywords",keywords);form->addRow("Provider",provider);form->addRow("Target images",target);form->addRow(independent);left->addLayout(form);
    add=new QPushButton("Add collection");fetch=new QPushButton("Fetch selected collection");importFiles=new QPushButton("Import local images");cancel=new QPushButton("Cancel job");
    left->addWidget(add);left->addWidget(fetch);left->addWidget(importFiles);left->addWidget(cancel);
    bar=new QProgressBar;left->addWidget(bar);log=new QPlainTextEdit;log->setReadOnly(true);log->setMaximumBlockCount(200);log->setMaximumHeight(125);left->addWidget(log);
    auto *settings=new QFormLayout;all=new QCheckBox("Use entire image library");all->setChecked(true);tiles=spin(1,64,12);gap=spin(0,100,8);
    auto *screen=QApplication::primaryScreen(); QSize resolution=screen?screen->size()*screen->devicePixelRatio():QSize(1920,1080);
    width=spin(320,7680,resolution.width());height=spin(240,4320,resolution.height());
    settings->addRow(all);settings->addRow("Images per collage",tiles);settings->addRow("Width (px)",width);settings->addRow("Height (px)",height);settings->addRow("Gap (px)",gap);right->addLayout(settings);
    preview=new QLabel("Generate a collage to preview it here.");preview->setAlignment(Qt::AlignCenter);preview->setMinimumSize(320,180);preview->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);preview->setStyleSheet("background:#17171b; color:#eeeeee;");right->addWidget(preview,1);
    auto *buttons=new QHBoxLayout;generate=new QPushButton("Generate / shuffle");apply=new QPushButton("Apply GNOME wallpaper");buttons->addWidget(generate);buttons->addWidget(apply);right->addLayout(buttons);
    auto *location=new QLabel("Data: "+Database::defaultRoot());location->setWordWrap(true);location->setTextInteractionFlags(Qt::TextSelectableByMouse);right->addWidget(location);
    connect(add,&QPushButton::clicked,this,[this]{try {
        const QString n=name->text().trimmed(),k=keywords->text().trimmed();
        bool hasTerm=false;for(const auto &term:k.split(',')) if(!term.trimmed().isEmpty()) hasTerm=true;
        if(n.isEmpty() || (!hasTerm && provider->currentText()!="Local only")) throw std::runtime_error("Enter a collection name and at least one keyword for an internet search.");
        db.addCollection(n,k,provider->currentText(),target->value(),independent->isChecked());reload();name->clear();keywords->clear();
    }catch(const std::exception &e){QMessageBox::warning(this,"Collection",e.what());}});
    connect(list,&QListWidget::currentRowChanged,this,[this]{updateButtons();});connect(all,&QCheckBox::toggled,this,[this]{updateButtons();});
    connect(fetch,&QPushButton::clicked,this,[this]{start();});connect(importFiles,&QPushButton::clicked,this,[this]{auto files=QFileDialog::getOpenFileNames(this,"Import into selected collection",{},"Images (*.jpg *.jpeg *.png *.webp)");if(!files.isEmpty())start(files);});
    connect(cancel,&QPushButton::clicked,this,[this]{if(worker){worker->requestInterruption();cancel->setEnabled(false);}});
    connect(generate,&QPushButton::clicked,this,[this]{try {int id=all->isChecked()?-1:collections.at(list->currentRow()).id; collage=Collage::render(db.paths(id),QSize(width->value(),height->value()),tiles->value(),gap->value());renderPreview();updateButtons();}catch(const std::exception &e){QMessageBox::warning(this,"Collage",e.what());}});
    connect(apply,&QPushButton::clicked,this,[this]{setWallpaper();});reload();
}
Window::~Window(){if(worker){worker->requestInterruption();worker->wait();delete worker;}}
void Window::reload(){int previous=list->currentRow();if(previous>=0 && previous<collections.size())previous=collections[previous].id;else previous=-1;
    collections=db.collections();list->clear();int row=0,select=-1;for(const auto &c:collections){list->addItem(QString("%1  (%2/%3)\n%4 · %5").arg(c.name).arg(db.count(c.id)).arg(c.target).arg(c.provider,c.keywords));if(c.id==previous)select=row;++row;}if(!collections.isEmpty())list->setCurrentRow(select>=0?select:0);updateButtons();}
void Window::updateButtons(){int row=list->currentRow();bool selected=row>=0 && row<collections.size();add->setEnabled(!worker);fetch->setEnabled(!worker&&selected&&collections[row].provider!="Local only");importFiles->setEnabled(!worker&&selected);cancel->setEnabled(worker!=nullptr);generate->setEnabled(all->isChecked()||selected);apply->setEnabled(!collage.isNull());}
void Window::start(QStringList files){if(worker||list->currentRow()<0)return;worker=new FetchWorker(Database::defaultRoot(),collections.at(list->currentRow()),files,this);bar->setValue(0);updateButtons();
    connect(worker,&FetchWorker::progress,this,[this](int n,int max,QString message){bar->setRange(0,max);bar->setValue(n);bar->setFormat(message);});
    connect(worker,&FetchWorker::report,this,[this](QString message){log->appendPlainText(message);});
    connect(worker,&QThread::finished,this,[this]{auto *done=worker;worker=nullptr;done->deleteLater();try{reload();}catch(const std::exception &e){log->appendPlainText(e.what());updateButtons();}});worker->start();}
void Window::renderPreview(){if(!collage.isNull())preview->setPixmap(QPixmap::fromImage(collage).scaled(preview->size(),Qt::KeepAspectRatio,Qt::SmoothTransformation));}
void Window::resizeEvent(QResizeEvent *event){QWidget::resizeEvent(event);renderPreview();}
void Window::setWallpaper(){if(collage.isNull())return;
    QString path=Database::defaultRoot()+"/wallpapers/"+QUuid::createUuid().toString(QUuid::WithoutBraces)+".jpg";
    QSaveFile file(path);if(!file.open(QIODevice::WriteOnly)||!collage.save(&file,"JPG",94)||!file.commit()){QMessageBox::warning(this,"Wallpaper","Could not save collage");return;}
    const QString uri=QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded);QStringList failed;
    for(const QString &key:{QString("picture-uri"),QString("picture-uri-dark")}){
        QProcess p;p.start("gsettings",{"set","org.gnome.desktop.background",key,uri});if(!p.waitForFinished(4000)){p.kill();p.waitForFinished();failed<<key;}else if(p.exitStatus()!=QProcess::NormalExit||p.exitCode()!=0)failed<<key;}
    if(!failed.isEmpty())QMessageBox::warning(this,"Wallpaper","Saved: "+path+"\nCould not set: "+failed.join(", ")+". Apply manually in desktop settings.");else log->appendPlainText("Applied: "+path);
}
