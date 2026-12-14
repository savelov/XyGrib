# libnova 0.16 as a static library for Android (no Android package exists).
# ci/android/build-deps.sh fetches the source (Ubuntu's orig tarball) and
# passes it as LIBNOVA_SRC. The C library on Android has the long double
# functions, so config.h only needs to say so.
cmake_minimum_required(VERSION 3.16)
project(nova C)
file(GLOB SRCS ${LIBNOVA_SRC}/src/*.c)
list(FILTER SRCS EXCLUDE REGEX "/misc\\.c$")   # Windows-only helpers, not built upstream either
add_library(nova STATIC ${SRCS})
target_include_directories(nova PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${LIBNOVA_SRC}/src)
target_compile_definitions(nova PRIVATE LIBNOVA_STATIC)
install(TARGETS nova ARCHIVE DESTINATION lib)
install(DIRECTORY ${LIBNOVA_SRC}/src/libnova DESTINATION include FILES_MATCHING PATTERN "*.h")
