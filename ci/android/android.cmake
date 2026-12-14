# Android packaging of XyGrib, included from src/CMakeLists.txt when
# building for Android (ci/android/build.sh). The APK comes from the "apk"
# target that Qt adds.

set(_pkg ${CMAKE_BINARY_DIR}/android-package)
file(REMOVE_RECURSE ${_pkg})

# The data folder as APK assets; AndroidIntegration::prepareData unpacks it
# on first start. Translation sources (.ts) are not needed at run time.
file(COPY ${CMAKE_SOURCE_DIR}/data DESTINATION ${_pkg}/assets
     PATTERN "CMakeLists.txt" EXCLUDE
     PATTERN "*.ts" EXCLUDE)
# Android's packaging unpacks *.gz assets and drops the extension; pack
# them as *.gz_, prepareData restores the name.
file(GLOB_RECURSE _gz ${_pkg}/assets/data/*.gz)
foreach(_f ${_gz})
    file(RENAME ${_f} ${_f}_)
endforeach()

# Qt's own translations (dialog buttons etc.) for XyGrib's languages, as on
# the desktop (Util::loadQtTranslation looks in assets:/translations).
# The .qm files are the same on every platform: take them from the desktop
# Qt (QT_HOST_PATH) when the Android Qt has none.
set(_qttr ${QT6_INSTALL_PREFIX}/translations)
if(NOT EXISTS ${_qttr}/qtbase_de.qm AND EXISTS ${QT_HOST_PATH}/translations/qtbase_de.qm)
    set(_qttr ${QT_HOST_PATH}/translations)
endif()
message(STATUS "Qt translations for the APK from ${_qttr}")
foreach(_lang fr fi de ru pl pt pt_BR es it nl cs ar he zh_CN)
    foreach(_name qt_${_lang}.qm qtbase_${_lang}.qm)
        if(EXISTS ${_qttr}/${_name})
            file(COPY ${_qttr}/${_name} DESTINATION ${_pkg}/assets/translations)
        endif()
    endforeach()
endforeach()

# The launcher icon: the sun, as on the desktop.
file(COPY ${CMAKE_SOURCE_DIR}/data/img/xyGrib_256.png DESTINATION ${_pkg}/res/drawable)
file(RENAME ${_pkg}/res/drawable/xyGrib_256.png ${_pkg}/res/drawable/icon.png)

# Qt's own manifest template, with the icon added.
set(_tmpl "${QT6_INSTALL_PREFIX}/src/android/templates/AndroidManifest.xml")
if(EXISTS "${_tmpl}")
    file(READ "${_tmpl}" _manifest)
    # Qt's template has an android:icon placeholder (filled from
    # QT_ANDROID_APP_ICON, below); older ones have no attribute at all
    if(_manifest MATCHES "android:icon=")
        string(REGEX REPLACE "android:icon=\"[^\"]*\"" "android:icon=\"@drawable/icon\""
               _manifest "${_manifest}")
    else()
        string(REPLACE "<application " "<application android:icon=\"@drawable/icon\" "
               _manifest "${_manifest}")
    endif()
    file(WRITE ${_pkg}/AndroidManifest.xml "${_manifest}")
else()
    message(WARNING "No Qt manifest template at ${_tmpl}: the APK gets Qt's default icon")
endif()

# The Android properties below are plain strings, valid JSON either way.
qt_policy(SET QTP0002 NEW)

if(NOT XYGRIB_ANDROID_VERSION_CODE)
    set(XYGRIB_ANDROID_VERSION_CODE 1)
endif()
set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES
    QT_ANDROID_PACKAGE_SOURCE_DIR ${_pkg}
    QT_ANDROID_PACKAGE_NAME org.opengribs.xygrib
    QT_ANDROID_APP_NAME XyGrib
    QT_ANDROID_APP_ICON "@drawable/icon"
    QT_ANDROID_VERSION_NAME ${XYGRIB_VERSION}
    QT_ANDROID_VERSION_CODE ${XYGRIB_ANDROID_VERSION_CODE})

# OpenSSL for https (KDAB's prebuilt android_openssl, passed by build.sh)
if(XYGRIB_ANDROID_OPENSSL)
    include(${XYGRIB_ANDROID_OPENSSL}/android_openssl.cmake)
    add_android_openssl_libraries(${CMAKE_PROJECT_NAME})
endif()
