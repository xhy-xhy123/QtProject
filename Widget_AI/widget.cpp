#include "widget.h"
#include "ui_widget.h"
#include "networkworker.h"

#include <QDateTime>
#include <QFormLayout>
#include <QFrame>
#include <QDesktopServices>
#include <QGridLayout>
#include <QGroupBox>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QSysInfo>
#include <QUrl>
#include <QTextEdit>
#include <QTextCursor>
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
    connect(networkWorker, &NetworkWorker::requestStarted, this, [this](const QString &description)
            {
        appendLog(QStringLiteral("线程任务开始：%1").arg(description));
        setBusy(true); });
    connect(networkWorker, &NetworkWorker::requestFinished, this, &Widget::showNetworkResult);
    networkThread.start();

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
    if (process.state() != QProcess::NotRunning)
    {
        process.kill();
        process.waitForFinished(1000);
    }
    networkThread.quit();
    networkThread.wait(3000);
    delete ui;
}

void Widget::buildUi()
{
    setWindowTitle(QStringLiteral("Qt 网络通信练习平台"));
    resize(1120, 720);
    setMinimumSize(980, 640);

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(18, 18, 18, 18);
    rootLayout->setSpacing(14);

    auto *titleLabel = new QLabel(QStringLiteral("Qt 网络通信练习平台"), this);
    titleLabel->setObjectName(QStringLiteral("TitleLabel"));

    statusLabel = new QLabel(QStringLiteral("就绪"), this);
    statusLabel->setObjectName(QStringLiteral("StatusLabel"));
    statusLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    auto *headerLayout = new QGridLayout;
    headerLayout->addWidget(titleLabel, 0, 0);
    headerLayout->addWidget(statusLabel, 0, 1);
    headerLayout->setColumnStretch(0, 1);
    rootLayout->addLayout(headerLayout);

    auto *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setChildrenCollapsible(false);
    rootLayout->addWidget(splitter, 1);

    auto *leftPane = new QWidget(splitter);
    auto *leftLayout = new QVBoxLayout(leftPane);
    leftLayout->setContentsMargins(0, 0, 10, 0);
    leftLayout->setSpacing(12);

    auto *networkGroup = new QGroupBox(QStringLiteral("网页数据交互（多线程 + HTTP）"), leftPane);
    auto *networkLayout = new QVBoxLayout(networkGroup);
    auto *browserLayout = new QGridLayout;
    websiteEdit = new QLineEdit(QStringLiteral("https://www.qt.io"), networkGroup);
    openWebsiteButton = new QPushButton(QStringLiteral("打开网站"), networkGroup);
    browserLayout->addWidget(new QLabel(QStringLiteral("浏览器网址"), networkGroup), 0, 0);
    browserLayout->addWidget(websiteEdit, 0, 1);
    browserLayout->addWidget(openWebsiteButton, 0, 2);
    browserLayout->setColumnStretch(1, 1);
    networkLayout->addLayout(browserLayout);

    auto *getLayout = new QGridLayout;
    urlEdit = new QLineEdit(QStringLiteral("https://api.github.com/zen"), networkGroup);
    getButton = new QPushButton(QStringLiteral("GET 获取"), networkGroup);
    getLayout->addWidget(new QLabel(QStringLiteral("GET 地址"), networkGroup), 0, 0);
    getLayout->addWidget(urlEdit, 0, 1);
    getLayout->addWidget(getButton, 0, 2);
    getLayout->setColumnStretch(1, 1);
    networkLayout->addLayout(getLayout);

    auto *postLayout = new QGridLayout;
    postUrlEdit = new QLineEdit(QStringLiteral("https://httpbin.org/post"), networkGroup);
    postButton = new QPushButton(QStringLiteral("POST JSON"), networkGroup);
    postLayout->addWidget(new QLabel(QStringLiteral("POST 地址"), networkGroup), 0, 0);
    postLayout->addWidget(postUrlEdit, 0, 1);
    postLayout->addWidget(postButton, 0, 2);
    postLayout->setColumnStretch(1, 1);
    networkLayout->addLayout(postLayout);

    jsonEdit = new QTextEdit(networkGroup);
    jsonEdit->setPlaceholderText(QStringLiteral("输入要提交到网页接口的 JSON 数据"));
    jsonEdit->setText(QStringLiteral("{\n  \"app\": \"Qt Network Lab\",\n  \"message\": \"Hello Web\"\n}"));
    jsonEdit->setFixedHeight(110);
    networkLayout->addWidget(jsonEdit);

    webResultEdit = new QTextEdit(networkGroup);
    webResultEdit->setReadOnly(true);
    webResultEdit->setPlaceholderText(QStringLiteral("网页返回数据会显示在这里"));
    networkLayout->addWidget(webResultEdit, 1);
    leftLayout->addWidget(networkGroup, 3);

    auto *processGroup = new QGroupBox(QStringLiteral("跨平台子进程（QProcess）"), leftPane);
    auto *processLayout = new QVBoxLayout(processGroup);
    auto *processForm = new QGridLayout;
    hostEdit = new QLineEdit(QStringLiteral("www.qt.io"), processGroup);
    pingButton = new QPushButton(QStringLiteral("启动 Ping"), processGroup);
    processForm->addWidget(new QLabel(QStringLiteral("目标主机"), processGroup), 0, 0);
    processForm->addWidget(hostEdit, 0, 1);
    processForm->addWidget(pingButton, 0, 2);
    processForm->setColumnStretch(1, 1);
    processLayout->addLayout(processForm);
    processOutputEdit = new QTextEdit(processGroup);
    processOutputEdit->setReadOnly(true);
    processOutputEdit->setPlaceholderText(QStringLiteral("子进程输出会显示在这里"));
    processLayout->addWidget(processOutputEdit, 1);
    leftLayout->addWidget(processGroup, 2);

    auto *rightPane = new QWidget(splitter);
    auto *rightLayout = new QVBoxLayout(rightPane);
    rightLayout->setContentsMargins(10, 0, 0, 0);
    rightLayout->setSpacing(12);

    auto *tcpGroup = new QGroupBox(QStringLiteral("本机 TCP 通信（QTcpServer + QTcpSocket）"), rightPane);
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
    sendMessageButton = new QPushButton(QStringLiteral("本机连接并发送"), tcpGroup);
    messageLayout->addWidget(new QLabel(QStringLiteral("消息"), tcpGroup), 0, 0);
    messageLayout->addWidget(messageEdit, 0, 1);
    messageLayout->addWidget(sendMessageButton, 0, 2);
    messageLayout->setColumnStretch(1, 1);
    tcpLayout->addLayout(messageLayout);

    tcpLogEdit = new QTextEdit(tcpGroup);
    tcpLogEdit->setReadOnly(true);
    tcpLogEdit->setPlaceholderText(QStringLiteral("TCP 连接、接收和回显记录"));
    tcpLayout->addWidget(tcpLogEdit, 1);
    rightLayout->addWidget(tcpGroup, 3);

    auto *eventGroup = new QGroupBox(QStringLiteral("运行日志"), rightPane);
    auto *eventLayout = new QVBoxLayout(eventGroup);
    eventLogEdit = new QTextEdit(eventGroup);
    eventLogEdit->setReadOnly(true);
    eventLayout->addWidget(eventLogEdit);
    rightLayout->addWidget(eventGroup, 2);

    splitter->addWidget(leftPane);
    splitter->addWidget(rightPane);
    splitter->setSizes({620, 500});
}

void Widget::applyStyle()
{
    setStyleSheet(QStringLiteral(R"(
        QWidget {
            background: #f6f8fb;
            color: #1f2937;
            font-family: "Microsoft YaHei", "Segoe UI", Arial;
            font-size: 14px;
        }
        #TitleLabel {
            color: #102033;
            font-size: 24px;
            font-weight: 700;
        }
        #StatusLabel {
            color: #2563eb;
            font-weight: 600;
        }
        QGroupBox {
            background: #ffffff;
            border: 1px solid #d8dee9;
            border-radius: 8px;
            margin-top: 12px;
            padding: 14px;
            font-weight: 700;
        }
        QGroupBox::title {
            subcontrol-origin: margin;
            left: 12px;
            padding: 0 8px;
            color: #334155;
        }
        QLineEdit, QTextEdit, QSpinBox {
            background: #ffffff;
            border: 1px solid #cbd5e1;
            border-radius: 6px;
            padding: 7px;
            selection-background-color: #60a5fa;
        }
        QLineEdit:focus, QTextEdit:focus, QSpinBox:focus {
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
        QPushButton:hover {
            background: #1d4ed8;
        }
        QPushButton:pressed {
            background: #1e40af;
        }
        QPushButton:disabled {
            background: #94a3b8;
        }
        QSplitter::handle {
            background: #d8dee9;
            width: 2px;
        }
    )"));
}

void Widget::openWebsite()
{
    QUrl url = QUrl::fromUserInput(websiteEdit->text().trimmed());
    if (!url.isValid() || url.isEmpty())
    {
        QMessageBox::warning(this, QStringLiteral("网址错误"), QStringLiteral("请输入一个有效网址，例如 https://www.qt.io"));
        return;
    }

    if (!QDesktopServices::openUrl(url))
    {
        QMessageBox::critical(this, QStringLiteral("打开失败"), QStringLiteral("系统未能打开该网址。"));
        return;
    }

    appendLog(QStringLiteral("已打开网站：%1").arg(url.toString()));
}

void Widget::requestWebData()
{
    const QUrl url(urlEdit->text().trimmed());
    if (!url.isValid() || url.scheme().isEmpty())
    {
        QMessageBox::warning(this, QStringLiteral("地址错误"), QStringLiteral("请输入完整 URL，例如 https://api.github.com/zen"));
        return;
    }

    QMetaObject::invokeMethod(networkWorker, "fetchGet", Qt::QueuedConnection, Q_ARG(QUrl, url));
}

void Widget::postJsonData()
{
    const QUrl url(postUrlEdit->text().trimmed());
    if (!url.isValid() || url.scheme().isEmpty())
    {
        QMessageBox::warning(this, QStringLiteral("地址错误"), QStringLiteral("请输入完整 URL，例如 https://httpbin.org/post"));
        return;
    }

    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(jsonEdit->toPlainText().toUtf8(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
    {
        QMessageBox::warning(this, QStringLiteral("JSON 错误"), QStringLiteral("请输入合法的 JSON 对象。"));
        return;
    }

    QMetaObject::invokeMethod(networkWorker,
                              "postJson",
                              Qt::QueuedConnection,
                              Q_ARG(QUrl, url),
                              Q_ARG(QByteArray, document.toJson(QJsonDocument::Compact)));
}

void Widget::runPingProcess()
{
    if (process.state() != QProcess::NotRunning)
    {
        QMessageBox::information(this, QStringLiteral("进程运行中"), QStringLiteral("当前 Ping 进程尚未结束。"));
        return;
    }

    const QString host = hostEdit->text().trimmed();
    if (host.isEmpty())
    {
        QMessageBox::warning(this, QStringLiteral("目标为空"), QStringLiteral("请输入主机名或 IP 地址。"));
        return;
    }

    processOutputEdit->clear();
    const QString program = pingProgram();
    const QStringList arguments = pingArguments(host);
    appendLog(QStringLiteral("启动子进程：%1 %2").arg(program, arguments.join(' ')));
    process.start(program, arguments);

    if (!process.waitForStarted(1500))
    {
        appendLog(QStringLiteral("子进程启动失败：%1").arg(process.errorString()));
        processOutputEdit->append(process.errorString());
    }
}

void Widget::startTcpServer()
{
    if (tcpServer.isListening())
    {
        return;
    }

    const quint16 port = static_cast<quint16>(portSpin->value());
    if (!tcpServer.listen(QHostAddress::Any, port))
    {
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
    for (QTcpSocket *client : std::as_const(clients))
    {
        client->disconnectFromHost();
        client->deleteLater();
    }
    clients.clear();

    if (tcpServer.isListening())
    {
        tcpServer.close();
        tcpLogEdit->append(QStringLiteral("服务已停止"));
        appendLog(QStringLiteral("TCP 服务停止"));
    }

    if (startServerButton)
    {
        startServerButton->setEnabled(true);
        stopServerButton->setEnabled(false);
        portSpin->setEnabled(true);
    }
}

void Widget::sendTcpMessage()
{
    if (!tcpServer.isListening())
    {
        startTcpServer();
        if (!tcpServer.isListening())
        {
            return;
        }
    }

    auto *socket = new QTcpSocket(this);
    connect(socket, &QTcpSocket::readyRead, this, [this, socket]()
            { tcpLogEdit->append(QStringLiteral("客户端收到：%1").arg(QString::fromUtf8(socket->readAll()).trimmed())); });
    connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    connect(socket, &QTcpSocket::connected, this, [this, socket]()
            {
        const QByteArray payload = messageEdit->text().toUtf8();
        socket->write(payload);
        socket->flush();
        tcpLogEdit->append(QStringLiteral("客户端发送：%1").arg(QString::fromUtf8(payload))); });
    socket->connectToHost(QHostAddress::LocalHost, static_cast<quint16>(portSpin->value()));
}

void Widget::handleNewConnection()
{
    while (tcpServer.hasPendingConnections())
    {
        QTcpSocket *client = tcpServer.nextPendingConnection();
        clients.append(client);
        tcpLogEdit->append(QStringLiteral("新连接：%1:%2")
                               .arg(client->peerAddress().toString())
                               .arg(client->peerPort()));
        connect(client, &QTcpSocket::readyRead, this, &Widget::appendClientData);
        connect(client, &QTcpSocket::disconnected, this, [this, client]()
                {
            clients.removeAll(client);
            tcpLogEdit->append(QStringLiteral("连接断开：%1:%2")
                                   .arg(client->peerAddress().toString())
                                   .arg(client->peerPort()));
            client->deleteLater(); });
    }
}

void Widget::appendClientData()
{
    auto *client = qobject_cast<QTcpSocket *>(sender());
    if (!client)
    {
        return;
    }

    const QByteArray data = client->readAll();
    const QString message = QString::fromUtf8(data).trimmed();
    tcpLogEdit->append(QStringLiteral("服务端收到：%1").arg(message));
    client->write(QStringLiteral("Echo: %1").arg(message).toUtf8());
    client->flush();
}

void Widget::appendProcessOutput()
{
    const QString output = QString::fromLocal8Bit(process.readAllStandardOutput()) + QString::fromLocal8Bit(process.readAllStandardError());
    processOutputEdit->moveCursor(QTextCursor::End);
    processOutputEdit->insertPlainText(output);
    processOutputEdit->moveCursor(QTextCursor::End);
}

void Widget::handleProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    const QString state = exitStatus == QProcess::NormalExit ? QStringLiteral("正常退出") : QStringLiteral("异常结束");
    appendLog(QStringLiteral("子进程%1，退出码 %2").arg(state).arg(exitCode));
}

void Widget::showNetworkResult(const QString &title, const QString &body, bool ok)
{
    webResultEdit->setPlainText(body);
    setBusy(false);
    statusLabel->setText(ok ? QStringLiteral("网络请求完成") : QStringLiteral("网络请求失败"));
    appendLog(QStringLiteral("%1：%2 字符").arg(title).arg(body.size()));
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
    statusLabel->setText(busy ? QStringLiteral("网络线程运行中...") : QStringLiteral("就绪"));
}

QString Widget::pingProgram() const
{
#ifdef Q_OS_WIN
    return QStringLiteral("ping");
#else
    return QStringLiteral("ping");
#endif
}

QStringList Widget::pingArguments(const QString &host) const
{
#ifdef Q_OS_WIN
    return {QStringLiteral("-n"), QStringLiteral("4"), host};
#else
    return {QStringLiteral("-c"), QStringLiteral("4"), host};
#endif
}
