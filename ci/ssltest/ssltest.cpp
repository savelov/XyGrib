// Checks HTTPS from inside a packaged XyGrib: run it from the bundle folder
// (so it loads the bundled Qt and libraries) with a minimal PATH.
// Prints the OpenSSL Qt was built for and the one it loaded, then fetches a
// page from DWD's open-data server. Exit code 0 only if TLS works.
#include <QCoreApplication>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QSslSocket>
#include <QTimer>
#include <cstdio>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    std::printf("supportsSsl: %d\n", QSslSocket::supportsSsl() ? 1 : 0);
    std::printf("built for:   %s\n", qPrintable(QSslSocket::sslLibraryBuildVersionString()));
    std::printf("loaded:      %s\n", qPrintable(QSslSocket::sslLibraryVersionString()));
    QNetworkAccessManager nam;
    QUrl url(argc > 1 ? argv[1] : "https://opendata.dwd.de/weather/nwp/");
    QNetworkReply *r = nam.get(QNetworkRequest(url));
    int rc = 1;
    QObject::connect(r, &QNetworkReply::finished, [&]() {
        int http = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        std::printf("GET %s -> HTTP %d, %lld bytes, error: %s\n", qPrintable(url.toString()),
                    http, (long long)r->readAll().size(),
                    r->error() == QNetworkReply::NoError ? "none" : qPrintable(r->errorString()));
        rc = (r->error() == QNetworkReply::NoError && http == 200) ? 0 : 1;
        app.quit();
    });
    QTimer::singleShot(60000, &app, [&]() { std::printf("timeout\n"); app.quit(); });
    app.exec();
    return QSslSocket::supportsSsl() ? rc : 2;
}
