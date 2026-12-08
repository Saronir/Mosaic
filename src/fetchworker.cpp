#include "fetchworker.h"
#include "provider.h"
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QEventLoop>
#include <QTimer>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <stdexcept>
#include <utility>

namespace {
struct Response { QByteArray bytes; int status=0; QString error; };
// Run a short event loop on the worker thread, not on the GUI thread.
Response get(QNetworkAccessManager &manager,const QUrl &url,qsizetype limit,QThread &thread) {
    if(url.scheme()!="https" && url.scheme()!="http") return {{},0,"Unsupported URL"};
    QNetworkRequest request(url); request.setHeader(QNetworkRequest::UserAgentHeader,"Mosaic/0.1 (personal desktop wallpaper client)");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::NoLessSafeRedirectPolicy); request.setTransferTimeout(20000);
    auto *reply=manager.get(request); QEventLoop loop; QTimer cancel, deadline; Response out; bool tooLarge=false;
    auto drain=[&]{ auto data=reply->readAll(); if(data.size()>limit-out.bytes.size()) { tooLarge=true; reply->abort(); } else if(!tooLarge) out.bytes+=data; };
    QObject::connect(reply,&QIODevice::readyRead,&loop,drain); QObject::connect(reply,&QNetworkReply::finished,&loop,&QEventLoop::quit);
    QObject::connect(&cancel,&QTimer::timeout,&loop,[&]{if(thread.isInterruptionRequested()) reply->abort();});
    QObject::connect(&deadline,&QTimer::timeout,&loop,[&]{reply->abort();}); cancel.start(100); deadline.setSingleShot(true); deadline.start(30000);
    if(!reply->isFinished()) loop.exec(); if(!tooLarge) drain();
    out.status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if(tooLarge) out.error="Response exceeds size limit"; else if(reply->error()!=QNetworkReply::NoError) out.error=reply->errorString();
    delete reply; return out;
}
}
FetchWorker::FetchWorker(QString r,Collection c,QStringList files,QObject *parent):QThread(parent),root(std::move(r)),collection(std::move(c)),localFiles(std::move(files)) {}
void FetchWorker::run() {
    try {
        Database db(root); int total=db.count(collection.id), initial=total, skipped=0; QSet<QString> seen;
        auto progressNow=[&](const QString &message){emit progress(total,collection.target,message);};
        if(!localFiles.isEmpty()) {
            int processed=0; for(const auto &path:localFiles) { if(isInterruptionRequested()) break; QFile file(path);
                if(file.open(QIODevice::ReadOnly) && file.size()<=20*1024*1024) { auto url=QUrl::fromLocalFile(path).toString(); if(!db.store(collection.id,Candidate{url,url,QFileInfo(path).fileName(),{},"Local file",{}},file.readAll())) ++skipped; } else ++skipped;
                total=db.count(collection.id); emit progress(++processed,localFiles.size(),QString("Importing: %1 images in collection").arg(total)); }
        } else {
            auto provider=ImageProvider::create(collection.provider); QNetworkAccessManager manager;
            QStringList queries; if(collection.independent) {for(const auto &s:collection.keywords.split(',',Qt::SkipEmptyParts)) if(!s.trimmed().isEmpty()) queries << s.trimmed();} else queries << collection.keywords;
            QList<int> last; for(int i=0;i<queries.size();++i) last << 100;
            bool stop=false;
            // Round-robin pages so independent keywords contribute before a large query fills the target.
            for(int page=1;page<=100 && total<collection.target && !stop && !isInterruptionRequested();++page) {
                bool any=false;
                for(int k=0;k<queries.size() && total<collection.target && !stop && !isInterruptionRequested();++k) {
                    if(page>last[k]) continue; any=true; progressNow(QString("Searching %1, page %2").arg(queries[k]).arg(page));
                    auto response=get(manager,provider->searchUrl(queries[k],page),4*1024*1024,*this);
                    if(isInterruptionRequested()) break;
                    if(!response.error.isEmpty()) {emit report(QString("Search stopped (HTTP %1): %2. Retry later if rate limited.").arg(response.status).arg(response.error)); stop=true; break;}
                    auto result=provider->parse(response.bytes); last[k]=result.images.isEmpty()?page:result.lastPage;
                    for(const auto &c:result.images) {
                        if(total>=collection.target || isInterruptionRequested()) break;
                        if(c.url.isEmpty() || seen.contains(c.url)) continue; seen.insert(c.url);
                        if(!db.linkKnownUrl(collection.id,c.url)) {
                            auto image=get(manager,QUrl(c.url),20*1024*1024,*this);
                            if(isInterruptionRequested()) break;
                            if(image.status==429) {emit report("Image host rate limited the fetch; stopping rather than retrying aggressively."); stop=true; break;}
                            if(!image.error.isEmpty() || !db.store(collection.id,c,image.bytes)) ++skipped;
                            QThread::msleep(250);
                        }
                        total=db.count(collection.id); progressNow(QString("Saved %1 / %2 (%3 skipped)").arg(total).arg(collection.target).arg(skipped));
                    }
                    // At most one search request per two seconds, even if all results were cached.
                    for(int t=0;t<20 && !isInterruptionRequested() && !stop;++t) QThread::msleep(100);
                }
                if(!any) break;
            }
        }
        emit report(QString("%1: %2 new associations, %3 total, %4 skipped or already linked.").arg(isInterruptionRequested()?"Cancelled":"Finished").arg(total-initial).arg(total).arg(skipped));
    } catch(const std::exception &e) {emit report(QString("Error: ")+e.what());}
}
