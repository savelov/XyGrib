#include "AndroidIntegration.h"

#ifdef Q_OS_ANDROID

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QUrl>
#include <QtDebug>

#include "Version.h"

// Changes with every build, so an updated APK replaces the data.
static const char *dataStamp = XYGRIB_VERSION_NUM " " __DATE__ " " __TIME__;

void AndroidIntegration::prepareData ()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    const QString target = base + "/data";
    const QString stampFile = target + "/.apk-stamp";

    QFile stamp(stampFile);
    if (stamp.open(QIODevice::ReadOnly) && stamp.readAll() == dataStamp)
        return;
    stamp.close();

    qInfo() << "Android: unpacking the data folder to" << target;
    QDir(target).removeRecursively();
    int files = 0, failed = 0;
    QDirIterator it("assets:/data", QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString src = it.next();
        QString dst = target + src.mid(QString("assets:/data").size());
        // Android's packaging unpacks *.gz assets, so they are packed as
        // *.gz_ (ci/android/android.cmake); the readers expect *.gz
        if (dst.endsWith(".gz_"))
            dst.chop(1);
        QDir().mkpath(QFileInfo(dst).path());
        if (QFile::copy(src, dst)) {
            QFile::setPermissions(dst, QFile::ReadOwner | QFile::WriteOwner);
            files++;
        }
        else
            failed++;
    }
    qInfo() << "Android:" << files << "files unpacked," << failed << "failed";
    if (files > 0 && failed == 0 && stamp.open(QIODevice::WriteOnly))
        stamp.write(dataStamp);
}

QString AndroidIntegration::localCopy (const QString &path)
{
    if (!path.startsWith("content:"))
        return path;
    // a readable name: the last part of the (percent-encoded) document id
    QString name = QUrl::fromPercentEncoding(path.toUtf8());
    name = name.section('/', -1).section(':', -1);
    if (name.isEmpty())
        name = "opened.grb";
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/opened";
    QDir().mkpath(dir);
    const QString dst = dir + "/" + name;
    QFile::remove(dst);
    if (!QFile::copy(path, dst)) {
        qWarning() << "Android: cannot copy" << path;
        return QString();
    }
    return dst;
}

#else

void AndroidIntegration::prepareData () {}
QString AndroidIntegration::localCopy (const QString &path) { return path; }

#endif
