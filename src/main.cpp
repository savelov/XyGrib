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
#include <QProcess>
#include <QStringList>
#include <QTimer>
#include <QElapsedTimer>
#include <QWindow>
#include "DialogBoxBase.h"
#include <QIcon>
#include <QTranslator>
#include <QTime>
#include <QMessageBox>
#include <QImageWriter>

#include "MainWindow.h"
#include "Settings.h"
#include "Version.h"
#include "Font.h"
#include "Util.h"
#include "DataMeteoAbstract.h"
#include "ColorScale.h"

#include "Stylesheet.h"

//===========================================================

// Copy the AppImage desktop file and sun icon into the user directories so
// GNOME uses the current icon. A previous run may have left the old
// wind-barb icon there; the dock keeps using it until it is replaced.
static void installAppImageIcon()
{
    const QString appdir = qEnvironmentVariable("APPDIR");
    if (appdir.isEmpty())
        return;
    const QString home = QDir::homePath();
    const QString apps = home + "/.local/share/applications";
    QDir().mkpath(apps);
    QFile::remove(apps + "/xygrib.desktop");
    QFile::copy(appdir + "/usr/share/applications/org.opengribs.XyGrib.desktop",
                 apps + "/org.opengribs.XyGrib.desktop");
    const QStringList sizes = {"32x32","48x48","64x64","128x128","256x256"};
    for (const QString &s : sizes) {
        const QString dir = home + "/.local/share/icons/hicolor/" + s + "/apps";
        QDir().mkpath(dir);
        const QString src = appdir + "/usr/share/icons/hicolor/" + s + "/apps/xygrib.png";
        const QString dst = dir + "/xygrib.png";
        QFile::remove(dst);
        QFile::copy(src, dst);
        QFile::remove(dir + "/xygrib-sun.png");
        QFile::copy(src, dir + "/xygrib-sun.png");
    }
    // Refresh the icon cache in the background. A synchronous call here
    // stalled startup and the compositor showed a busy cursor.
    QProcess::startDetached("gtk-update-icon-cache",
                            {"-f", "-t", home + "/.local/share/icons/hicolor"});
}


// Startup timing. The Wayland compositor shows a busy cursor while the
// main thread is blocked; these markers show which stage takes the time.
static QElapsedTimer gStartupTimer;
static void stage(const char *name)
{
    fprintf(stderr, "[startup] %lld ms  %s\n",
            (long long) gStartupTimer.elapsed(), name);
    fflush(stderr);
}

int main (int argc, char *argv[])
{
    gStartupTimer.start();
    stage("main");
    // Silence a harmless Qt Wayland warning that fires when several
    // top-level surfaces compete for text-input focus.
    if (qEnvironmentVariableIsEmpty("QT_LOGGING_RULES"))
        qputenv("QT_LOGGING_RULES", "qt.qpa.wayland.textinput=false");
    QApplication app(argc, argv);
    // Lets GNOME/Wayland match the window to the desktop file so the
    // dock uses the Icon= entry instead of the tiny window icon.
    // Skip it inside an AppImage: the runtime already registered the
    // desktop file, and a second registration fails with
    // "Connection already associated with an application ID". That
    // portal call blocks for its timeout (~15s) and the compositor
    // shows a busy cursor the whole time.
    if (qEnvironmentVariableIsEmpty("APPIMAGE"))
        app.setDesktopFileName("xygrib");
    else
        installAppImageIcon();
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
	stage("fonts");
	Font::loadAllFonts();
	stage("fonts done");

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
		else if (str == "-check-wayland-dialog")
		{
			// CI check: a dialog on Wayland must be a top-level window with
			// no transient parent, otherwise GNOME will not let it be dragged.
			QTimer::singleShot(0, &app, []() {
				DialogBoxBase dlg(nullptr);
				dlg.setWindowTitle("wayland-check");
				dlg.show();
				QWindow *w = dlg.windowHandle();
				const bool top = w && w->transientParent() == nullptr
					&& (dlg.windowFlags() & Qt::Window);
				fprintf(stderr, "wayland-dialog-check: %s\n", top ? "OK" : "FAIL");
				QApplication::exit(top ? 0 : 1);
			});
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
	stage("proxy");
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
        // On the application, not just the window: Wayland dialogs are
        // top-level and would not inherit a window stylesheet, so their
        // checkboxes stayed unstyled.
        QString sheet = menuStyleSheetDef + styleSheetDef;
        sheet.replace("%CHECKMARK%", Util::pathImg("checkmark.png"));
        app.setStyleSheet(sheet);
    }
    stage("show");
    win->show();
    stage("shown");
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
			stage("open file");
			win->openMeteoDataFile (filename);
			stage("file opened");
		}

	}
    //====================================================
    // TODO implement manual selection of data folder if appData not found
    if ( ! foundAppData ){
        // implement folder selection dialog via mainwindow method
    }


    // The window is shown before exec(), so the shell never gets the
    // "startup complete" signal and keeps the busy cursor until its own
    // timeout. Once the loop runs, raise the window (which completes the
    // startup notification) and clear any stuck cursor.
    QTimer::singleShot(0, win, [win]() {
        win->raise();
        win->activateWindow();
        while (QApplication::overrideCursor())
            QApplication::restoreOverrideCursor();
        // Leave a real cursor set. unsetCursor() means "no preference",
        // and GNOME then keeps its startup busy cursor for its own
        // timeout (~10s) even though the app is idle. An explicit arrow
        // gives it a cursor to show instead.
        win->setCursor(Qt::ArrowCursor);
        stage("ready");
    });
    // Heartbeat: if these appear while the cursor spins, the app is idle
    // and the busy cursor is the compositor's, not a blocked main thread.
    for (int s : {1, 2, 4, 8})
        QTimer::singleShot(s * 1000, [s]() {
            char buf[16];
            snprintf(buf, sizeof buf, "beat %ds", s);
            stage(buf);
        });

    // Defer the version check until the window is up and idle. Doing it
    // before exec() meant a slow DNS blocked the first frames and the
    // compositor showed a busy cursor for the whole resolver timeout.
    stage("exec");
    // Automatic version check disabled while we isolate the startup busy
    // cursor. The manual check in the Help menu still works.
    // QTimer::singleShot(1500, win, [win]() { win->checkUpdates(); });

    return QApplication::exec();
}
