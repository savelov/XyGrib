#ifndef ANDROIDINTEGRATION_H
#define ANDROIDINTEGRATION_H

#include <QString>

// What XyGrib needs to run as an Android app. Everything here does
// nothing on other systems.
namespace AndroidIntegration
{
    // The data folder (maps, fonts, colours, translations) is packed in the
    // APK as assets. The map readers open their files with C stdio and zlib,
    // which cannot read inside an APK, so copy the folder to the app's own
    // storage on first start and after an update. Settings::findAppDataDir
    // then finds it there (AppLocalDataLocation/data).
    void prepareData ();

    // Android's file picker returns content:// addresses. The GRIB readers
    // open files with C stdio, so copy such a file into the app's cache and
    // return that path; any other path is returned as it is.
    QString localCopy (const QString &path);
}

#endif
