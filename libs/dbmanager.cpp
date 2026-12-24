#include <QtCore>
#include <QPasswordDigestor>
#include <QRandomGenerator>
#include "dbmanager.h"

namespace
{
constexpr int kPbkdf2Iterations = 200000;
constexpr int kSaltBytes = 16;
constexpr int kDerivedKeyBytes = 32;
}

QString DBManager::hashPassword(const QString &plain)
{
    QByteArray salt(kSaltBytes, 0);
    for (int i = 0; i < kSaltBytes; i++) salt[i] = char(QRandomGenerator::global()->bounded(256));
    QByteArray derived = QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256, plain.toUtf8(), salt,
                         kPbkdf2Iterations, kDerivedKeyBytes);
    return QString::fromLatin1(salt.toHex()) + "$" + QString::fromLatin1(derived.toHex());
}

bool DBManager::checkPassword(const QString &plain, const QString &stored)
{
    const QStringList parts = stored.split('$');
    if (parts.size() != 2) return false;
    QByteArray salt = QByteArray::fromHex(parts[0].toLatin1());
    QByteArray expected = QByteArray::fromHex(parts[1].toLatin1());
    if (salt.isEmpty() || expected.isEmpty()) return false;
    QByteArray derived = QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256, plain.toUtf8(), salt,
                         kPbkdf2Iterations, expected.size());
    return derived == expected;
}

DBManager::DBManager()
{

}


DBManager::~DBManager()
{

}

bool DBManager::dbInit(const QString &pDbPath, const QString &pConnectionName)
{
    mDbPath = pDbPath;
    if(QSqlDatabase::isDriverAvailable("QSQLITE"))
    {
        bool mDbExists = QFile::exists(mDbPath + "ost.db");
        mDb = QSqlDatabase::addDatabase("QSQLITE", pConnectionName);
        mDb.setDatabaseName(mDbPath + "ost.db" );
        mQuery = QSqlQuery(mDb);
        if(!mDb.open())
        {
            logError("dbOpen - ERROR: %1 - %2", {mDb.databaseName(), mDb.lastError().text()});
            return false;
        }
        if (!mDbExists) CreateDatabaseStructure();
        else UpdateDatabaseStructure();
        mDb.close();
        return true;
    }
    else
    {
        logError("DatabaseConnect - ERROR: QSQLITE driver unavailable");
        return false;
    }
    return false;
}


void DBManager::CreateDatabaseStructure()
{

    logInfo("OST database creation with default values");
    QFile file;
    file.setFileName(":db.sql");
    file.open(QIODevice::ReadOnly | QIODevice::Text);
    QString content = QTextStream(&file).readAll();
    file.close();
    // Strip -- line comments before splitting on ';' - otherwise a comment
    // that carries its own trailing ';' (or a final comment with no
    // statement after it) turns into a bogus empty query below.
    QStringList lines = content.split("\n");
    for (QString &line : lines)
    {
        int idx = line.indexOf("--");
        if (idx >= 0) line.truncate(idx);
    }
    QStringList queries = lines.join("\n").split(";");
    foreach (QString sql, queries)
    {
        if (sql.trimmed().isEmpty())
        {
            continue;
        }
        else
        {
            if (!mQuery.exec(sql))
            {
                logError("CreateDatabaseStructure ERROR SQL = %1", {sql});
                logError("CreateDatabaseStructure - ERROR : %1", {mQuery.lastError().text()});
            }
        }

    }
    // Default accounts - seeded here rather than in db.sql, which can't
    // generate a per-row random salt.
    mQuery.prepare("INSERT INTO USERS VALUES (?,?,?)");
    mQuery.addBindValue("GUEST");
    mQuery.addBindValue(hashPassword("guest"));
    mQuery.addBindValue("0");
    if (!mQuery.exec())
        logError("CreateDatabaseStructure - ERROR seeding GUEST : %1", {mQuery.lastError().text()});
    mQuery.prepare("INSERT INTO USERS VALUES (?,?,?)");
    mQuery.addBindValue("ADMIN");
    mQuery.addBindValue(hashPassword("admin"));
    mQuery.addBindValue("1");
    if (!mQuery.exec())
        logError("CreateDatabaseStructure - ERROR seeding ADMIN : %1", {mQuery.lastError().text()});

    // all catalogs together take a fraction of a second to load
    // (measured live: ~270ms total), no reason to hold any of them back
    populateCatalog(":messier.txt", "Messier");
    populateCatalog(":stars.txt", "Stars");
    populateCatalog(":ngc.txt", "NGC");
    populateCatalog(":ic.txt", "IC");
    populateCatalog(":ldn.txt", "LDN");
    populateCatalog(":sh2.txt", "SH2");

}
// A database created by an older version lacks the tables added to db.sql
// since: create them, and only them - db.sql's demo rows are not replayed
// on an existing database.
void DBManager::UpdateDatabaseStructure()
{
    QFile file;
    file.setFileName(":db.sql");
    file.open(QIODevice::ReadOnly | QIODevice::Text);
    QStringList queries = QTextStream(&file).readAll().split(";");
    file.close();
    foreach (QString query, queries)
    {
        QString sql;
        for (const QString &line : query.split("\n"))
        {
            if (!line.trimmed().startsWith("--")) sql += line + "\n";
        }
        if (!sql.trimmed().startsWith("CREATE TABLE IF NOT EXISTS", Qt::CaseInsensitive))
        {
            continue;
        }
        if (!mQuery.exec(sql))
        {
            logError("UpdateDatabaseStructure ERROR SQL = %1", {sql});
            logError("UpdateDatabaseStructure - ERROR : %1", {mQuery.lastError().text()});
        }
    }
    // Columns added to an already-existing table - CREATE TABLE IF NOT
    // EXISTS above is a no-op once the table exists, so a column added
    // to db.sql's own CREATE TABLE statement only reaches a brand-new
    // database that way. CONFIGURATIONS gained
    // GLOBALOPTIC/GLOBALDEVICES/GLOBALLOCATION (issue #262 follow-up,
    // 2026-12) - see db.sql's own comment on them.
    ensureColumn("CONFIGURATIONS", "GLOBALOPTIC", "TEXT");
    ensureColumn("CONFIGURATIONS", "GLOBALDEVICES", "TEXT");
    ensureColumn("CONFIGURATIONS", "GLOBALLOCATION", "TEXT");
}
void DBManager::ensureColumn(const QString &pTable, const QString &pColumn, const QString &pType)
{
    if (!mQuery.exec(QString("PRAGMA table_info(%1)").arg(pTable)))
    {
        logError("ensureColumn - ERROR SQL = PRAGMA table_info(%1)", {pTable});
        logError("ensureColumn - ERROR : %1", {mQuery.lastError().text()});
        return;
    }
    while (mQuery.next())
        if (mQuery.value(1).toString().compare(pColumn, Qt::CaseInsensitive) == 0) return;
    if (!mQuery.exec(QString("ALTER TABLE %1 ADD COLUMN %2 %3").arg(pTable, pColumn, pType)))
    {
        logError("ensureColumn - ERROR adding %1.%2", {pTable, pColumn});
        logError("ensureColumn - ERROR : %1", {mQuery.lastError().text()});
    }
}
bool DBManager::setDbProfile(const QString &pModuleType, const QString &pProfileName, QJsonObject &content )
{
    if(!mDb.open())
    {
        logError("setDbProfile dbOpen - ERROR: %1 - %2", {mDb.databaseName(), mDb.lastError().text()});
        return false;
    }

    QJsonDocument doc(content);
    QByteArray docByteArray = doc.toJson(QJsonDocument::Compact);
    QString strJson = QLatin1String(docByteArray);
    QString sql = "INSERT OR REPLACE INTO PROFILES ('MODULETYPE','PROFILENAME','ALLVALUES') VALUES (?,?,?)";
    mQuery.prepare(sql);
    mQuery.addBindValue(pModuleType);
    mQuery.addBindValue(pProfileName);
    mQuery.addBindValue(strJson);
    if (!mQuery.exec())
    {
        logError("setProfile - ERROR SQL = %1", {sql});
        logError("setProfile - ERROR : %1", {mQuery.lastError().text()});
        mDb.close();
        return false;
    }
    mDb.close();
    return true;

}
bool DBManager::getDbProfile(const QString &pModuleType, const QString &pProfileName, QJsonObject &content )
{
    if(!mDb.open())
    {
        logError("getDbProfile dbOpen - ERROR: %1 - %2", {mDb.databaseName(), mDb.lastError().text()});
        return false;
    }
    QString sql = "SELECT ALLVALUES FROM PROFILES WHERE MODULETYPE=? AND PROFILENAME=?";
    mQuery.prepare(sql);
    mQuery.addBindValue(pModuleType);
    mQuery.addBindValue(pProfileName);
    if (!mQuery.exec())
    {
        logError("getDbProfile - ERROR SQL = %1", {sql});
        logError("getDbProfile - ERROR : %1", {mQuery.lastError().text()});
        mDb.close();
        return false;
    }
    while (mQuery.next())
    {
        QJsonDocument res = QJsonDocument::fromJson(mQuery.value(0).toString().toUtf8());
        content = res.object();
        mDb.close();
        return true;
    }
    mDb.close();
    return false;
}
bool DBManager::getDbProfiles(QString moduleType, QVariantMap &result )
{
    if(!mDb.open())
    {
        logError("getDbProfiles dbOpen - ERROR: %1 - %2", {mDb.databaseName(), mDb.lastError().text()});
        return false;
    }
    QString sql = "SELECT PROFILENAME,ALLVALUES FROM PROFILES WHERE MODULETYPE=?";
    mQuery.prepare(sql);
    mQuery.addBindValue(moduleType);
    if (!mQuery.exec())
    {
        logError("getDbProfiles - ERROR SQL = %1", {sql});
        logError("getDbProfiles - ERROR : %1", {mQuery.lastError().text()});
        mDb.close();
        return false;
    }
    while (mQuery.next())
    {
        QString name = mQuery.value(0).toString().toUtf8();
        QJsonDocument res = QJsonDocument::fromJson(mQuery.value(1).toString().toUtf8());
        QJsonObject  obj = res.object();
        QVariantMap line = obj.toVariantMap();
        result [name] = line;
    }
    mDb.close();
    return true;
}
bool DBManager::getDbProfiles(QVariantMap &result )
{
    if(!mDb.open())
    {
        logError("getDbProfiles dbOpen - ERROR: %1 - %2", {mDb.databaseName(), mDb.lastError().text()});
        return false;
    }
    QString sql = "SELECT MODULETYPE,PROFILENAME FROM PROFILES ";
    if (!mQuery.exec(sql))
    {
        logError("getDbProfiles - ERROR SQL = %1", {sql});
        logError("getDbProfiles - ERROR : %1", {mQuery.lastError().text()});
        mDb.close();
        return false;
    }
    while (mQuery.next())
    {
        QString type = mQuery.value(0).toString().toUtf8();
        QString name = mQuery.value(1).toString().toUtf8();
        QVariantList l = result[type].toList();
        l.append(name);
        result[type] = l;
    }
    mDb.close();
    return true;
}
bool  DBManager::getDbConfigurations(QVariantList &result )
{
    if(!mDb.open())
    {
        logError("getDbConfigurations dbOpen - ERROR: %1 - %2", {mDb.databaseName(), mDb.lastError().text()});
        return false;
    }
    QString sql = "SELECT DISTINCT CONFIGNAME FROM CONFIGURATIONS";
    if (!mQuery.exec(sql))
    {
        logError("getDbConfigurations - ERROR SQL = %1", {sql});
        logError("getDbConfigurations - ERROR : %1", {mQuery.lastError().text()});
        mDb.close();
        return false;
    }
    while (mQuery.next())
    {
        result.append(mQuery.value(0).toString().toUtf8());
    }

    // A configuration with no modules (Controller::createConfiguration())
    // has no row in CONFIGURATIONS at all - CONFIGURATIONSETUPS is the
    // only place its name is recorded, so include it too.
    QString sql2 = "SELECT DISTINCT CONFIGNAME FROM CONFIGURATIONSETUPS";
    if (!mQuery.exec(sql2))
    {
        logError("getDbConfigurations - ERROR SQL = %1", {sql2});
        logError("getDbConfigurations - ERROR : %1", {mQuery.lastError().text()});
        mDb.close();
        return false;
    }
    while (mQuery.next())
    {
        const QString name = mQuery.value(0).toString();
        bool known = false;
        for (const QVariant &v : result) if (v.toString() == name) { known = true; break; }
        if (!known) result.append(name.toUtf8());
    }
    mDb.close();
    return true;
}

bool DBManager::getDbConfiguration(const QString &pConfigName, QVariantMap &result )
{
    if(!mDb.open())
    {
        logError("getDbConfiguration dbOpen - ERROR: %1 - %2", {mDb.databaseName(), mDb.lastError().text()});
        return false;
    }
    QString sql = "SELECT MODULELABEL,MODULETYPE,PROFILENAME,GLOBALOPTIC,GLOBALDEVICES,GLOBALLOCATION FROM CONFIGURATIONS WHERE CONFIGNAME=?";
    mQuery.prepare(sql);
    mQuery.addBindValue(pConfigName);
    if (!mQuery.exec())
    {
        logError("getDbConfiguration - ERROR SQL = %1", {sql});
        logError("getDbConfiguration - ERROR : %1", {mQuery.lastError().text()});
        mDb.close();
        return false;
    }
    while (mQuery.next())
    {
        QVariantMap line;
        line["moduletype"] = mQuery.value(1).toString().toUtf8();
        line["profilename"] = mQuery.value(2).toString().toUtf8();
        line["globaloptic"] = mQuery.value(3).toString().toUtf8();
        line["globaldevices"] = mQuery.value(4).toString().toUtf8();
        line["globallocation"] = mQuery.value(5).toString().toUtf8();
        result[mQuery.value(0).toString().toUtf8()] = line;
    }
    mDb.close();
    return true;
}
bool DBManager::saveDbConfiguration(const QString &pConfigName, QVariantMap &pConf)
{
    if(!mDb.open())
    {
        logError("saveDbConfiguration dbOpen - ERROR: %1 - %2", {mDb.databaseName(), mDb.lastError().text()});
        return false;
    }

    QString sql = "DELETE FROM CONFIGURATIONS WHERE CONFIGNAME=?";
    mQuery.prepare(sql);
    mQuery.addBindValue(pConfigName);
    if (!mQuery.exec())
    {
        logError("saveDbConfiguration - ERROR SQL = %1", {sql});
        logError("saveDbConfiguration - ERROR : %1", {mQuery.lastError().text()});
        mDb.close();
        return false;
    }

    for(const QString &key : pConf.keys())
    {
        QString label = pConf[key].toMap()["label"].toString();
        QString type = pConf[key].toMap()["type"].toString();
        QString profile = pConf[key].toMap()["profile"].toString();
        QString globaloptic = pConf[key].toMap()["globaloptic"].toString();
        QString globaldevices = pConf[key].toMap()["globaldevices"].toString();
        QString globallocation = pConf[key].toMap()["globallocation"].toString();
        QString sql = "INSERT OR REPLACE INTO CONFIGURATIONS (CONFIGNAME,MODULELABEL,MODULETYPE,PROFILENAME,GLOBALOPTIC,GLOBALDEVICES,GLOBALLOCATION) VALUES (?,?,?,?,?,?,?)";
        mQuery.prepare(sql);
        mQuery.addBindValue(pConfigName);
        mQuery.addBindValue(label);
        mQuery.addBindValue(type);
        mQuery.addBindValue(profile);
        mQuery.addBindValue(globaloptic);
        mQuery.addBindValue(globaldevices);
        mQuery.addBindValue(globallocation);
        if (!mQuery.exec())
        {
            logError("saveDbConfiguration - ERROR SQL = %1", {sql});
            logError("saveDbConfiguration - ERROR : %1", {mQuery.lastError().text()});
            mDb.close();
            return false;
        }

    }
    mDb.close();
    return true;


}
bool DBManager::deleteDbConfiguration(const QString &pConfigName)
{
    if (!mDb.open())
    {
        logError("deleteDbConfiguration dbOpen - ERROR: %1 - %2", {mDb.databaseName(), mDb.lastError().text()});
        return false;
    }
    mQuery.prepare("DELETE FROM CONFIGURATIONS WHERE CONFIGNAME = ?");
    mQuery.addBindValue(pConfigName);
    if (!mQuery.exec())
    {
        logError("deleteDbConfiguration - ERROR : %1", {mQuery.lastError().text()});
        mDb.close();
        return false;
    }
    mDb.close();
    return true;
}
bool DBManager::getDbConfigurations(QVariantMap &result )
{
    if(!mDb.open())
    {
        logError("getDbConfigurations dbOpen - ERROR: %1 - %2", {mDb.databaseName(), mDb.lastError().text()});
        return false;
    }
    QString sql = "SELECT CONFIGNAME,MODULELABEL,MODULETYPE,PROFILENAME FROM CONFIGURATIONS";
    if (!mQuery.exec(sql))
    {
        logError("getDbConfigurations - ERROR SQL = %1", {sql});
        logError("getDbConfigurations - ERROR : %1", {mQuery.lastError().text()});
        mDb.close();
        return false;
    }
    while (mQuery.next())
    {
        QVariantMap line;
        QVariantList list = result[mQuery.value(0).toString().toUtf8()].toList();
        line["modulelabel"] = mQuery.value(1).toString().toUtf8();
        line["moduletype"] = mQuery.value(2).toString().toUtf8();
        line["profilename"] = mQuery.value(3).toString().toUtf8();
        list.append(line);
        result[mQuery.value(0).toString().toUtf8()] = list;
    }

    // Same reasoning as the QVariantList overload above: a configuration
    // with no modules only has a CONFIGURATIONSETUPS row, so it would
    // otherwise be missing from the result entirely instead of showing up
    // with an empty module list.
    QString sql2 = "SELECT DISTINCT CONFIGNAME FROM CONFIGURATIONSETUPS";
    if (!mQuery.exec(sql2))
    {
        logError("getDbConfigurations - ERROR SQL = %1", {sql2});
        logError("getDbConfigurations - ERROR : %1", {mQuery.lastError().text()});
        mDb.close();
        return false;
    }
    while (mQuery.next())
    {
        const QString name = mQuery.value(0).toString();
        if (!result.contains(name)) result[name] = QVariantList();
    }
    mDb.close();
    return true;
}
// CONFIGURATIONSETUPS (issue #365): configuration name -> { equipment }.
// Descriptive only, see db.sql.
bool DBManager::getConfigurationSetups(QVariantMap &result)
{
    if (!mDb.open())
    {
        logError("getConfigurationSetups dbOpen - ERROR: %1 - %2", {mDb.databaseName(), mDb.lastError().text()});
        return false;
    }
    QString sql = "SELECT CONFIGNAME,EQUIPMENT FROM CONFIGURATIONSETUPS";
    if (!mQuery.exec(sql))
    {
        logError("getConfigurationSetups - ERROR SQL = %1", {sql});
        logError("getConfigurationSetups - ERROR : %1", {mQuery.lastError().text()});
        mDb.close();
        return false;
    }
    while (mQuery.next())
    {
        QVariantMap setup;
        setup["equipment"] = mQuery.value(1).toString();
        result[mQuery.value(0).toString()] = setup;
    }
    mDb.close();
    return true;
}
bool DBManager::saveConfigurationSetup(const QString &pConfigName, const QString &pEquipment)
{
    if (!mDb.open())
    {
        logError("saveConfigurationSetup dbOpen - ERROR: %1 - %2", {mDb.databaseName(), mDb.lastError().text()});
        return false;
    }
    mQuery.prepare("INSERT OR REPLACE INTO CONFIGURATIONSETUPS (CONFIGNAME,EQUIPMENT) VALUES (?,?)");
    mQuery.addBindValue(pConfigName);
    mQuery.addBindValue(pEquipment);
    if (!mQuery.exec())
    {
        logError("saveConfigurationSetup - ERROR : %1", {mQuery.lastError().text()});
        mDb.close();
        return false;
    }
    mDb.close();
    return true;
}
bool DBManager::deleteConfigurationSetup(const QString &pConfigName)
{
    if (!mDb.open())
    {
        logError("deleteConfigurationSetup dbOpen - ERROR: %1 - %2", {mDb.databaseName(), mDb.lastError().text()});
        return false;
    }
    mQuery.prepare("DELETE FROM CONFIGURATIONSETUPS WHERE CONFIGNAME = ?");
    mQuery.addBindValue(pConfigName);
    if (!mQuery.exec())
    {
        logError("deleteConfigurationSetup - ERROR : %1", {mQuery.lastError().text()});
        mDb.close();
        return false;
    }
    mDb.close();
    return true;
}
// Module library descriptions, as Controller::checkModules() last read
// them: result is keyed by library path, each line holding the size, mtime
// and server version the description was read with, and the description
// itself (infos).
bool DBManager::getDbModuleLibs(QVariantMap &result)
{
    if (!mDb.open())
    {
        logError("getDbModuleLibs dbOpen - ERROR: %1 - %2", {mDb.databaseName(), mDb.lastError().text()});
        return false;
    }
    QString sql = "SELECT PATH,SIZE,MTIME,OSTVERSION,INFOS FROM MODULELIBS";
    if (!mQuery.exec(sql))
    {
        logError("getDbModuleLibs - ERROR SQL = %1", {sql});
        logError("getDbModuleLibs - ERROR : %1", {mQuery.lastError().text()});
        mDb.close();
        return false;
    }
    while (mQuery.next())
    {
        QByteArray blob = mQuery.value(4).toByteArray();
        QDataStream stream(&blob, QIODevice::ReadOnly);
        stream.setVersion(QDataStream::Qt_6_0);
        QVariantMap infos;
        stream >> infos;
        if (stream.status() != QDataStream::Ok)
        {
            logError("getDbModuleLibs - unreadable description for %1", {mQuery.value(0).toString()});
            continue;
        }
        QVariantMap line;
        line["size"] = mQuery.value(1).toLongLong();
        line["mtime"] = mQuery.value(2).toLongLong();
        line["ostversion"] = mQuery.value(3).toString();
        line["infos"] = infos;
        result[mQuery.value(0).toString()] = line;
    }
    mDb.close();
    return true;
}
// The description is stored with QDataStream rather than as JSON: it goes
// back to the modules as the very QVariantMap they were given before (a
// QDateTime stays a QDateTime, a QStringList a QStringList).
bool DBManager::setDbModuleLib(const QString &pPath, qint64 pSize, qint64 pMtime, const QString &pOstVersion,
                               const QVariantMap &pInfos)
{
    if (!mDb.open())
    {
        logError("setDbModuleLib dbOpen - ERROR: %1 - %2", {mDb.databaseName(), mDb.lastError().text()});
        return false;
    }
    QByteArray blob;
    QDataStream stream(&blob, QIODevice::WriteOnly);
    stream.setVersion(QDataStream::Qt_6_0);
    stream << pInfos;
    mQuery.prepare("INSERT OR REPLACE INTO MODULELIBS (PATH, SIZE, MTIME, OSTVERSION, INFOS) VALUES (?, ?, ?, ?, ?)");
    mQuery.addBindValue(pPath);
    mQuery.addBindValue(pSize);
    mQuery.addBindValue(pMtime);
    mQuery.addBindValue(pOstVersion);
    mQuery.addBindValue(blob);
    if (!mQuery.exec())
    {
        logError("setDbModuleLib - ERROR : %1", {mQuery.lastError().text()});
        mDb.close();
        return false;
    }
    mDb.close();
    return true;
}
bool DBManager::deleteDbModuleLib(const QString &pPath)
{
    if (!mDb.open())
    {
        logError("deleteDbModuleLib dbOpen - ERROR: %1 - %2", {mDb.databaseName(), mDb.lastError().text()});
        return false;
    }
    mQuery.prepare("DELETE FROM MODULELIBS WHERE PATH = ?");
    mQuery.addBindValue(pPath);
    if (!mQuery.exec())
    {
        logError("deleteDbModuleLib - ERROR : %1", {mQuery.lastError().text()});
        mDb.close();
        return false;
    }
    mDb.close();
    return true;
}
bool DBManager::searchCatalog(const QString &pArgument, QList<catalogResult> &pResult)
{
    if(!mDb.open())
    {
        logError("searchCatalog dbOpen - ERROR: %1 - %2", {mDb.databaseName(), mDb.lastError().text()});
        return false;
    }
    QString pattern = "%" + QString(pArgument).replace(" ", "") + "%";
    mQuery.prepare("SELECT CATALOG,CODE,RA,NS,DEC,DIAM,MAG,NAME,ALIAS FROM CATALOGS WHERE "
                   "    UPPER(CODE)  LIKE UPPER(?) "
                   " OR UPPER(ALIAS) LIKE UPPER(?) "
                   " OR UPPER(NAME)  LIKE UPPER(?)");
    mQuery.addBindValue(pattern);
    mQuery.addBindValue(pattern);
    mQuery.addBindValue(pattern);
    if (!mQuery.exec())
    {
        logError("searchCatalog - ERROR : %1", {mQuery.lastError().text()});
        mDb.close();
        return false;
    }
    while (mQuery.next())
    {
        catalogResult line;
        line.catalog = mQuery.value(0).toString();
        line.code = mQuery.value(1).toString();
        line.RA = mQuery.value(2).toDouble();
        line.NS = mQuery.value(3).toString();
        line.DEC = mQuery.value(4).toDouble();
        line.diam = mQuery.value(5).toDouble();
        line.mag = mQuery.value(6).toDouble();
        line.name = mQuery.value(7).toString();
        line.alias = mQuery.value(8).toString();
        pResult.push_back(line);
    }
    mDb.close();
    return true;

}
bool DBManager::populateCatalog(const QString &pFileName, const QString &pName)
{
    QElapsedTimer timer;
    timer.start();
    if(!mDb.open())
    {
        logError("populateCatalog dbOpen - ERROR: %1 - %2", {mDb.databaseName(), mDb.lastError().text()});
        return false;
    }
    QString sql = "BEGIN TRANSACTION;";
    if (!mQuery.exec(sql))
    {
        logError("populateCatalog - ERROR SQL = %1", {sql});
        logError("populateCatalog - ERROR : %1", {mQuery.lastError().text()});
        mDb.close();
        return false;
    }
    sql = "DELETE FROM CATALOGS WHERE CATALOG=?";
    mQuery.prepare(sql);
    mQuery.addBindValue(pName);
    if (!mQuery.exec())
    {
        logError("populateCatalog - ERROR SQL = %1", {sql});
        logError("populateCatalog - ERROR : %1", {mQuery.lastError().text()});
        mDb.close();
        return false;
    }


    QFile inputFile(pFileName);
    if (!inputFile.open(QIODevice::ReadOnly))
    {
        logError("populateCatalog can't read file %1", {pFileName});
        mQuery.exec("ROLLBACK;");
        mDb.close();
        return false;
    }
    QTextStream in(&inputFile);
    int lineCount = 0;
    sql = "INSERT INTO CATALOGS VALUES (?,?,?,?,?,?,?,?,?)";
    mQuery.prepare(sql);
    while (!in.atEnd())
    {
        lineCount++;
        QString line = in.readLine();
        QStringList splitted = line.split(u';');
        // splitted[0..3] are used unconditionally below - fewer than 4
        // fields is what's actually malformed, not more (trailing/extra
        // fields beyond the 8 the INSERT binds are simply ignored).
        if (splitted.size() < 4)
        {
            logWarning("populateCatalog with file %1 ; can't parse this line : %2", {pFileName, line});
        }
        else
        {
            mQuery.addBindValue(pName);
            mQuery.addBindValue(splitted[0]);
            mQuery.addBindValue(splitted[1]);
            mQuery.addBindValue(splitted[2]);
            mQuery.addBindValue(splitted[3]);
            mQuery.addBindValue(splitted.size() > 4 ? splitted[4] : "");
            mQuery.addBindValue(splitted.size() > 5 ? splitted[5] : "");
            mQuery.addBindValue(splitted.size() > 6 ? splitted[6] : "");
            mQuery.addBindValue(splitted.size() > 7 ? splitted[7] : "");
            if (!mQuery.exec())
            {
                logWarning("populateCatalog - ERROR SQL = %1", {sql});
                logWarning("populateCatalog - ERROR : %1", {mQuery.lastError().text()});
            }

        }
    }
    sql = "COMMIT;";
    if (!mQuery.exec(sql))
    {
        logError("populateCatalog - ERROR SQL = %1", {sql});
        logError("populateCatalog - ERROR : %1", {mQuery.lastError().text()});
        mDb.close();
        return false;
    }

    mDb.close();
    inputFile.close();
    logInfo("populateCatalog %1: %2 lines in %3 ms", {pName, lineCount, timer.elapsed()});
    return true;
    /*QFile file;
    file.setFileName(pFileName);
    file.open(QIODevice::ReadOnly | QIODevice::Text);
    content = file.readAll();
    file.close();
    QJsonDocument d = QJsonDocument::fromJson(content.toUtf8());
    QJsonObject props = d.object();
    for(const QString &key : props.keys())
    {
        QVariant tt = props[key].toVariant();
        mProperties[key] = tt.toMap();
    }*/


}
QString DBManager::getGrants(const QString &pUser, const QString &pPW)
{
    QString result = "-1";

    if(!mDb.open())
    {
        logError("getGrants dbOpen - ERROR: %1 - %2", {mDb.databaseName(), mDb.lastError().text()});
        return result;
    }
    // PW is a salted hash now (hashPassword()) - can't filter on it in SQL
    // any more, fetch it for this LOGIN and verify in C++ instead.
    mQuery.prepare("SELECT PW, GRANT FROM USERS WHERE LOGIN = ?");
    mQuery.addBindValue(pUser);
    if (!mQuery.exec())
    {
        logError("getGrants - %1", {mQuery.lastError().text()});
        mDb.close();
        return result;
    }
    if (mQuery.size() > 1)
    {
        mDb.close();
        logError("getGrants - Returns more than one row - %1", {pUser});
        return result;
    }
    if (mQuery.size() == 0)
    {
        mDb.close();
        logError("getGrants - Invalid credentials - %1", {pUser});
        return result;
    }
    mQuery.next();
    QString storedPw = mQuery.value(0).toString();
    result = mQuery.value(1).toString();
    mDb.close();

    if (!checkPassword(pPW, storedPw))
    {
        logError("getGrants - Invalid credentials - %1", {pUser});
        return "-1";
    }
    // 0 : user is read only
    // 1 : user has full access
    // -1 : invalid
    if ((result != "0") && (result != "1"))
    {
        logError("getGrants - Invalid credentials - %1-%2", {pUser, result});
        return "-1";
    }
    return result;

}
