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

# The launcher icon: the sun, as on the desktop.
file(COPY ${CMAKE_SOURCE_DIR}/data/img/xyGrib_256.png DESTINATION ${_pkg}/res/drawable)
file(RENAME ${_pkg}/res/drawable/xyGrib_256.png ${_pkg}/res/drawable/icon.png)

# Qt's own manifest template, with the icon added.
set(_tmpl "${QT6_INSTALL_PREFIX}/src/android/templates/AndroidManifest.xml")
if(EXISTS "${_tmpl}")
    file(READ "${_tmpl}" _manifest)
    if(NOT _manifest MATCHES "android:icon=")
        string(REPLACE "<application " "<application android:icon=\"@drawable/icon\" "
               _manifest "${_manifest}")
    endif()
    file(WRITE ${_pkg}/AndroidManifest.xml "${_manifest}")
else()
    message(WARNING "No Qt manifest template at ${_tmpl}: the APK gets Qt's default icon")
endif()

if(NOT XYGRIB_ANDROID_VERSION_CODE)
    set(XYGRIB_ANDROID_VERSION_CODE 1)
endif()
set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES
    QT_ANDROID_PACKAGE_SOURCE_DIR ${_pkg}
    QT_ANDROID_PACKAGE_NAME org.opengribs.xygrib
    QT_ANDROID_APP_NAME XyGrib
    QT_ANDROID_VERSION_NAME ${XYGRIB_VERSION}
    QT_ANDROID_VERSION_CODE ${XYGRIB_ANDROID_VERSION_CODE})

# OpenSSL for https (KDAB's prebuilt android_openssl, passed by build.sh)
if(XYGRIB_ANDROID_OPENSSL)
    include(${XYGRIB_ANDROID_OPENSSL}/android_openssl.cmake)
    add_android_openssl_libraries(${CMAKE_PROJECT_NAME})
endif()
