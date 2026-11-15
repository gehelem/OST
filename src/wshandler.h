#ifndef WSHANDLER_h_
#define WSHANDLER_h_
#include <QWebSocketServer>
#include <QWebSocket>
#include <QSslCertificate>
#include <QSslKey>
#include <QVariantList>
#include "basemodule.h"
#include "dbmanager.h"
#include "logger.h"

QT_FORWARD_DECLARE_CLASS(QWebSocketServer)
QT_FORWARD_DECLARE_CLASS(QWebSocket)

namespace OST
{
class TranslateManager;
}
/*!
 * Websocket management
 * open/close/send/receives sockets
 * it should translate JSON messages
 */
class WShandler : public QObject
{
        Q_OBJECT
    public:
        WShandler(QObject *parent, const QString &ssl = "N", const QString &sslCert = "", const QString &sslKey = "",
                  const QString &grant = "0", const QString &lng = "en");
        ~WShandler();
    public :
        void processFileEvent(const QString &eventType, const QStringList &eventData);
        void processFileEvent(const QString &code, const QString &path);
        DBManager   *dbmanager;

        /**
         * @brief Configure TranslateManager to translate per client
         * @param translator Pointer to TranslateManager
         */
        void setTranslateManager(OST::TranslateManager* translator);

        /**
         * @brief Give this handler the shared Logger instance, needed to
         *        rebuild each client's own (re-translated) full history
         *        after a purge - see broadcastLogsReplaced()
         * @param logger Pointer to the shared Logger
         */
        void setLogger(OST::Logger* logger);

        /**
         * @brief Sends every connected client its own, freshly
         *        re-translated copy of the full remaining log history
         *        (an "lr" message) - called once after Controller purges
         *        one or more emitters, since a plain "l" push only ever
         *        adds a single new entry, never removes existing ones
         */
        void broadcastLogsReplaced();

        /**
         * @brief Sets the language for a WebSocket client
         * @param client Pointer to the client
         * @param language Language code (fr, en, etc.)
         */
        void setClientLanguage(QWebSocket* client, const QString &language);

    public slots:
        /**
         * @brief Slot that listens to the universal logSignal() signal
         * @param level Log level
         * @param message Translation key
         * @param args Arguments for parametric translation
         * @param context Message context/source
         */
        void onLog(OST::LogLevel level, const QString &message,
                   const QVariantList &args, const QString &context);
        void onModuleEvent(OST::EvType evt, QVariant data, OST::ElementBase* elt, OST::PropertyBase* prp, OST::LovBase* lov,
                           Basemodule* mod);
        void onControllerEvent(OST::EvType evt, QString key, QVariant data, OST::LovBase* lov);
        void sendJsonMessage(QJsonObject json);
        void sendJsonMessage(QJsonObject json, QWebSocket* client);
        QString getClientLanguage(QWebSocket* client) const;

    signals:
        void closed();
        void externalEvent(OST::ExtEvent);
        void clientEvent(OST::ExtEvent, QWebSocket*, QString);

    private:
        void onNewConnection();
        void processTextMessage(QString message);
        void processBinaryMessage(QByteArray message);
        void sendmessage(QString message);
        void sendmessage(QString message, QWebSocket* client);
        void sendbinary(QByteArray *data);
        void socketDisconnected();
        void logToClient(OST::LogLevel level, const QString &message,
                         const QVariantList &args, const QString &context, QWebSocket* client);
        QWebSocketServer *m_pWebSocketServer;
        QList<QWebSocket *> m_clients;
        QMap<QString, QString> mClientGrants;
        QMap<QWebSocket*, QString> mClientLanguage;  // Client → language
        QString mServerGrant = "0";
        QString mLng = "en";
        void sendMessage(const QString &pMessage);
        QJsonObject translateJson(const QJsonObject pJsonObject, const QString &pLng);

        OST::TranslateManager* mTranslater = nullptr;
        OST::Logger* mLogger = nullptr;

        QString logLevelToEventType(OST::LogLevel level);
};
#endif
