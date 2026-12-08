#pragma once
#include <QtSql>
#include <QStringList>
#include <QList>

struct Collection { int id; QString name, keywords, provider; int target; bool independent; QString rejected; };
struct Candidate { QString url, page, title, creator, license, licenseUrl; QString metadata; };
struct LibraryImage { int id; QString path, title; int width,height; };

// The SQLite file owns the catalogue; image files are content-addressed by SHA-256.
// Each thread must construct its own Database instance.
class Database {
    QString connection, root;
    QSqlDatabase db;
public:
    explicit Database(const QString &directory);
    ~Database();
    Database(const Database&) = delete;
    static QString defaultRoot();
    QList<Collection> collections();
    void addCollection(const QString &name, const QString &keywords, const QString &provider, int target, bool independent, const QString &rejected = {});
    void updateCollection(const Collection &collection);
    QList<LibraryImage> library(int collectionId = -1);
    void removeImage(int imageId, bool block);
    bool blockedUrl(const QString &url);
    int count(int collectionId = -1);
    QStringList paths(int collectionId = -1);
    bool linkKnownUrl(int collectionId, const QString &url);
    // Returns true when a new collection-image association was made.
    bool store(int collectionId, const Candidate &candidate, const QByteArray &bytes);
};
