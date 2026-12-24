#ifndef DBMANAGER_h_
#define DBMANAGER_h_

#include "datastore.h"

struct catalogResult
{
    QString  catalog;
    QString  code;
    double RA;
    QString  NS;
    double DEC;
    double diam;
    double mag;
    QString  name;
    QString  alias;

};


class DBManager : public Datastore
{
    public:
        DBManager();
        ~DBManager();
        QString getModuleName() const override
        {
            return "DBManager";
        }
        bool dbInit(const QString &pDbPath, const QString &pConnectionName);
        bool getDbProfile(const QString &pModuleType, const QString &pProfileName, QJsonObject &content  );
        bool setDbProfile(const QString &pModuleType, const QString &pProfileName, QJsonObject &content );
        bool getDbProfiles(QString moduleType, QVariantMap &result );
        bool getDbProfiles(QVariantMap &result );
        bool getDbConfiguration(const QString &pConfigName, QVariantMap &result );
        bool getDbConfigurations(QVariantList &result );
        bool saveDbConfiguration(const QString &pConfigName, QVariantMap &pConf);
        bool deleteDbConfiguration(const QString &pConfigName);
        bool getDbConfigurations(QVariantMap &result );
        bool searchCatalog(const QString &pArgument, QList<catalogResult> &pResult);
        bool populateCatalog(const QString &pFileName, const QString &pName);
        QString getGrants(const QString &pUser, const QString &pPW);
        // Salted PBKDF2, format "<salt-hex>$<derived-key-hex>" - static so
        // Controller::forceAdminPassword() can use the exact same scheme
        // without needing a DBManager instance.
        static QString hashPassword(const QString &plain);
        static bool checkPassword(const QString &plain, const QString &stored);
        bool getConfigurationSetups(QVariantMap &result);
        bool saveConfigurationSetup(const QString &pConfigName, const QString &pEquipment);
        bool deleteConfigurationSetup(const QString &pConfigName);
        bool getDbModuleLibs(QVariantMap &result);
        bool setDbModuleLib(const QString &pPath, qint64 pSize, qint64 pMtime, const QString &pOstVersion,
                            const QVariantMap &pInfos);
        bool deleteDbModuleLib(const QString &pPath);

    private:
        void CreateDatabaseStructure();
        void UpdateDatabaseStructure();
        // Adds pColumn to pTable if it does not already exist (SQLite's own
        // ALTER TABLE ADD COLUMN, no data loss) - the migration path for a
        // column added to an already-existing table, since
        // UpdateDatabaseStructure() above only ever replays CREATE TABLE
        // IF NOT EXISTS, a no-op once the table already exists.
        void ensureColumn(const QString &pTable, const QString &pColumn, const QString &pType);
        QString mDbPath;
        // Qt requires a QSqlDatabase connection to stay on the thread that
        // created it, or be externally synchronized. No mutex here because
        // that's not actually a risk today: DBManager is only ever created
        // by and called from Controller (src/controller.cpp) and WShandler
        // (src/wshandler.cpp), and neither is ever moved to another thread
        // or has any of its calls into here made from a QThread/
        // QtConcurrent context - this process is single-threaded as far as
        // the database is concerned. Revisit this if that ever changes.
        QSqlDatabase mDb;
        QSqlQuery mQuery;
    signals:
        void dbEvent(const QString &pEventType, const QString  &pEventModule, const QString  &pEventKey,
                     const QVariantMap &pEventData);

};


#endif // DBMANAGER_H
