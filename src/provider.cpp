#include "provider.h"
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QUrlQuery>
#include <stdexcept>

static QJsonObject object(const QByteArray &bytes) {
    QJsonParseError e; auto doc=QJsonDocument::fromJson(bytes,&e);
    if(e.error!=QJsonParseError::NoError || !doc.isObject()) throw std::runtime_error("Invalid API JSON");
    return doc.object();
}
class Wallhaven final : public ImageProvider {
public:
    QUrl searchUrl(const QString &keywords,int page,const QString &rejected) const override {
        QStringList tags; for(const auto &s:keywords.split(',',Qt::SkipEmptyParts)) if(!s.trimmed().isEmpty()) tags << ("+"+s.trimmed());
        for(const auto &s:rejected.split(',',Qt::SkipEmptyParts)) if(!s.trimmed().isEmpty()) tags << ("-"+s.trimmed());
        // Percent-encode literal plus signs as well as spaces for form-style APIs.
        QUrl url("https://wallhaven.cc/api/v1/search");
        QByteArray query="q="+QUrl::toPercentEncoding(tags.join(' '))+"&categories=111&purity=100&sorting=relevance&page="+QByteArray::number(page);
        url.setQuery(QString::fromLatin1(query),QUrl::StrictMode); return url;
    }
    SearchPage parse(const QByteArray &bytes) const override {
        auto obj=object(bytes); if(!obj.value("data").isArray()) throw std::runtime_error("Wallhaven response has no data array");
        SearchPage result{{},obj.value("meta").toObject().value("last_page").toInt(1)};
        for(auto v:obj.value("data").toArray()) { auto i=v.toObject(); if(i.value("purity").toString()!="sfw") continue;
            result.images.append(Candidate{i.value("path").toString(),i.value("url").toString(),i.value("id").toString(),{},"Unknown - check original rights",{}}); }
        return result;
    }
};
class Openverse final : public ImageProvider {
public:
    QUrl searchUrl(const QString &keywords,int page,const QString &rejected) const override {
        Q_UNUSED(rejected); // Openverse has no documented negative keyword filter.
        QStringList terms; for(const auto &s:keywords.split(',',Qt::SkipEmptyParts)) if(!s.trimmed().isEmpty()) terms << s.trimmed();
        QUrl url("https://api.openverse.org/v1/images/"); QUrlQuery q; q.addQueryItem("q",terms.join(" AND ")); q.addQueryItem("page",QString::number(page)); q.addQueryItem("page_size","20"); q.addQueryItem("mature","false"); url.setQuery(q); return url;
    }
    SearchPage parse(const QByteArray &bytes) const override {
        auto obj=object(bytes); if(!obj.value("results").isArray()) throw std::runtime_error("Openverse response has no results array");
        SearchPage result{{},obj.value("page_count").toInt(1)};
        for(auto v:obj.value("results").toArray()) { auto i=v.toObject(); if(i.value("mature").toBool()) continue;
            QStringList tags; for(const auto &tag:i.value("tags").toArray()) tags << tag.toObject().value("name").toString();
            result.images.append(Candidate{i.value("url").toString(),i.value("foreign_landing_url").toString(),i.value("title").toString(),i.value("creator").toString(),i.value("license").toString(),i.value("license_url").toString(),tags.join(' ')}); }
        return result;
    }
};
std::unique_ptr<ImageProvider> ImageProvider::create(const QString &name) {
    if(name=="Wallhaven") return std::make_unique<Wallhaven>();
    if(name=="Openverse") return std::make_unique<Openverse>();
    throw std::runtime_error("No internet provider selected");
}
