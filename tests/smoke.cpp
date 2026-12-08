#include "database.h"
#include "collage.h"
#include "provider.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QBuffer>
#include <QFile>
#include <QUrl>
#include <QUrlQuery>
#include <QColor>
#include <iostream>
#include <stdexcept>
#include <cmath>

static void check(bool condition,const char *message) {if(!condition)throw std::runtime_error(message);}
static QByteArray png(QColor color) {
    QImage image(640,480,QImage::Format_RGB32);image.fill(color);
    QByteArray bytes;QBuffer buffer(&bytes);buffer.open(QIODevice::WriteOnly);check(image.save(&buffer,"PNG"),"PNG encoding");return bytes;
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    try {
        QTemporaryDir dir;check(dir.isValid(),"temporary directory");
        // Start with the original collection schema to exercise the v0.1 migration.
        {auto old=QSqlDatabase::addDatabase("QSQLITE","legacy");old.setDatabaseName(dir.filePath("catalogue.sqlite"));check(old.open(),"legacy open");
         QSqlQuery q(old);check(q.exec("CREATE TABLE collections(id INTEGER PRIMARY KEY,name TEXT UNIQUE NOT NULL,keywords TEXT NOT NULL,provider TEXT NOT NULL,target INTEGER NOT NULL,independent INTEGER NOT NULL)"),"legacy schema");
         check(q.exec("INSERT INTO collections VALUES(1,'Original','dark','Wallhaven',10,0)"),"legacy data");}
        QSqlDatabase::removeDatabase("legacy");
        Database db(dir.path());auto old=db.collections();check(old.size()==1&&old.first().rejected.isEmpty(),"migration preserved collection");
        auto c=old.first();c.rejected="watermark";c.provider="Wallhaven,Openverse";db.updateCollection(c);check(db.collections().first().rejected=="watermark","exclusion persisted");
        db.addCollection("Second","nature","Local only",10,false);int second=db.collections().last().id;
        QByteArray red=png(Qt::red);Candidate first{"https://example.org/red.png",{},"red",{},{},{},{}};
        check(db.store(c.id,first,red),"store image");check(db.linkKnownUrl(second,first.url),"link second collection");check(db.count()==1&&db.count(second)==1,"dedup associations");
        auto entry=db.library().first();db.removeImage(entry.id,true);check(db.count()==0&&db.count(second)==0,"remove from all collections");check(!QFile::exists(entry.path)&&db.blockedUrl(first.url),"remove stored file and block URL");
        check(!db.store(c.id,first,red),"blocked URL");first.url="https://example.org/another.png";check(!db.store(c.id,first,red),"blocked hash");
        for(int i=0;i<4;++i){Candidate candidate{QString("https://example.org/%1.png").arg(i),{},"test",{},{},{},{}};check(db.store(c.id,candidate,png(QColor(20*i,50,150))),"store test image");}
        Collage collage;auto paths=db.paths(c.id);collage.generate(paths,QSize(800,600),2,8);auto before=collage.tiles();check(collage.cycle(0,paths),"cycle unused image");
        check(collage.tiles()[0].path!=before[0].path&&collage.tiles()[0].rect==before[0].rect&&collage.tiles()[1].path==before[1].path&&collage.tiles()[1].anchor==before[1].anchor,"cycle preserves other tiles");
        auto left=Collage::cropRect(QSize(1000,500),QSize(500,500),QPointF(0,0.5));auto right=Collage::cropRect(QSize(1000,500),QSize(500,500),QPointF(1,0.5));
        check(left.x()==0&&right.x()==500&&right.width()==500,"crop travel");
        collage.pan(0,QPointF(10000,-10000));auto anchor=collage.tiles()[0].anchor;check(anchor.x()>=0&&anchor.x()<=1&&anchor.y()>=0&&anchor.y()<=1,"pan clamp");collage.reset(0);check(collage.tiles()[0].anchor==QPointF(.5,.5),"reset crop");check(collage.render().size()==QSize(800,600),"render output");
        auto wh=ImageProvider::create("Wallhaven");auto query=QUrlQuery(wh->searchUrl("anime,dark",1,"watermark")).queryItemValue("q",QUrl::FullyDecoded);check(query.contains("+anime")&&query.contains("-watermark"),"Wallhaven negative keyword");
        std::cout<<"All Mosaic smoke checks passed.\n";return 0;
    }catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 1;}
}
