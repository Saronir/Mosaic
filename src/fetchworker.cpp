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
#include <vector>
#include <QRegularExpression>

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
            QNetworkAccessManager manager;
            QStringList queries; if(collection.independent) {for(const auto &s:collection.keywords.split(',',Qt::SkipEmptyParts)) if(!s.trimmed().isEmpty()) queries << s.trimmed();} else queries << collection.keywords;
            struct Job { QString name, query; std::unique_ptr<ImageProvider> provider; int last=100; };
            std::vector<Job> jobs;
            for(const auto &name:collection.provider.split(',',Qt::SkipEmptyParts))
                for(const auto &query:queries) jobs.push_back({name.trimmed(),query,ImageProvider::create(name.trimmed()),100});
            QSet<QString> disabled;
            auto reject=[&](const Candidate &c) {
                const QString metadata=c.title+" "+c.metadata+" "+c.creator;
                for(const auto &raw:collection.rejected.split(',',Qt::SkipEmptyParts)) {
                    QString term=raw.trimmed(); if(term.isEmpty()) continue;
                    QRegularExpression pattern("(?<![\\p{L}\\p{N}])"+QRegularExpression::escape(term)+"(?![\\p{L}\\p{N}])",QRegularExpression::CaseInsensitiveOption);
                    if(pattern.match(metadata).hasMatch()) return true;
                }
                return false;
            };
            // Round-robin both providers and keyword groups, with a shared target.
            for(int page=1;page<=100 && total<collection.target && !isInterruptionRequested();++page) {
                bool any=false;
                for(auto &job:jobs) {
                    if(total>=collection.target || isInterruptionRequested()) break;
                    if(page>job.last || disabled.contains(job.name)) continue; any=true;
                    progressNow(QString("%1: %2, page %3").arg(job.name,job.query).arg(page));
                    auto response=get(manager,job.provider->searchUrl(job.query,page,collection.rejected),4*1024*1024,*this);
                    if(isInterruptionRequested()) break;
                    if(!response.error.isEmpty()) {emit report(QString("%1 stopped (HTTP %2): %3").arg(job.name).arg(response.status).arg(response.error)); disabled.insert(job.name); continue;}
                    SearchPage result;
                    try {result=job.provider->parse(response.bytes);} catch(const std::exception &e) {emit report(job.name+": "+e.what()); disabled.insert(job.name); continue;}
                    job.last=result.images.isEmpty()?page:result.lastPage;
                    for(const auto &c:result.images) {
                        if(total>=collection.target || isInterruptionRequested()) break;
                        if(c.url.isEmpty() || reject(c) || db.blockedUrl(c.url)) {++skipped; continue;}
                        if(seen.contains(c.url)) continue; seen.insert(c.url);
                        if(!db.linkKnownUrl(collection.id,c.url)) {
                            auto image=get(manager,QUrl(c.url),20*1024*1024,*this);
                            if(isInterruptionRequested()) break;
                            if(image.status==429) {emit report(job.name+": image host rate limited; stopping this provider."); disabled.insert(job.name); break;}
                            if(!image.error.isEmpty() || !db.store(collection.id,c,image.bytes)) ++skipped;
                            QThread::msleep(250);
                        }
                        total=db.count(collection.id); progressNow(QString("%1: saved %2 / %3 (%4 skipped)").arg(job.name).arg(total).arg(collection.target).arg(skipped));
                    }
                    for(int t=0;t<20 && !isInterruptionRequested();++t) QThread::msleep(100);
                }
                if(!any) break;
            }
        }
        emit report(QString("%1: %2 new associations, %3 total, %4 skipped or already linked.").arg(isInterruptionRequested()?"Cancelled":"Finished").arg(total-initial).arg(total).arg(skipped));
    } catch(const std::exception &e) {emit report(QString("Error: ")+e.what());}
}
