cmake_minimum_required(VERSION 3.21)

project(FileExplorerPro VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(FEP_BUILD_UI "Build the native Win32 Direct2D application with MSVC" ON)
option(FEP_BUILD_TESTS "Build the automated core tests" ON)

add_library(fep_sqlite STATIC third_party/sqlite/sqlite3.c)
target_include_directories(fep_sqlite PUBLIC third_party/sqlite)
target_compile_definitions(fep_sqlite PRIVATE SQLITE_THREADSAFE=1 SQLITE_DEFAULT_FOREIGN_KEYS=1)
if(MSVC)
    target_compile_options(fep_sqlite PRIVATE /w)
else()
    target_compile_options(fep_sqlite PRIVATE -w)
endif()

set(FEP_CORE_SOURCES
    src/classification/classification.cpp
    src/database/database.cpp
    src/duplicates/duplicates.cpp
    src/favorites/favorites.cpp
    src/filesystem/filesystem.cpp
    src/navigation/navigation.cpp
    src/operations/operations.cpp
    src/preview/preview.cpp
    src/search/search.cpp
    src/security/security.cpp
    src/settings/settings.cpp
    src/statistics/statistics.cpp
    src/storage/storage.cpp
)

add_library(fep_core STATIC ${FEP_CORE_SOURCES})
target_include_directories(fep_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party
)
target_link_libraries(fep_core PUBLIC fep_sqlite)
if(MSVC)
    target_compile_options(fep_core PRIVATE /W4 /permissive- /EHsc)
else()
    target_compile_options(fep_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(WIN32)
    target_link_libraries(fep_core PUBLIC shell32 ole32 uuid windowscodecs)
    if(NOT MSVC)
        target_link_options(fep_core INTERFACE -static -static-libgcc -static-libstdc++)
    endif()
endif()
if(WIN32 AND FEP_BUILD_UI AND MSVC)
    file(GLOB FEP_UI_SOURCES CONFIGURE_DEPENDS src/ui/*.cpp)
    add_executable(FileExplorerPro WIN32 src/main.cpp ${FEP_UI_SOURCES})
    target_include_directories(FileExplorerPro PRIVATE include third_party)
    target_compile_options(FileExplorerPro PRIVATE /W4 /permissive- /EHsc)
    target_link_libraries(FileExplorerPro PRIVATE
        fep_core
        d2d1
        dwrite
        windowscodecs
        uxtheme
        comdlg32
        gdi32
        user32
        advapi32
    )
    set_target_properties(FileExplorerPro PROPERTIES OUTPUT_NAME "FileExplorerPro")
else()
    add_executable(FileExplorerPro.Core src/cli_main.cpp)
    target_link_libraries(FileExplorerPro.Core PRIVATE fep_core)
    if(MSVC)
        target_compile_options(FileExplorerPro.Core PRIVATE /W4 /EHsc)
    endif()
    message(STATUS "Building the core diagnostic executable; Win32 Direct2D UI requires MSVC on Windows")
endif()

if(FEP_BUILD_TESTS)
    enable_testing()
    add_executable(fep_core_tests tests/core_tests.cpp)
    target_link_libraries(fep_core_tests PRIVATE fep_core)
    if(MSVC)
        target_compile_options(fep_core_tests PRIVATE /W4 /EHsc)
    endif()
    add_test(NAME fep_core_tests COMMAND fep_core_tests)
endif()

if(WIN32 AND FEP_BUILD_UI AND MSVC)
    install(TARGETS FileExplorerPro RUNTIME DESTINATION .)
endif()
install(FILES config/settings.json DESTINATION config)
install(DIRECTORY resources/ DESTINATION resources)
