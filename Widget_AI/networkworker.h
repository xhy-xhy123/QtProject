#ifndef NETWORKWORKER_H
#define NETWORKWORKER_H

#include <QObject>
#include <QUrl>

class NetworkWorker : public QObject
{
    Q_OBJECT

public:
    explicit NetworkWorker(QObject *parent = nullptr);

public slots:
    void fetchGet(const QUrl &url);
    void postJson(const QUrl &url, const QByteArray &payload);

signals:
    void requestStarted(const QString &description);
    void requestFinished(const QString &title, const QString &body, bool ok);
};

#endif // NETWORKWORKER_H
