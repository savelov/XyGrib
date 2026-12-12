/**********************************************************************
XyGrib: meteorological GRIB file viewer
Copyright (C) 2008-2012 - Jacques Zaninetti - http://www.zygrib.org

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program.  If not, see <http://www.gnu.org/licenses/>.
***********************************************************************/

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QFileInfo>
#include <QDateTime>
#include <QStandardPaths>
#include <QStringList>
#include <QTimer>
#include <QPushButton>
#include <QLineEdit>
#include <QFileDialog>
#include <QCheckBox>
#include <QMenuBar>
#include <QMenu>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QWindow>
#include "DialogBoxBase.h"
#include "WaylandDialogs.h"
#include "SelfTest.h"
#include <QIcon>
#include <QTranslator>
#include <QTime>
#include <QMessageBox>
#include <QImageWriter>
#ifdef Q_OS_UNIX
#include <utime.h>
#endif

#include "MainWindow.h"
#include "Settings.h"
#include "Version.h"
#include "Font.h"
#include "Util.h"
#include "DataMeteoAbstract.h"
#include "ColorScale.h"

#include "Stylesheet.h"

//===========================================================

// Desktop integration of the AppImage: a launcher in the user's menu, so
// GNOME shows XyGrib's name and icon for its window (app id
// org.opengribs.XyGrib, from the organisation domain) and it can be started
// and pinned from the dock. Written only when it is missing or points at
// another file (the AppImage was moved or replaced), not on every start.
// Exec= argument for path, or empty if path has characters that need the
// desktop entry's double escaping (", `, $, \), which we do not attempt.
static QString desktopExecQuote(const QString &path)
{
    for (QChar c : QStringLiteral("\"`$\\"))
        if (path.contains(c))
            return QString();
    QString q = path;
    q.replace("%", "%%");
    return "\"" + q + "\"";
}

static void integrateAppImage()
{
    const QString appimage = qEnvironmentVariable("APPIMAGE");
    const QString appdir = qEnvironmentVariable("APPDIR");
    if (appimage.isEmpty() || appdir.isEmpty())
        return;
    const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    const QString apps = data + "/applications";
    const QString target = apps + "/org.opengribs.XyGrib.desktop";
    const QString quoted = desktopExecQuote(appimage);
    if (quoted.isEmpty())
        return;
    const QString execLine = "Exec=" + quoted + " %f";

    const QString icons = data + "/icons/hicolor";
    const QStringList sizes = {"32x32", "48x48", "64x64", "128x128", "256x256"};
    bool iconsPresent = true;
    for (const QString &size : sizes)
        iconsPresent = iconsPresent && QFile::exists(icons + "/" + size + "/apps/xygrib-sun.png");

    // GNOME Shell (like GTK) rescans an icon theme folder only when the
    // folder's own modification time changes, not when files are added to
    // its size subfolders. If hicolor already existed when the icons were
    // copied (it usually does), the running shell never sees them and the
    // dock shows a generic icon. Touch it whenever our icons are newer.
    auto refreshIconTheme = [&icons]() {
#ifdef Q_OS_UNIX
        ::utime(QFile::encodeName(icons).constData(), nullptr);
#endif
    };

    QFile current(target);
    if (iconsPresent && current.open(QIODevice::ReadOnly)
            && QString::fromUtf8(current.readAll()).split('\n').contains(execLine)) {
        const QDateTime iconTime = QFileInfo(icons + "/48x48/apps/xygrib-sun.png").lastModified();
        if (QFileInfo(icons).lastModified() < iconTime)
            refreshIconTheme();
        return;                                 // launcher up to date
    }
    current.close();

    QFile tmpl(appdir + "/usr/share/applications/org.opengribs.XyGrib.desktop");
    if (!tmpl.open(QIODevice::ReadOnly))
        return;
    QStringList out;
    for (const QString &line : QString::fromUtf8(tmpl.readAll()).split('\n')) {
        if (line.startsWith("Exec=") || line.startsWith("TryExec=")
                || line.startsWith("StartupWMClass="))
            continue;
        out << line;
        if (line == "[Desktop Entry]")
            out << execLine << "TryExec=" + appimage
                << "StartupWMClass=org.opengribs.XyGrib";
    }
    QDir().mkpath(apps);
    QSaveFile f(target);
    if (!f.open(QIODevice::WriteOnly))
        return;
    f.write(out.join('\n').toUtf8());
    if (!f.commit())
        return;

    // Icons for Icon=xygrib-sun
    for (const QString &size : sizes) {
        const QString dir = icons + "/" + size + "/apps";
        QDir().mkpath(dir);
        QFile::remove(dir + "/xygrib-sun.png");
        QFile::copy(appdir + "/usr/share/icons/hicolor/" + size + "/apps/xygrib.png",
                    dir + "/xygrib-sun.png");
    }
    // Also makes GNOME ignore an icon cache that earlier test builds left in
    // hicolor (gtk-update-icon-cache), which would hide the new icons.
    refreshIconTheme();
    // Earlier test builds left a launcher that cannot start (Exec=XyGrib).
    QFile old(apps + "/xygrib.desktop");
    if (old.open(QIODevice::ReadOnly)
            && QString::fromUtf8(old.readAll()).split('\n').contains("Exec=XyGrib")) {
        old.close();
        old.remove();
    }
}


int main (int argc, char *argv[])
{
    bool checkWaylandDialog = false;
    bool checkMenuKeys = false;
    QString selfTestDir, selfTestGrib;
    // Silence a harmless Qt Wayland warning that fires when several
    // top-level surfaces compete for text-input focus.
    if (qEnvironmentVariableIsEmpty("QT_LOGGING_RULES"))
        qputenv("QT_LOGGING_RULES", "qt.qpa.wayland.textinput=false");
    QApplication app(argc, argv);
    // Movable modal dialogs on Wayland (see WaylandDialogs.h)
    WaylandDialogs::install();
    // Lets GNOME/Wayland match the window to the desktop file so the
    // dock uses the Icon= entry instead of the tiny window icon. In the
    // AppImage the app id comes from the organisation domain instead
    // (org.opengribs.XyGrib), matching the launcher integrateAppImage()
    // writes; setting a desktop file name there was reported to make the
    // portal registration fail ("Connection already associated with an
    // application ID").
    if (qEnvironmentVariableIsEmpty("APPIMAGE"))
        app.setDesktopFileName("xygrib");
    else
        integrateAppImage();
    // Application-wide icon (sun, same as Windows/macOS). The window
    // icon is set later; this covers the taskbar before the window exists.
    {
        QIcon appIcon;
        appIcon.addFile(Util::pathImg("xyGrib_sun.png"));
        appIcon.addFile(Util::pathImg("xyGrib_128.png"));
        appIcon.addFile(Util::pathImg("xyGrib_256.png"));
        app.setWindowIcon(appIcon);
    }

    bool foundAppData;

    QCoreApplication::setOrganizationName("openGribs");
    QCoreApplication::setOrganizationDomain("opengribs.org");
    QCoreApplication::setApplicationName("XyGrib");

    Util::setSetting("AppVersion", Version::getCompleteName());


#ifdef Q_OS_MACOS
    // Qt6 dropped QSysInfo::MacintoshVersion / MV_10_*. The original
    // check applied the Mavericks font workaround on macOS 10.9+.
    // Qt6 only supports modern macOS, so always apply it.
    // https://bugreports.qt-project.org/browse/QTBUG-32789
    QFont::insertSubstitution(".Lucida Grande UI", "Lucida Grande");
    // fix the "currentPath bug" in Mac OS X 10.9 (mavericks) 
    QDir::setCurrent (QDir::cleanPath(QCoreApplication::applicationDirPath()+"/../../.."));
#endif

	// Remove warning:
	// qt.network.ssl: QSslSocket: cannot resolve SSLv2_client_method
	QLoggingCategory::setFilterRules("qt.network.ssl.warning=false");

	//----------------------------------------------------------
    // Find/initialize application settings files
    //----------------------------------------------------------
	Settings::initializeSettingsDir();
	Settings::initializeGribFilesDir();

    //----------------------------------------------------------
    // Find application data files
    //----------------------------------------------------------
    foundAppData = Settings::findAppDataDir();

   //----------------------------------------------------------
    // Fonts
    //----------------------------------------------------------
	Font::loadAllFonts();

	//----------------------------------------------------------
    // Load language
    //----------------------------------------------------------
    QTranslator trXygrib;
    QTranslator trSystem;

    // A. Degwerth [Cassidian]: added new parsing of command line options
    // added new Command line option "-Ini:<key>=<value>" to make it possible to replace
    // ini-entries via the command line.
    // e.g. zygrip.exe -Ini:appLanguage=ar starts zygrib always with the arabic UI
    bool openLatestGribFile = true;
	bool shiftsWindow = false;
    //--
    // check if we have commandline arguments which should replace some INI settings
    //--
    QStringList cmdLineArgs = QApplication::arguments();
    
    foreach(QString str, cmdLineArgs)
    {
		//qDebug() << "CommandLineArg: " << str;
		if (str.startsWith("-Ini:", Qt::CaseInsensitive))
		{
			// replace all "
			str.remove("\"");
			str.remove("-Ini:", Qt::CaseInsensitive);

			QStringList kv = str.split("=");
			if (kv.size() == 2)
			{
				// put the values into the ini
				Util::setSetting(kv[0].trimmed(),kv[1].trimmed());
				//qDebug() << "Overwrite INI:" << kv[0].trimmed() << "=" << kv[1].trimmed();
			}
		}
		else if (str == "-n")
		{
			openLatestGribFile = false;
		}
		else if (str == "-sw")
		{
			shiftsWindow = true;
		}
		else if (str == "-exit")
		{
			// Quit as soon as the event loop starts. Used by the Valgrind
			// CI job so it sees a full construct/destroy cycle.
			QTimer::singleShot(0, &app, &QApplication::quit);
		}
		else if (str.startsWith("-selftest:"))
		{
			// -selftest:<output dir> -selftest-grib:<file>: see SelfTest.h
			selfTestDir = str.mid(QString("-selftest:").size());
			openLatestGribFile = false;
		}
		else if (str.startsWith("-selftest-grib:"))
		{
			selfTestGrib = str.mid(QString("-selftest-grib:").size());
		}
		else if (str == "-check-menu-keys")
		{
			// CI check: opens the first menu and logs which menus show
			// while the compositor sends arrow keys (GNOME probe).
			checkMenuKeys = true;
		}
		else if (str == "-check-wayland-dialog")
		{
			// CI check of WaylandDialogs: a modal dialog (exec) stays a
			// transient child of the main window, is shown to the compositor
			// as non-modal (so GNOME does not attach it and it can be
			// dragged), and input to the main window is blocked meanwhile.
			// The dialog stays open for a few seconds so a compositor-side
			// test can try to move it.
			checkWaylandDialog = true;
		}
    }

    QString lang = Util::getSetting("appLanguage", "").toString();
    if (lang == "") {
		//----------------------------------------------------------
        // first call of XyGrib : choice language
		//----------------------------------------------------------
        DialogChooseLang langChooser (nullptr, "");
		langChooser.exec ();
        lang = langChooser.getLanguage();
        Util::setSetting("appLanguage", lang);
    }

    //-----------------------------------------------
    // Set language
    //-----------------------------------------------
    if (lang == "fr") {
        QLocale::setDefault(QLocale("fr_FR"));
        trSystem.load( QString("qt_fr"), QLibraryInfo::location(QLibraryInfo::TranslationsPath));
        trXygrib.load( Util::pathTr(lang));
        QApplication::installTranslator(&trXygrib);
        QApplication::installTranslator(&trSystem);
    }
    else if (lang == "fi") {
        QLocale::setDefault(QLocale("fi_FI"));
        trSystem.load( QString("qt_fi"), QLibraryInfo::location(QLibraryInfo::TranslationsPath));
        trXygrib.load( Util::pathTr(lang));
        QApplication::installTranslator(&trXygrib);
        QApplication::installTranslator(&trSystem);
    }
    else if (lang == "de") {
        QLocale::setDefault(QLocale("de_DE"));
        trSystem.load( QString("qt_de"), QLibraryInfo::location(QLibraryInfo::TranslationsPath));
        trXygrib.load( Util::pathTr(lang));
        QApplication::installTranslator(&trXygrib);
        QApplication::installTranslator(&trSystem);
    }
    else if (lang == "ru") {
        QLocale::setDefault(QLocale("ru_RU"));
        trSystem.load( QString("qt_ru"), QLibraryInfo::location(QLibraryInfo::TranslationsPath));
        trXygrib.load( Util::pathTr(lang));
        QApplication::installTranslator(&trXygrib);
        QApplication::installTranslator(&trSystem);
    }
    else if (lang == "pl") {
        QLocale::setDefault(QLocale("pl_PL"));
        trSystem.load( QString("qt_pl"), QLibraryInfo::location(QLibraryInfo::TranslationsPath));
        trXygrib.load( Util::pathTr(lang));
        QApplication::installTranslator(&trXygrib);
        QApplication::installTranslator(&trSystem);
    }
    else if (lang == "pt") {
        QLocale::setDefault(QLocale("pt_PT"));
        trSystem.load( QString("qt_pt"), QLibraryInfo::location(QLibraryInfo::TranslationsPath));
        trXygrib.load( Util::pathTr(lang));
        QApplication::installTranslator(&trXygrib);
        QApplication::installTranslator(&trSystem);
    }
    else if (lang == "es") {
        QLocale::setDefault(QLocale("es_ES"));
        trSystem.load( QString("qt_es"), QLibraryInfo::location(QLibraryInfo::TranslationsPath));
        trXygrib.load( Util::pathTr(lang));
        QApplication::installTranslator(&trXygrib);
        QApplication::installTranslator(&trSystem);
    }
    else if (lang == "it") {
        QLocale::setDefault(QLocale("it_IT"));
        trSystem.load( QString("qt_it"), QLibraryInfo::location(QLibraryInfo::TranslationsPath));
        trXygrib.load( Util::pathTr(lang));
        QApplication::installTranslator(&trXygrib);
        QApplication::installTranslator(&trSystem);
    }
    else if (lang == "nl") {
        QLocale::setDefault(QLocale("nl_NL"));
        trSystem.load( QString("qt_nl"), QLibraryInfo::location(QLibraryInfo::TranslationsPath));
        trXygrib.load( Util::pathTr(lang));
        QApplication::installTranslator(&trXygrib);
        QApplication::installTranslator(&trSystem);
    }
    else if (lang == "cz") {
        QLocale::setDefault(QLocale("cz_CZ"));
        trSystem.load( QString("qt_cz"), QLibraryInfo::location(QLibraryInfo::TranslationsPath));
        trXygrib.load( Util::pathTr(lang));
        QApplication::installTranslator(&trXygrib);
        QApplication::installTranslator(&trSystem);
    }
    // A. Degwerth [Cassidian] added Arabic language support
    else if (lang == "ar") {
        QLocale::setDefault(QLocale("ar_AR"));
        trSystem.load( QString("qt_ar"), QLibraryInfo::location(QLibraryInfo::TranslationsPath));
        trXygrib.load( Util::pathTr(lang));
        QApplication::installTranslator(&trXygrib);
        QApplication::installTranslator(&trSystem);
    }
    else if (lang == "gr") {
        QLocale::setDefault(QLocale("gr_GR"));
        trSystem.load( QString("qt_gr"), QLibraryInfo::location(QLibraryInfo::TranslationsPath));
        trXygrib.load( Util::pathTr(lang));
        QApplication::installTranslator(&trXygrib);
        QApplication::installTranslator(&trSystem);
    }
    else if (lang == "he") {
        QLocale::setDefault(QLocale("he_IL"));
        trSystem.load( QString("qt_he"), QLibraryInfo::location(QLibraryInfo::TranslationsPath));
        trXygrib.load( Util::pathTr(lang));
        QApplication::installTranslator(&trXygrib);
        QApplication::installTranslator(&trSystem);
    }
    else if (lang == "cn") {
        QLocale::setDefault(QLocale("zh_CN"));
        trSystem.load( QString("qt_cn"), QLibraryInfo::location(QLibraryInfo::TranslationsPath));
        trXygrib.load( Util::pathTr(lang));
        QApplication::installTranslator(&trXygrib);
        QApplication::installTranslator(&trSystem);
    }
    else { 	// e=English = default
        QLocale::setDefault(QLocale("en_US"));
    }
    //-----------------------------------------------
	// Set layout orientation
    //-----------------------------------------------
    if (lang == "ar" ) {
        QApplication::setLayoutDirection (Qt::RightToLeft);
	}
	else {
        QApplication::setLayoutDirection (Qt::LeftToRight);
	}

    //====================================================
    // Open main window
    //====================================================
	Util::setApplicationProxy ();

	MainWindow *win = new MainWindow (800, 600);
	assert (win);
	//-----------------------------------------------------
	if (shiftsWindow) {
		QRect rsz = QGuiApplication::primaryScreen()->availableGeometry ();
		int ws = rsz.width ();
		int hs = rsz.height ();
		int x = win->x ();
		int y = win->y ();
		int w = win->width ();
		int h = win->height ();
		int d = 20;
		if (x+w+d < ws)
			x += d;
		else
			x = 0;
		if (y+h+d < hs)
			y += d;
		else
			y = 0;
		win->move (x, y);
	}
	//---------------------
    // dark skin?
    if (Util::getSetting("showDarkSkin", true).toBool()){
        // As in the Qt 5 version: menus for the whole application, the rest
        // for the main window and its children (dialogs keep the main window
        // as parent). On the application it would also restyle every QLabel
        // (a QFrame) in the meteotable cells with the grey background.
        QString sheet = styleSheetDef;
        sheet.replace("%CHECKMARK%", ":/img/checkmark.png");    // built in
        app.setStyleSheet(menuStyleSheetDef);
        win->setStyleSheet(sheet);
    }
    win->show();
    //-------------------------------------------------------------------
    // Open file (command line parameter or last open)
    //-------------------------------------------------------------------
    // A. Degwerth [Cassidian] short modifications because the command line is parsed above
	if (openLatestGribFile) {
		QString filename = "";

		if (cmdLineArgs.size() > 1) {
			// find the last argument without "-"
			for(int i = 1; i < cmdLineArgs.size(); i++)
			{
				QString arg = cmdLineArgs[i];
				//qDebug() << "CommandLineArg: " << str;
				if (! arg.startsWith("-"))
				{
					filename = arg;
				}
			}
			if(! QFile::exists(filename)) {
				filename = "";
			}
		}
		
		if (filename == "") {
			filename = Util::getSetting("gribFileName", "").toString();
		}
		if (QFile::exists(filename))
		{
			win->openMeteoDataFile (filename);
		}

	}
    //====================================================
    // TODO implement manual selection of data folder if appData not found
    if ( ! foundAppData ){
        // implement folder selection dialog via mainwindow method
    }


    if (!selfTestDir.isEmpty()) {
        QTimer::singleShot(1000, win, [win, selfTestDir, selfTestGrib]() {
            SelfTest test(win, selfTestDir, selfTestGrib);
            QApplication::exit(test.run());
        });
    }

    if (checkMenuKeys) {
        // Log which menus open while the compositor sends Down Right Right
        // Left: the first Down (a real key press, so a valid serial for the
        // popup grab) opens the first menu, as a click on it would.
        struct MenuKeyCheck : QObject {
            QMenuBar *bar = nullptr;
            bool opened = false;
            bool eventFilter(QObject *o, QEvent *e) override {
                if (!opened && bar && e->type() == QEvent::KeyPress && o->isWidgetType()
                        && static_cast<QKeyEvent *>(e)->key() == Qt::Key_Down) {
                    opened = true;
                    bar->setActiveAction(bar->actions().value(0));
                    return true;
                }
                return false;
            }
        };
        static MenuKeyCheck menuKeyCheck;
        QTimer::singleShot(1000, win, [win]() {
            QMenuBar *bar = win->findChild<QMenuBar *>();
            menuKeyCheck.bar = bar;
            for (QMenu *m : win->findChildren<QMenu *>()) {
                if (!bar->actions().contains(m->menuAction()))
                    continue;
                QObject::connect(m, &QMenu::aboutToShow, m, [m]() {
                    fprintf(stderr, "menu-check: shown \"%s\"\n", qPrintable(m->title()));
                    fflush(stderr);
                });
                QObject::connect(m, &QMenu::aboutToHide, m, [m]() {
                    fprintf(stderr, "menu-check: hidden \"%s\"\n", qPrintable(m->title()));
                    fflush(stderr);
                });
            }
            qApp->installEventFilter(&menuKeyCheck);
        });
        QTimer::singleShot(14000, win, []() { QApplication::quit(); });
    }

    if (checkWaylandDialog) {
        QTimer::singleShot(500, win, [win]() {
            DialogBoxBase dlg(win);
            dlg.setWindowTitle("wayland-check");
            dlg.resize(320, 200);
            QPushButton *button = new QPushButton("click me", &dlg);
            button->setGeometry(40, 40, 200, 60);
            QCheckBox *check = new QCheckBox("check me", &dlg);
            check->setGeometry(40, 120, 200, 30);
            QTimer::singleShot(1000, &dlg, [&dlg, win, button, check]() {
                QWindow *w = dlg.windowHandle();
                WaylandDialogs *wd = WaylandDialogs::instance();
                const bool transient = w && w->transientParent() == win->windowHandle();
                const bool nonModal = w && w->modality() == Qt::NonModal;
                const bool blocking = wd && wd->modalDialog() == &dlg
                                      && wd->blocks(win) && !wd->blocks(&dlg);
                // A click delivered the way the compositor's is, through the
                // platform windows: it must reach the dialog's button, and
                // must not reach the main window behind it.
                auto click = [](QWindow *target, QPointF pos) {
                    QMouseEvent press(QEvent::MouseButtonPress, pos, target->mapToGlobal(pos),
                                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                    QMouseEvent release(QEvent::MouseButtonRelease, pos, target->mapToGlobal(pos),
                                        Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                    QCoreApplication::sendEvent(target, &press);
                    QCoreApplication::sendEvent(target, &release);
                };
                int dialogClicks = 0, mainPresses = 0;
                QObject::connect(button, &QPushButton::clicked, [&dialogClicks]() { dialogClicks++; });
                struct PressCounter : QObject {
                    int *n;
                    explicit PressCounter(int *c) : n(c) {}
                    bool eventFilter(QObject *, QEvent *e) override {
                        if (e->type() == QEvent::MouseButtonPress) (*n)++;
                        return false;
                    }
                } counter(&mainPresses);
                QWidget *behind = win->childAt(win->width() / 2, win->height() / 2);
                if (!behind) behind = win;
                behind->installEventFilter(&counter);
                if (w) {
                    click(w, QPointF(button->geometry().center()));
                    // the indicator, at the left of the checkbox
                    click(w, QPointF(check->geometry().left() + 8, check->geometry().center().y()));
                }
                if (win->windowHandle())
                    click(win->windowHandle(), QPointF(behind->mapTo(win, behind->rect().center())));
                behind->removeEventFilter(&counter);
                const bool checkmark = QFile::exists(":/img/checkmark.png");
                const bool input = dialogClicks == 1 && mainPresses == 0 && check->isChecked();
                fprintf(stderr, "wayland-dialog-check: transient=%d compositor-modal=%d input-blocked=%d "
                                "dialog-click=%d checkbox-checked=%d checkmark-image=%d main-window-presses=%d: %s\n",
                        transient, !nonModal, blocking, dialogClicks, check->isChecked(), checkmark, mainPresses,
                        transient && nonModal && blocking && input && checkmark ? "OK" : "FAIL");
                fflush(stderr);
            });
            // The save dialog as DialogLoadGRIB opens it, from inside its own
            // modal dialog: parentless, a suggested name, files that make the
            // completion popup appear while typing. Type a new name and Enter.
            QTimer::singleShot(2500, &dlg, [&dlg]() {
                const QString dir = QDir::tempPath() + "/xygrib-check-save";
                QDir().mkpath(dir);
                for (const char *f : {"typed_1.grb2", "typed_2.grb2", "typed_3.grb2"}) {
                    QFile file(dir + "/" + f);
                    file.open(QIODevice::WriteOnly);
                }
                QString prefilled = "?", typedText = "?";
                int popups = 0;
                QTimer::singleShot(1500, &dlg, [&prefilled, &typedText, &popups]() {
                    QFileDialog *fd = nullptr;
                    for (QWidget *w : QApplication::topLevelWidgets())
                        if (auto *f = qobject_cast<QFileDialog *>(w); f && f->isVisible())
                            fd = f;
                    QLineEdit *edit = fd ? fd->findChild<QLineEdit *>("fileNameEdit") : nullptr;
                    if (!fd || !edit || !fd->windowHandle()) {
                        fprintf(stderr, "wayland-save-check: no file dialog\n");
                        if (fd) fd->reject();
                        return;
                    }
                    prefilled = edit->text();
                    edit->setFocus();
                    edit->selectAll();
                    QWindow *w = fd->windowHandle();
                    auto key = [w](int k, const QString &text) {
                        QKeyEvent press(QEvent::KeyPress, k, Qt::NoModifier, text);
                        QKeyEvent release(QEvent::KeyRelease, k, Qt::NoModifier, text);
                        QCoreApplication::sendEvent(w, &press);
                        QCoreApplication::sendEvent(w, &release);
                        QCoreApplication::processEvents();
                    };
                    for (QChar c : QString("typed_new.grb2")) {
                        key(c.isLetter() ? Qt::Key_A + (c.toLower().unicode() - 'a')
                                         : c.unicode(), QString(c));
                        for (QWidget *t : QApplication::topLevelWidgets())
                            if (t->isVisible() && t->windowType() == Qt::Popup)
                                popups++;
                    }
                    typedText = edit->text();
                    // Enter closes the completion popup if one is open, then saves
                    key(Qt::Key_Return, "\r");
                    if (fd->isVisible())
                        key(Qt::Key_Return, "\r");
                });
                const QString result = QFileDialog::getSaveFileName(
                        nullptr, "Save GRIB file", dir + "/suggested.grb2", QString(),
                        nullptr, QFileDialog::DontUseNativeDialog);
                const bool ok = prefilled == "suggested.grb2" && typedText == "typed_new.grb2"
                                && result.endsWith("/typed_new.grb2");
                fprintf(stderr, "wayland-save-check: prefilled=\"%s\" typed=\"%s\" popups-seen=%d "
                                "result=\"%s\": %s\n", qPrintable(prefilled), qPrintable(typedText),
                        popups, qPrintable(result), ok ? "OK" : "FAIL");
                fflush(stderr);
                dlg.accept();
            });
            QTimer::singleShot(30000, &dlg, &QDialog::accept);
            dlg.exec();
            fprintf(stderr, "wayland-dialog-check: dialog closed, input-blocked=%d\n",
                    WaylandDialogs::instance() && WaylandDialogs::instance()->blocks(win));
            QApplication::quit();
        });
    }

    // Check for a new version once the window is up and idle (the lookup
    // runs off the main thread, see MainWindow::slotCheckForUpdates).
    // (not in the self-test: a "new version" message box would wait for a click)
    if (selfTestDir.isEmpty())
        QTimer::singleShot(1500, win, [win]() { win->checkUpdates(); });

    return QApplication::exec();
}
