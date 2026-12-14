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
    // The name matters: zuFile picks bzip2/gzip from the extension. Qt gives
    // the document's display name for content:// addresses; a provider may
    // only have a number (downloads/document/3251).
    QString name = QFileInfo(path).fileName();
    if (name.isEmpty() || name.startsWith("content:"))
        name = QUrl::fromPercentEncoding(path.toUtf8()).section('/', -1).section(':', -1);
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/opened";
    QDir().mkpath(dir);
    QString dst = dir + "/" + (name.isEmpty() ? QString("opened") : name);
    QFile::remove(dst);
    if (!QFile::copy(path, dst)) {
        qWarning() << "Android: cannot copy" << path;
        return QString();
    }
    // no usable extension: take it from the content
    const QString suffix = QFileInfo(dst).suffix().toLower();
    if (!QStringList({"grb", "grib", "grb2", "grib2", "bz2", "gz"}).contains(suffix)) {
        QFile f(dst);
        QByteArray head;
        if (f.open(QIODevice::ReadOnly))
            head = f.read(4);
        f.close();
        QString ext = ".grb";
        if (head.startsWith("BZh"))
            ext = ".grb.bz2";
        else if (head.startsWith("\x1f\x8b"))
            ext = ".grb.gz";
        QFile::remove(dst + ext);
        if (QFile::rename(dst, dst + ext))
            dst += ext;
    }
    qInfo() << "Android: opened" << path << "as" << dst;
    return dst;
}

#else

void AndroidIntegration::prepareData () {}
QString AndroidIntegration::localCopy (const QString &path) { return path; }

#endif
