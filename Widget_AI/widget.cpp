#include "widget.h"
#include "ui_widget.h"
#include "networkworker.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QGridLayout>
#include <QGroupBox>
#include <QHostAddress>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QSysInfo>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextEdit>
#include <QUrl>
#include <QVBoxLayout>
#include <utility>

Widget::Widget(QWidget *parent)
    : QWidget(parent), ui(new Ui::Widget), networkWorker(new NetworkWorker)
{
    ui->setupUi(this);
    buildUi();
    applyStyle();

    networkWorker->moveToThread(&networkThread);
    connect(&networkThread, &QThread::finished, networkWorker, &QObject::deleteLater);
    connect(networkWorker, &NetworkWorker::requestStarted, this,
            [this](const QString &description) {
                appendLog(QStringLiteral("网络任务开始：%1").arg(description));
                setBusy(true);
            });
    connect(networkWorker, &NetworkWorker::requestFinished, this, &Widget::showNetworkResult);
    networkThread.start();

    connect(&previewManager, &QNetworkAccessManager::finished, this, &Widget::previewWebsiteReply);
    connect(getButton, &QPushButton::clicked, this, &Widget::requestWebData);
    connect(openWebsiteButton, &QPushButton::clicked, this, &Widget::openWebsite);
    connect(postButton, &QPushButton::clicked, this, &Widget::postJsonData);
    connect(pingButton, &QPushButton::clicked, this, &Widget::runPingProcess);
    connect(startServerButton, &QPushButton::clicked, this, &Widget::startTcpServer);
    connect(stopServerButton, &QPushButton::clicked, this, &Widget::stopTcpServer);
    connect(sendMessageButton, &QPushButton::clicked, this, &Widget::sendTcpMessage);
    connect(&tcpServer, &QTcpServer::newConnection, this, &Widget::handleNewConnection);
    connect(&process, &QProcess::readyReadStandardOutput, this, &Widget::appendProcessOutput);
    connect(&process, &QProcess::readyReadStandardError, this, &Widget::appendProcessOutput);
    connect(&process, &QProcess::finished, this, &Widget::handleProcessFinished);

    appendLog(QStringLiteral("程序启动：%1，Qt %2")
                  .arg(QSysInfo::prettyProductName(), QString::fromLatin1(qVersion())));
}

Widget::~Widget()
{
    stopTcpServer();
    if (process.state() != QProcess::NotRunning) {
        process.kill();
        process.waitForFinished(1000);
    }
    networkThread.quit();
    networkThread.wait(3000);
    delete ui;
}

void Widget::buildUi()
{
    setWindowTitle(QStringLiteral("Qt 网络通信实验室"));
    resize(1180, 760);
    setMinimumSize(860, 600);

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(20, 16, 20, 20);
    rootLayout->setSpacing(12);

    auto *headerLayout = new QGridLayout;
    auto *titleLabel = new QLabel(QStringLiteral("Qt 网络通信实验室"), this);
    titleLabel->setObjectName(QStringLiteral("TitleLabel"));
    statusLabel = new QLabel(QStringLiteral("就绪"), this);
    statusLabel->setObjectName(QStringLiteral("StatusLabel"));
    statusLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    headerLayout->addWidget(titleLabel, 0, 0);
    headerLayout->addWidget(statusLabel, 0, 1);
    headerLayout->setColumnStretch(0, 1);
    rootLayout->addLayout(headerLayout);

    auto *tabs = new QTabWidget(this);
    tabs->setDocumentMode(true);
    rootLayout->addWidget(tabs, 1);

    // Web controls and output are separated by a user-resizable splitter.
    auto *webPage = new QWidget(tabs);
    auto *webPageLayout = new QVBoxLayout(webPage);
    webPageLayout->setContentsMargins(0, 12, 0, 0);
    auto *webSplitter = new QSplitter(Qt::Horizontal, webPage);
    webSplitter->setChildrenCollapsible(false);
    webSplitter->setHandleWidth(8);
    webPageLayout->addWidget(webSplitter);

    auto *controlsPane = new QWidget(webSplitter);
    controlsPane->setMinimumWidth(300);
    controlsPane->setMaximumWidth(460);
    auto *controlsLayout = new QVBoxLayout(controlsPane);
    controlsLayout->setContentsMargins(0, 0, 6, 0);
    controlsLayout->setSpacing(10);

    auto *browserGroup = new QGroupBox(QStringLiteral("网页预览"), controlsPane);
    auto *browserLayout = new QVBoxLayout(browserGroup);
    browserLayout->addWidget(new QLabel(QStringLiteral("网址"), browserGroup));
    websiteEdit = new QLineEdit(QStringLiteral("https://www.qt.io"), browserGroup);
    websiteEdit->setClearButtonEnabled(true);
    browserLayout->addWidget(websiteEdit);
    openWebsiteButton = new QPushButton(QStringLiteral("加载预览并用浏览器打开"), browserGroup);
    browserLayout->addWidget(openWebsiteButton);
    auto *previewHint = new QLabel(
        QStringLiteral("内置预览适合静态 HTML；复杂网页将在系统浏览器中完整显示。"), browserGroup);
    previewHint->setObjectName(QStringLiteral("HintLabel"));
    previewHint->setWordWrap(true);
    browserLayout->addWidget(previewHint);
    controlsLayout->addWidget(browserGroup);

    auto *getGroup = new QGroupBox(QStringLiteral("GET 请求"), controlsPane);
    auto *getLayout = new QVBoxLayout(getGroup);
    urlEdit = new QLineEdit(QStringLiteral("https://api.github.com/zen"), getGroup);
    urlEdit->setClearButtonEnabled(true);
    getButton = new QPushButton(QStringLiteral("发送 GET"), getGroup);
    getLayout->addWidget(urlEdit);
    getLayout->addWidget(getButton);
    controlsLayout->addWidget(getGroup);

    auto *postGroup = new QGroupBox(QStringLiteral("POST JSON"), controlsPane);
    auto *postLayout = new QVBoxLayout(postGroup);
    postUrlEdit = new QLineEdit(QStringLiteral("https://httpbin.org/post"), postGroup);
    postUrlEdit->setClearButtonEnabled(true);
    jsonEdit = new QTextEdit(postGroup);
    jsonEdit->setPlaceholderText(QStringLiteral("输入要提交的 JSON 对象"));
    jsonEdit->setText(QStringLiteral("{\n  \"app\": \"Qt Network Lab\",\n  \"message\": \"Hello Web\"\n}"));
    jsonEdit->setMinimumHeight(90);
    postButton = new QPushButton(QStringLiteral("发送 POST"), postGroup);
    postLayout->addWidget(postUrlEdit);
    postLayout->addWidget(jsonEdit, 1);
    postLayout->addWidget(postButton);
    controlsLayout->addWidget(postGroup, 1);

    auto *outputTabs = new QTabWidget(webSplitter);
    outputTabs->setObjectName(QStringLiteral("OutputTabs"));
    webPreviewView = new QTextBrowser(outputTabs);
    webPreviewView->setOpenExternalLinks(true);
    webPreviewView->setPlaceholderText(QStringLiteral("输入网址后加载网页预览"));
    webPreviewView->setHtml(QStringLiteral(
        "<html><body style=\"font-family:'Microsoft YaHei','Segoe UI';color:#64748b;padding:32px;\">"
        "<h2 style=\"color:#2563eb;\">网页预览</h2>"
        "<p>在左侧输入网址，然后点击加载按钮。</p>"
        "<p>这里显示静态 HTML 结构，完整交互页面会同时在系统浏览器中打开。</p>"
        "</body></html>"));
    outputTabs->addTab(webPreviewView, QStringLiteral("网页预览"));
    webResultEdit = new QTextEdit(outputTabs);
    webResultEdit->setReadOnly(true);
    webResultEdit->setPlaceholderText(QStringLiteral("GET / POST 的返回数据会显示在这里"));
    outputTabs->addTab(webResultEdit, QStringLiteral("接口响应"));

    webSplitter->addWidget(controlsPane);
    webSplitter->addWidget(outputTabs);
    webSplitter->setStretchFactor(0, 0);
    webSplitter->setStretchFactor(1, 1);
    webSplitter->setSizes({350, 790});
    tabs->addTab(webPage, QStringLiteral("网页与 HTTP"));

    auto *processPage = new QWidget(tabs);
    auto *processPageLayout = new QVBoxLayout(processPage);
    processPageLayout->setContentsMargins(0, 12, 0, 0);
    auto *processGroup = new QGroupBox(QStringLiteral("跨平台 Ping 子进程"), processPage);
    auto *processLayout = new QVBoxLayout(processGroup);
    auto *processForm = new QGridLayout;
    hostEdit = new QLineEdit(QStringLiteral("www.qt.io"), processGroup);
    hostEdit->setClearButtonEnabled(true);
    pingButton = new QPushButton(QStringLiteral("开始 Ping"), processGroup);
    processForm->addWidget(new QLabel(QStringLiteral("目标主机"), processGroup), 0, 0);
    processForm->addWidget(hostEdit, 0, 1);
    processForm->addWidget(pingButton, 0, 2);
    processForm->setColumnStretch(1, 1);
    processLayout->addLayout(processForm);
    processOutputEdit = new QTextEdit(processGroup);
    processOutputEdit->setReadOnly(true);
    processOutputEdit->setPlaceholderText(QStringLiteral("子进程输出会显示在这里"));
    processLayout->addWidget(processOutputEdit, 1);
    processPageLayout->addWidget(processGroup);
    tabs->addTab(processPage, QStringLiteral("Ping 工具"));

    auto *tcpPage = new QWidget(tabs);
    auto *tcpPageLayout = new QVBoxLayout(tcpPage);
    tcpPageLayout->setContentsMargins(0, 12, 0, 0);
    auto *tcpGroup = new QGroupBox(QStringLiteral("本机 TCP 通信"), tcpPage);
    auto *tcpLayout = new QVBoxLayout(tcpGroup);
    auto *serverLayout = new QGridLayout;
    portSpin = new QSpinBox(tcpGroup);
    portSpin->setRange(1024, 65535);
    portSpin->setValue(45454);
    startServerButton = new QPushButton(QStringLiteral("启动服务"), tcpGroup);
    stopServerButton = new QPushButton(QStringLiteral("停止"), tcpGroup);
    stopServerButton->setEnabled(false);
    serverLayout->addWidget(new QLabel(QStringLiteral("端口"), tcpGroup), 0, 0);
    serverLayout->addWidget(portSpin, 0, 1);
    serverLayout->addWidget(startServerButton, 0, 2);
    serverLayout->addWidget(stopServerButton, 0, 3);
    serverLayout->setColumnStretch(1, 1);
    tcpLayout->addLayout(serverLayout);

    auto *messageLayout = new QGridLayout;
    messageEdit = new QLineEdit(QStringLiteral("Hello TCP"), tcpGroup);
    messageEdit->setClearButtonEnabled(true);
    sendMessageButton = new QPushButton(QStringLiteral("连接并发送"), tcpGroup);
    messageLayout->addWidget(new QLabel(QStringLiteral("消息"), tcpGroup), 0, 0);
    messageLayout->addWidget(messageEdit, 0, 1);
    messageLayout->addWidget(sendMessageButton, 0, 2);
    messageLayout->setColumnStretch(1, 1);
    tcpLayout->addLayout(messageLayout);
    tcpLogEdit = new QTextEdit(tcpGroup);
    tcpLogEdit->setReadOnly(true);
    tcpLogEdit->setPlaceholderText(QStringLiteral("TCP 连接、接收和回显记录"));
    tcpLayout->addWidget(tcpLogEdit, 1);
    tcpPageLayout->addWidget(tcpGroup);
    tabs->addTab(tcpPage, QStringLiteral("TCP 调试"));

    auto *eventPage = new QWidget(tabs);
    auto *eventPageLayout = new QVBoxLayout(eventPage);
    eventPageLayout->setContentsMargins(0, 12, 0, 0);
    auto *eventGroup = new QGroupBox(QStringLiteral("运行日志"), eventPage);
    auto *eventLayout = new QVBoxLayout(eventGroup);
    eventLogEdit = new QTextEdit(eventGroup);
    eventLogEdit->setReadOnly(true);
    eventLayout->addWidget(eventLogEdit);
    eventPageLayout->addWidget(eventGroup);
    tabs->addTab(eventPage, QStringLiteral("运行日志"));
}

void Widget::applyStyle()
{
    setStyleSheet(QStringLiteral(R"(
        QWidget {
            background: #f3f6fb;
            color: #172033;
            font-family: "Microsoft YaHei", "Segoe UI", Arial;
            font-size: 14px;
        }
        #TitleLabel { color: #10213d; font-size: 24px; font-weight: 700; }
        #StatusLabel { color: #2563eb; font-weight: 600; }
        #HintLabel { color: #64748b; font-size: 12px; }
        QTabWidget::pane {
            background: #ffffff;
            border: 1px solid #dbe3ef;
            border-radius: 10px;
            top: -1px;
        }
        QTabBar::tab {
            background: transparent;
            color: #64748b;
            padding: 10px 20px;
            margin-right: 4px;
            font-weight: 600;
        }
        QTabBar::tab:selected {
            background: #ffffff;
            color: #2563eb;
            border: 1px solid #dbe3ef;
            border-bottom-color: #ffffff;
            border-top-left-radius: 8px;
            border-top-right-radius: 8px;
        }
        #OutputTabs::pane { border-radius: 8px; }
        QGroupBox {
            background: #ffffff;
            border: 1px solid #dbe3ef;
            border-radius: 8px;
            margin-top: 10px;
            padding: 12px;
            font-weight: 700;
        }
        QGroupBox::title {
            subcontrol-origin: margin;
            left: 12px;
            padding: 0 6px;
            color: #334155;
        }
        QLineEdit, QTextEdit, QSpinBox, QTextBrowser {
            background: #ffffff;
            border: 1px solid #cbd5e1;
            border-radius: 6px;
            padding: 7px;
            selection-background-color: #60a5fa;
        }
        QLineEdit:focus, QTextEdit:focus, QSpinBox:focus, QTextBrowser:focus {
            border-color: #2563eb;
        }
        QPushButton {
            background: #2563eb;
            color: white;
            border: none;
            border-radius: 6px;
            padding: 8px 14px;
            font-weight: 600;
            min-width: 88px;
        }
        QPushButton:hover { background: #1d4ed8; }
        QPushButton:pressed { background: #1e40af; }
        QPushButton:disabled { background: #94a3b8; }
        QSplitter::handle { background: transparent; }
        QSplitter::handle:hover { background: #dbeafe; border-radius: 4px; }
    )"));
}

void Widget::openWebsite()
{
    const QUrl url = QUrl::fromUserInput(websiteEdit->text().trimmed());
    if (!url.isValid() || url.scheme().isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("网址错误"),
                             QStringLiteral("请输入有效网址，例如 https://www.qt.io"));
        return;
    }

    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setRawHeader("User-Agent", "Mozilla/5.0 QtNetworkLab/1.0");
    webPreviewView->document()->setBaseUrl(url);
    webPreviewView->setHtml(
        QStringLiteral("<div style='padding:24px;color:#64748b;'>正在加载 <b>%1</b>…</div>")
            .arg(url.toString().toHtmlEscaped()));
    previewManager.get(request);

    if (!QDesktopServices::openUrl(url))
        appendLog(QStringLiteral("系统浏览器未能打开：%1").arg(url.toString()));
    appendLog(QStringLiteral("开始加载网页预览：%1").arg(url.toString()));
}

void Widget::previewWebsiteReply(QNetworkReply *reply)
{
    const QUrl url = reply->url();
    const QByteArray data = reply->readAll();
    if (reply->error() == QNetworkReply::NoError) {
        const QByteArray type =
            reply->header(QNetworkRequest::ContentTypeHeader).toByteArray().toLower();
        webPreviewView->document()->setBaseUrl(url);
        if (type.contains("html") || data.trimmed().startsWith("<!DOCTYPE") ||
            data.trimmed().startsWith("<html")) {
            webPreviewView->setHtml(QString::fromUtf8(data));
        } else {
            webPreviewView->setPlainText(QString::fromUtf8(data.left(100000)));
        }
        statusLabel->setText(QStringLiteral("网页预览已加载"));
        appendLog(QStringLiteral("网页预览加载成功：%1").arg(url.toString()));
    } else {
        webPreviewView->setHtml(
            QStringLiteral("<div style='padding:24px;color:#b91c1c;'><h3>预览加载失败</h3>"
                           "<p>%1</p><p>完整网页仍可在系统浏览器中查看。</p></div>")
                .arg(reply->errorString().toHtmlEscaped()));
        statusLabel->setText(QStringLiteral("网页预览失败"));
        appendLog(QStringLiteral("网页预览失败：%1 - %2")
                      .arg(url.toString(), reply->errorString()));
    }
    reply->deleteLater();
}

void Widget::requestWebData()
{
    const QUrl url = QUrl::fromUserInput(urlEdit->text().trimmed());
    if (!url.isValid() || url.scheme().isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("地址错误"),
                             QStringLiteral("请输入完整 URL，例如 https://api.github.com/zen"));
        return;
    }
    QMetaObject::invokeMethod(networkWorker, "fetchGet", Qt::QueuedConnection, Q_ARG(QUrl, url));
}

void Widget::postJsonData()
{
    const QUrl url = QUrl::fromUserInput(postUrlEdit->text().trimmed());
    if (!url.isValid() || url.scheme().isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("地址错误"),
                             QStringLiteral("请输入完整 URL，例如 https://httpbin.org/post"));
        return;
    }
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(jsonEdit->toPlainText().toUtf8(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject()) {
        QMessageBox::warning(this, QStringLiteral("JSON 错误"),
                             QStringLiteral("请输入合法的 JSON 对象。"));
        return;
    }
    QMetaObject::invokeMethod(networkWorker, "postJson", Qt::QueuedConnection,
                              Q_ARG(QUrl, url),
                              Q_ARG(QByteArray, document.toJson(QJsonDocument::Compact)));
}

void Widget::runPingProcess()
{
    if (process.state() != QProcess::NotRunning) {
        QMessageBox::information(this, QStringLiteral("进程运行中"),
                                 QStringLiteral("当前 Ping 进程尚未结束。"));
        return;
    }
    const QString host = hostEdit->text().trimmed();
    if (host.isEmpty()) {
        QMessageBox::warning(this, QStringLiteral("目标为空"),
                             QStringLiteral("请输入主机名或 IP 地址。"));
        return;
    }
    processOutputEdit->clear();
    const QString program = pingProgram();
    const QStringList arguments = pingArguments(host);
    appendLog(QStringLiteral("启动子进程：%1 %2").arg(program, arguments.join(' ')));
    process.start(program, arguments);
    if (!process.waitForStarted(1500)) {
        appendLog(QStringLiteral("子进程启动失败：%1").arg(process.errorString()));
        processOutputEdit->append(process.errorString());
    }
}

void Widget::startTcpServer()
{
    if (tcpServer.isListening())
        return;
    const quint16 port = static_cast<quint16>(portSpin->value());
    if (!tcpServer.listen(QHostAddress::Any, port)) {
        QMessageBox::critical(this, QStringLiteral("服务启动失败"), tcpServer.errorString());
        appendLog(QStringLiteral("TCP 服务启动失败：%1").arg(tcpServer.errorString()));
        return;
    }
    startServerButton->setEnabled(false);
    stopServerButton->setEnabled(true);
    portSpin->setEnabled(false);
    tcpLogEdit->append(QStringLiteral("服务已启动，监听端口 %1").arg(port));
    appendLog(QStringLiteral("TCP 服务监听 0.0.0.0:%1").arg(port));
}

void Widget::stopTcpServer()
{
    for (QTcpSocket *client : std::as_const(clients)) {
        client->disconnectFromHost();
        client->deleteLater();
    }
    clients.clear();
    if (tcpServer.isListening()) {
        tcpServer.close();
        tcpLogEdit->append(QStringLiteral("服务已停止"));
        appendLog(QStringLiteral("TCP 服务停止"));
    }
    if (startServerButton) {
        startServerButton->setEnabled(true);
        stopServerButton->setEnabled(false);
        portSpin->setEnabled(true);
    }
}

void Widget::sendTcpMessage()
{
    if (!tcpServer.isListening()) {
        startTcpServer();
        if (!tcpServer.isListening())
            return;
    }
    auto *socket = new QTcpSocket(this);
    connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
        tcpLogEdit->append(
            QStringLiteral("客户端收到：%1").arg(QString::fromUtf8(socket->readAll()).trimmed()));
    });
    connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    connect(socket, &QTcpSocket::connected, this, [this, socket]() {
        const QByteArray payload = messageEdit->text().toUtf8();
        socket->write(payload);
        socket->flush();
        tcpLogEdit->append(QStringLiteral("客户端发送：%1").arg(QString::fromUtf8(payload)));
    });
    socket->connectToHost(QHostAddress::LocalHost, static_cast<quint16>(portSpin->value()));
}

void Widget::handleNewConnection()
{
    while (tcpServer.hasPendingConnections()) {
        QTcpSocket *client = tcpServer.nextPendingConnection();
        clients.append(client);
        tcpLogEdit->append(QStringLiteral("新连接：%1:%2")
                               .arg(client->peerAddress().toString())
                               .arg(client->peerPort()));
        connect(client, &QTcpSocket::readyRead, this, &Widget::appendClientData);
        connect(client, &QTcpSocket::disconnected, this, [this, client]() {
            clients.removeAll(client);
            tcpLogEdit->append(QStringLiteral("连接断开：%1:%2")
                                   .arg(client->peerAddress().toString())
                                   .arg(client->peerPort()));
            client->deleteLater();
        });
    }
}

void Widget::appendClientData()
{
    auto *client = qobject_cast<QTcpSocket *>(sender());
    if (!client)
        return;
    const QString message = QString::fromUtf8(client->readAll()).trimmed();
    tcpLogEdit->append(QStringLiteral("服务端收到：%1").arg(message));
    client->write(QStringLiteral("Echo: %1").arg(message).toUtf8());
    client->flush();
}

void Widget::appendProcessOutput()
{
    const QString output = QString::fromLocal8Bit(process.readAllStandardOutput()) +
                           QString::fromLocal8Bit(process.readAllStandardError());
    processOutputEdit->moveCursor(QTextCursor::End);
    processOutputEdit->insertPlainText(output);
    processOutputEdit->moveCursor(QTextCursor::End);
}

void Widget::handleProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    const QString state = exitStatus == QProcess::NormalExit ? QStringLiteral("正常退出")
                                                             : QStringLiteral("异常结束");
    appendLog(QStringLiteral("子进程%1，退出码 %2").arg(state).arg(exitCode));
}

void Widget::showNetworkResult(const QString &title, const QString &body, bool ok)
{
    webResultEdit->setPlainText(body);
    setBusy(false);
    statusLabel->setText(ok ? QStringLiteral("网络请求完成") : QStringLiteral("网络请求失败"));
    appendLog(QStringLiteral("%1：%2 个字符").arg(title).arg(body.size()));
}

void Widget::appendLog(const QString &message)
{
    const QString time = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss"));
    eventLogEdit->append(QStringLiteral("[%1] %2").arg(time, message));
}

void Widget::setBusy(bool busy)
{
    getButton->setEnabled(!busy);
    postButton->setEnabled(!busy);
    statusLabel->setText(busy ? QStringLiteral("网络线程运行中…") : QStringLiteral("就绪"));
}

QString Widget::pingProgram() const
{
    return QStringLiteral("ping");
}

QStringList Widget::pingArguments(const QString &host) const
{
#ifdef Q_OS_WIN
    return {QStringLiteral("-n"), QStringLiteral("4"), host};
#else
    return {QStringLiteral("-c"), QStringLiteral("4"), host};
#endif
}
