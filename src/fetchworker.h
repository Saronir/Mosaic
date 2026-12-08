#pragma once
#include "database.h"
#include <QThread>
class FetchWorker final : public QThread {
    Q_OBJECT
    QString root; Collection collection; QStringList localFiles;
public:
    FetchWorker(QString root,Collection collection,QStringList localFiles={},QObject *parent=nullptr);
    void run() override;
signals:
    void progress(int current,int target,QString message);
    void report(QString message);
};
