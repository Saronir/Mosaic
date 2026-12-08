#pragma once
#include "database.h"
#include <QUrl>
#include <QByteArray>
#include <memory>

struct SearchPage { QList<Candidate> images; int lastPage; };
// Providers translate the same collection query into service-specific API calls.
class ImageProvider {
public:
    virtual ~ImageProvider() = default;
    virtual QUrl searchUrl(const QString &keywords, int page, const QString &rejected) const = 0;
    virtual SearchPage parse(const QByteArray &json) const = 0;
    static std::unique_ptr<ImageProvider> create(const QString &name);
};
