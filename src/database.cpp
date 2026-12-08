#include "database.h"
#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QCryptographicHash>
#include <QImageReader>
#include <QBuffer>
#include <QUuid>
#include <stdexcept>

static void fail(const QString &s) { throw std::runtime_error(s.toStdString()); }
static void run(QSqlQuery &q) { if (!q.exec()) fail(q.lastError().text()); }
static void sql(QSqlDatabase &db, const QString &s) { QSqlQuery q(db); if (!q.exec(s)) fail(q.lastError().text()); }
QString Database::defaultRoot() { return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation); }
Database::Database(const QString &directory): connection(QUuid::createUuid().toString()), root(directory) {
    if (!QDir().mkpath(root + "/images") || !QDir().mkpath(root + "/wallpapers")) fail("Cannot create data directory");
    db = QSqlDatabase::addDatabase("QSQLITE", connection);
    try {
        db.setDatabaseName(root + "/catalogue.sqlite"); db.setConnectOptions("QSQLITE_BUSY_TIMEOUT=5000");
        if (!db.open()) fail(db.lastError().text());
        sql(db,"PRAGMA foreign_keys=ON"); sql(db,"PRAGMA journal_mode=WAL");
        sql(db,"CREATE TABLE IF NOT EXISTS collections(id INTEGER PRIMARY KEY, name TEXT UNIQUE NOT NULL, keywords TEXT NOT NULL, provider TEXT NOT NULL, target INTEGER NOT NULL, independent INTEGER NOT NULL)");
        // Migrate v0.1 catalogues in place.
        { QSqlQuery q(db); if(!q.exec("PRAGMA table_info(collections)")) fail(q.lastError().text()); bool exists=false; while(q.next()) if(q.value(1).toString()=="rejected") exists=true; q.finish(); if(!exists) sql(db,"ALTER TABLE collections ADD COLUMN rejected TEXT NOT NULL DEFAULT ''"); }
        sql(db,"CREATE TABLE IF NOT EXISTS blocked_hashes(sha256 TEXT PRIMARY KEY)");
        sql(db,"CREATE TABLE IF NOT EXISTS blocked_urls(url TEXT PRIMARY KEY)");
        sql(db,"CREATE TABLE IF NOT EXISTS images(id INTEGER PRIMARY KEY, sha256 TEXT UNIQUE NOT NULL, path TEXT NOT NULL, width INTEGER NOT NULL, height INTEGER NOT NULL)");
        sql(db,"CREATE TABLE IF NOT EXISTS sources(url TEXT PRIMARY KEY, image_id INTEGER NOT NULL REFERENCES images(id), page TEXT, title TEXT, creator TEXT, license TEXT, license_url TEXT)");
        sql(db,"CREATE TABLE IF NOT EXISTS collection_images(collection_id INTEGER REFERENCES collections(id), image_id INTEGER REFERENCES images(id), PRIMARY KEY(collection_id,image_id))");
    } catch (...) { db.close(); db = QSqlDatabase(); QSqlDatabase::removeDatabase(connection); throw; }
}
Database::~Database() { db.close(); db = QSqlDatabase(); QSqlDatabase::removeDatabase(connection); }
QList<Collection> Database::collections() {
    QSqlQuery q(db); if (!q.exec("SELECT id,name,keywords,provider,target,independent,rejected FROM collections ORDER BY name")) fail(q.lastError().text());
    QList<Collection> result; while(q.next()) result.append(Collection{q.value(0).toInt(),q.value(1).toString(),q.value(2).toString(),q.value(3).toString(),q.value(4).toInt(),q.value(5).toBool(),q.value(6).toString()}); return result;
}
void Database::addCollection(const QString &name,const QString &keywords,const QString &provider,int target,bool independent,const QString &rejected) {
    QSqlQuery q(db); q.prepare("INSERT INTO collections(name,keywords,provider,target,independent,rejected) VALUES(?,?,?,?,?,?)");
    q.addBindValue(name); q.addBindValue(keywords); q.addBindValue(provider); q.addBindValue(target); q.addBindValue(independent ? 1 : 0); q.addBindValue(rejected); run(q);
}
int Database::count(int id) {
    QSqlQuery q(db); if(id < 0) q.prepare("SELECT COUNT(*) FROM images"); else {q.prepare("SELECT COUNT(*) FROM collection_images WHERE collection_id=?"); q.addBindValue(id);} run(q); q.next(); return q.value(0).toInt();
}
QStringList Database::paths(int id) {
    QSqlQuery q(db); if(id < 0) q.prepare("SELECT path FROM images ORDER BY RANDOM()"); else {q.prepare("SELECT path FROM images JOIN collection_images ON images.id=image_id WHERE collection_id=? ORDER BY RANDOM()"); q.addBindValue(id);} run(q);
    QStringList out; while(q.next()) { QString p = root + "/" + q.value(0).toString(); if(QFile::exists(p)) out << p; } return out;
}
bool Database::linkKnownUrl(int id,const QString &url) {
    if(blockedUrl(url)) return false;
    QSqlQuery q(db); q.prepare("SELECT image_id FROM sources WHERE url=?"); q.addBindValue(url); run(q); if(!q.next()) return false;
    const int imageId=q.value(0).toInt(); q.finish(); q.prepare("INSERT OR IGNORE INTO collection_images VALUES(?,?)"); q.addBindValue(id); q.addBindValue(imageId); run(q); return true;
}
bool Database::store(int id,const Candidate &c,const QByteArray &bytes) {
    // Decode only ordinary raster formats and reject oversized or invalid inputs.
    if(bytes.isEmpty() || bytes.size()>20*1024*1024) return false;
    QBuffer buffer; buffer.setData(bytes); buffer.open(QIODevice::ReadOnly); QImageReader reader(&buffer); reader.setDecideFormatFromContent(true);
    const QByteArray fmt=reader.format().toLower();
    if(fmt!="jpeg" && fmt!="jpg" && fmt!="png" && fmt!="webp") return false;
    const QSize size=reader.size(); if(!size.isValid() || size.width()<320 || size.height()<240 || qint64(size.width())*size.height()>40000000) return false;
    if(reader.read().isNull()) return false;
    const QString hash=QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());
    { QSqlQuery q(db); q.prepare("SELECT 1 FROM blocked_hashes WHERE sha256=?"); q.addBindValue(hash); run(q); if(q.next() || blockedUrl(c.url)) return false; }
    const QString path="images/"+hash+"."+QString::fromLatin1(fmt=="jpeg" ? QByteArray("jpg") : fmt);
    if(!QFile::exists(root+"/"+path)) { QSaveFile file(root+"/"+path); if(!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() || !file.commit()) fail("Could not write image"); }
    if(!db.transaction()) fail(db.lastError().text());
    try {
        QSqlQuery q(db); q.prepare("INSERT OR IGNORE INTO images(sha256,path,width,height) VALUES(?,?,?,?)"); q.addBindValue(hash); q.addBindValue(path); q.addBindValue(size.width()); q.addBindValue(size.height()); run(q);
        q.prepare("SELECT id FROM images WHERE sha256=?"); q.addBindValue(hash); run(q); q.next(); int imageId=q.value(0).toInt(); q.finish();
        q.prepare("INSERT OR IGNORE INTO sources VALUES(?,?,?,?,?,?,?)"); q.addBindValue(c.url); q.addBindValue(imageId); q.addBindValue(c.page); q.addBindValue(c.title); q.addBindValue(c.creator); q.addBindValue(c.license); q.addBindValue(c.licenseUrl); run(q);
        q.prepare("INSERT OR IGNORE INTO collection_images VALUES(?,?)"); q.addBindValue(id); q.addBindValue(imageId); run(q); bool added=q.numRowsAffected()>0; q.finish();
        if(!db.commit()) fail(db.lastError().text()); return added;
    } catch (...) { db.rollback(); throw; }
}

void Database::updateCollection(const Collection &c) {
    QSqlQuery q(db); q.prepare("UPDATE collections SET name=?,keywords=?,provider=?,target=?,independent=?,rejected=? WHERE id=?");
    q.addBindValue(c.name); q.addBindValue(c.keywords); q.addBindValue(c.provider); q.addBindValue(c.target); q.addBindValue(c.independent?1:0); q.addBindValue(c.rejected); q.addBindValue(c.id); run(q);
}
QList<LibraryImage> Database::library(int id) {
    QSqlQuery q(db); QString query="SELECT images.id,path,width,height,COALESCE((SELECT title FROM sources WHERE image_id=images.id ORDER BY url LIMIT 1),'') FROM images";
    if(id>=0) query+=" JOIN collection_images ON images.id=image_id WHERE collection_id=?";
    q.prepare(query+" ORDER BY images.id DESC"); if(id>=0) q.addBindValue(id); run(q);
    QList<LibraryImage> out; while(q.next()) out.append({q.value(0).toInt(),root+"/"+q.value(1).toString(),q.value(4).toString(),q.value(2).toInt(),q.value(3).toInt()}); return out;
}
bool Database::blockedUrl(const QString &url) {
    QSqlQuery q(db); q.prepare("SELECT 1 FROM blocked_urls WHERE url=?"); q.addBindValue(url); run(q); return q.next();
}
void Database::removeImage(int id,bool block) {
    // Delete every association, not just the currently displayed collection.
    QString path;
    if(!db.transaction()) fail(db.lastError().text());
    try {
        QSqlQuery q(db); q.prepare("SELECT path FROM images WHERE id=?"); q.addBindValue(id); run(q);
        if(!q.next()) fail("Image no longer exists"); path=q.value(0).toString(); q.finish();
        if(block) {
            q.prepare("INSERT OR IGNORE INTO blocked_hashes SELECT sha256 FROM images WHERE id=?"); q.addBindValue(id); run(q);
            q.prepare("INSERT OR IGNORE INTO blocked_urls SELECT url FROM sources WHERE image_id=?"); q.addBindValue(id); run(q);
        }
        for(const QString &statement: {QString("DELETE FROM collection_images WHERE image_id=?"),QString("DELETE FROM sources WHERE image_id=?"),QString("DELETE FROM images WHERE id=?")}) {
            q.prepare(statement); q.addBindValue(id); run(q);
        }
        q.finish(); if(!db.commit()) fail(db.lastError().text());
    } catch(...) { db.rollback(); throw; }
    // Only remove the content-addressed file after the catalogue transaction succeeds.
    const QString absolute=root+"/"+path;
    if(QFile::exists(absolute) && !QFile::remove(absolute)) fail("Catalogue entry removed, but could not delete image file: "+absolute);
}
