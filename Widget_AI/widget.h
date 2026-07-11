#ifndef WIDGET_H
#define WIDGET_H

#include <QWidget>
#include <QProcess>
#include <QNetworkAccessManager>
#include <QThread>
#include <QTcpServer>
#include <QTcpSocket>

class QLabel;
class QLineEdit;
class QPushButton;
class QTextBrowser;
class QTextEdit;
class QSpinBox;
class NetworkWorker;

QT_BEGIN_NAMESPACE
namespace Ui
{
    class Widget;
}
QT_END_NAMESPACE

class Widget : public QWidget
{
    Q_OBJECT

public:
    explicit Widget(QWidget *parent = nullptr);
    ~Widget() override;

private slots:
    void openWebsite();
    void requestWebData();
    void postJsonData();
    void runPingProcess();
    void startTcpServer();
    void stopTcpServer();
    void sendTcpMessage();
    void handleNewConnection();
    void appendClientData();
    void previewWebsiteReply(QNetworkReply *reply);
    void appendProcessOutput();
    void handleProcessFinished(int exitCode, QProcess::ExitStatus exitStatus);
    void showNetworkResult(const QString &title, const QString &body, bool ok);

private:
    void buildUi();
    void applyStyle();
    void appendLog(const QString &message);
    void setBusy(bool busy);
    QString pingProgram() const;
    QStringList pingArguments(const QString &host) const;

    Ui::Widget *ui;
    NetworkWorker *networkWorker;
    QNetworkAccessManager previewManager;
    QThread networkThread;
    QProcess process;
    QTcpServer tcpServer;
    QList<QTcpSocket *> clients;

    QLabel *statusLabel;
    QLineEdit *urlEdit;
    QLineEdit *websiteEdit;
    QLineEdit *postUrlEdit;
    QTextEdit *jsonEdit;
    QTextEdit *webResultEdit;
    QTextBrowser *webPreviewView;
    QLineEdit *hostEdit;
    QTextEdit *processOutputEdit;
    QSpinBox *portSpin;
    QLineEdit *messageEdit;
    QTextEdit *tcpLogEdit;
    QTextEdit *eventLogEdit;
    QPushButton *getButton;
    QPushButton *openWebsiteButton;
    QPushButton *postButton;
    QPushButton *pingButton;
    QPushButton *startServerButton;
    QPushButton *stopServerButton;
    QPushButton *sendMessageButton;
};
#endif // WIDGET_H
