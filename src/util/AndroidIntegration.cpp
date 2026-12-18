#include "AndroidIntegration.h"

#ifdef Q_OS_ANDROID

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QUrl>
#include <QtDebug>
#include <QApplication>
#include <QKeyEvent>
#include <QClipboard>
#include <QGuiApplication>
#include <QMessageBox>
#include <QMouseEvent>
#include <QStringList>
#include <QElapsedTimer>
#include <QMenu>
#include <QMenuBar>
#include <QMainWindow>
#include <QPointer>
#include <QTimer>
#include <QWidget>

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

namespace {
QWidget *mainWindow ()
{
    for (QWidget *w : QApplication::topLevelWidgets())
        if (qobject_cast<QMainWindow *>(w))
            return w;
    return nullptr;
}

bool isExtraWindow (QWidget *w)
{
    if (!w->isWindow() || w == mainWindow())
        return false;
    const Qt::WindowType t = w->windowType();
    return t == Qt::Window || t == Qt::Dialog;
}

// Menu diagnostics: what opened and closed when, and what the workaround
// below did. F12 copies them to the clipboard (DeX keyboard), to find out
// why a menu stays invisible on a device the emulator cannot imitate.
QElapsedTimer diagClock;
QStringList diagLines;

void diag (const QString &line)
{
    if (!diagClock.isValid())
        diagClock.start();
    diagLines << QString("%1 %2").arg(diagClock.elapsed(), 7).arg(line);
    while (diagLines.size() > 300)
        diagLines.removeFirst();
}

QString name (QWidget *w)
{
    if (QMenu *m = qobject_cast<QMenu *>(w))
        return "menu '" + m->title().remove('&') + "'";
    return QString(w->metaObject()->className()) + " '" + w->objectName() + "'";
}

class WindowHandling : public QObject
{
    QElapsedTimer popupHidden;
    bool reopening = false;
public:
    bool eventFilter (QObject *o, QEvent *e) override
    {
        if (!o->isWidgetType())
            return false;
        QWidget *w = static_cast<QWidget *>(o);
        if (w->isWindow() && w->windowType() == Qt::Popup
                && (e->type() == QEvent::Show || e->type() == QEvent::Hide))
            diag(QString("%1 %2 visible=%3 %4,%5 %6x%7 since-hide=%8%9")
                     .arg(e->type() == QEvent::Show ? "show" : "hide").arg(name(w))
                     .arg(w->isVisible()).arg(w->x()).arg(w->y()).arg(w->width()).arg(w->height())
                     .arg(popupHidden.isValid() ? popupHidden.elapsed() : -1)
                     .arg(reopening ? " (reopening)" : ""));
        else if (qobject_cast<QMenuBar *>(w)
                 && (e->type() == QEvent::MouseButtonPress || e->type() == QEvent::MouseButtonRelease)) {
            const QMouseEvent *me = static_cast<QMouseEvent *>(e);
            diag(QString("menubar %1 at %2,%3 buttons=%4 source=%5")
                     .arg(e->type() == QEvent::MouseButtonPress ? "press" : "release")
                     .arg(me->position().x()).arg(me->position().y())
                     .arg(int(me->buttons())).arg(int(me->source())));
        }
        else if (e->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(e)->key() == Qt::Key_F12
                 && !static_cast<QKeyEvent *>(e)->isAutoRepeat()) {
            QGuiApplication::clipboard()->setText(diagLines.join('\n'));
            QMessageBox::information(mainWindow(), "XyGrib",
                QString("Menu diagnostics copied to the clipboard (%1 lines).").arg(diagLines.size()));
            return true;
        }
        if (e->type() == QEvent::Hide && w->isWindow() && w->windowType() == Qt::Popup) {
            popupHidden.start();
        }
        else if (e->type() == QEvent::Show && !reopening && qobject_cast<QMenu *>(w)
                 && popupHidden.isValid() && popupHidden.elapsed() < 120) {
            // A menu opened while another one closes (moving along the menu
            // bar) is shown but never drawn: Android does not put up the new
            // popup's surface. Reopening it a moment later works. (120 ms:
            // below the 150 ms delay, so the reopening cannot trigger this.)
            QMenu *menu = static_cast<QMenu *>(w);
            QAction *act = menu->menuAction();
            QWidget *main = mainWindow();
            QMenuBar *bar = main ? main->findChild<QMenuBar *>() : nullptr;
            diag(QString("workaround: %1 opened %2 ms after a menu closed -> reopen in 150 ms")
                     .arg(name(menu)).arg(popupHidden.elapsed()));
            if (bar && bar->actions().contains(act)) {
                QPointer<QMenu> pm(menu);
                QPointer<QMenuBar> pbar(bar);
                QTimer::singleShot(0, menu, [pm]() { if (pm) pm->hide(); });
                QTimer::singleShot(150, bar, [this, pbar, act]() {
                    if (!pbar || !pbar->actions().contains(act))
                        return;
                    diag("workaround: reopening");
                    reopening = true;
                    pbar->setActiveAction(act);
                    reopening = false;
                });
            }
        }
        else if (e->type() == QEvent::Show && isExtraWindow(w) && !w->isModal()) {
            QPointer<QWidget> pw(w);
            QTimer::singleShot(0, w, [pw]() {
                QWidget *main = mainWindow();
                if (pw && main)
                    pw->setGeometry(main->geometry());
            });
        }
        else if (e->type() == QEvent::LayoutRequest && isExtraWindow(w) && w->isVisible()) {
            // A window whose contents change size after it opened (server
            // status: the answer comes later) keeps showing its old size on
            // Android until something repaints it (seen: hovering a button).
            // Repaint it once the layout has applied the new size.
            QPointer<QWidget> pw(w);
            QTimer::singleShot(0, w, [pw]() {
                if (pw)
                    pw->update();
            });
        }
        else if (e->type() == QEvent::KeyPress
                 && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Back) {
            QWidget *top = w->window();
            if (isExtraWindow(top)) {
                top->close();
                return true;
            }
        }
        return false;
    }
};
}

void AndroidIntegration::installWindowHandling ()
{
    qApp->installEventFilter(new WindowHandling);
}

#else

void AndroidIntegration::prepareData () {}
QString AndroidIntegration::localCopy (const QString &path) { return path; }
void AndroidIntegration::installWindowHandling () {}

#endif
