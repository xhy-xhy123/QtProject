#include "networkworker.h"

#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>

NetworkWorker::NetworkWorker(QObject *parent)
    : QObject(parent)
{
}

void NetworkWorker::fetchGet(const QUrl &url)
{
    emit requestStarted(QStringLiteral("GET %1").arg(url.toString()));

    QNetworkAccessManager manager;
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Qt-Network-Lab/1.0"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);

    QNetworkReply *reply = manager.get(request);
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    timer.start(12000);
    loop.exec();

    if (!timer.isActive()) {
        reply->abort();
        reply->deleteLater();
        emit requestFinished(QStringLiteral("网络请求超时"),
                             QStringLiteral("请求超过 12 秒未响应。"), false);
        return;
    }

    timer.stop();
    const QByteArray data = reply->readAll();
    const bool ok = reply->error() == QNetworkReply::NoError;
    const QString title = ok ? QStringLiteral("网页数据获取成功")
                             : QStringLiteral("网页数据获取失败");
    const QString body = ok ? QString::fromUtf8(data.left(100000)) : reply->errorString();
    reply->deleteLater();
    emit requestFinished(title, body, ok);
}

void NetworkWorker::postJson(const QUrl &url, const QByteArray &payload)
{
    emit requestStarted(QStringLiteral("POST %1").arg(url.toString()));

    QNetworkAccessManager manager;
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Qt-Network-Lab/1.0"));
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);

    QNetworkReply *reply = manager.post(request, payload);
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    timer.start(12000);
    loop.exec();

    if (!timer.isActive()) {
        reply->abort();
        reply->deleteLater();
        emit requestFinished(QStringLiteral("JSON 提交超时"),
                             QStringLiteral("请求超过 12 秒未响应。"), false);
        return;
    }

    timer.stop();
    const QByteArray data = reply->readAll();
    const bool ok = reply->error() == QNetworkReply::NoError;
    const QString title = ok ? QStringLiteral("JSON 提交成功")
                             : QStringLiteral("JSON 提交失败");
    const QString body = ok ? QString::fromUtf8(data.left(100000)) : reply->errorString();
    reply->deleteLater();
    emit requestFinished(title, body, ok);
}
