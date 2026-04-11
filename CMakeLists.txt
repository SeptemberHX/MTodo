cmake_minimum_required(VERSION 3.16)

set(_VERSION_MAJOR 0)
set(_VERSION_MINOR 3)
set(_VERSION_PATCH 0)
set(VERSION "${_VERSION_MAJOR}.${_VERSION_MINOR}.${_VERSION_PATCH}")

project(MTodo VERSION ${VERSION})

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

option(MTODO_ENABLE_WINDOWS_DEPLOY
       "Enable windeployqt-based Windows packaging + zip target" ON)

if (NOT DEFINED CMAKE_PREFIX_PATH AND EXISTS "C:/Qt/6.8.0/mingw_64")
    set(CMAKE_PREFIX_PATH "C:/Qt/6.8.0/mingw_64")
endif ()

find_package(Qt6 COMPONENTS
        Core
        Gui
        Widgets
        Network
        REQUIRED)

set(MTODO_SOURCES
        main.cpp
        src/WindowBlurHelper.h
        src/WindowBlurHelper.cpp
        src/TodoItem.h
        src/ITodoBackend.h
        src/KodBoxBackend.h
        src/KodBoxBackend.cpp
        src/TodoWidget.h
        src/TodoWidget.cpp
        src/Config.h
        src/Config.cpp
        src/SettingsDialog.h
        src/SettingsDialog.cpp
        src/AboutDialog.h
        src/AboutDialog.cpp
        src/LocalTodoStore.h
        src/LocalTodoStore.cpp
        src/AppIcon.h
        src/TodoRowWidget.h
        src/TodoRowWidget.cpp
        src/IconFactory.h
        src/IconFactory.cpp
        src/FrostedMenu.h
        src/ReminderStore.h
        src/ReminderStore.cpp
        src/ReminderToast.h
        src/ReminderToast.cpp
        src/QuickAddParser.h
        src/QuickAddParser.cpp
        src/DeepSeekClient.h
        src/DeepSeekClient.cpp
        src/FramelessController.h
        src/FramelessController.cpp
        src/SurfacePainter.h
        src/ReminderService.h
        src/ReminderService.cpp
        src/QuickAddService.h
        src/QuickAddService.cpp
        src/TodoRepository.h
        src/TodoRepository.cpp
        src/Theme.h
)

add_executable(MTodo ${MTODO_SOURCES})
target_compile_definitions(MTodo PRIVATE MTODO_VERSION="${VERSION}")

# Hide the console window in non-Debug builds — keep it in Debug for
# qInfo / qWarning output. Uses a generator expression so it works
# correctly with both single-config (Makefile/Ninja) and multi-config
# (Visual Studio / Ninja Multi-Config) generators.
if (WIN32)
    set_target_properties(MTodo PROPERTIES
        WIN32_EXECUTABLE "$<IF:$<CONFIG:Debug>,FALSE,TRUE>")
endif ()
target_include_directories(MTodo PRIVATE src)
target_link_libraries(MTodo
        Qt::Core
        Qt::Gui
        Qt::Widgets
        Qt::Network
)

# --- Windows .ico + resource compilation ---------------------------------
# Build a tiny helper that renders the in-app logo as a multi-size .ico,
# generate it at build time, and compile it into the exe via an .rc file.
# This is what makes Explorer / Task Manager / Alt-Tab show a real icon.
if (WIN32)
    add_executable(gen_icon tools/gen_icon.cpp)
    target_link_libraries(gen_icon PRIVATE Qt::Core Qt::Gui)
    target_include_directories(gen_icon PRIVATE src)

    set(MTODO_ICO  "${CMAKE_BINARY_DIR}/mtodo.ico")
    set(MTODO_RC   "${CMAKE_BINARY_DIR}/mtodo.rc")

    add_custom_command(
            OUTPUT "${MTODO_ICO}"
            COMMAND $<TARGET_FILE:gen_icon> "${MTODO_ICO}"
            DEPENDS gen_icon
            COMMENT "Generating mtodo.ico ..."
            VERBATIM
    )

    # windres / rc needs the .ico path relative to the .rc file, so put it
    # in the same directory.
    file(WRITE "${MTODO_RC}" "IDI_ICON1 ICON \"mtodo.ico\"\n")
    set_source_files_properties("${MTODO_RC}"
            PROPERTIES OBJECT_DEPENDS "${MTODO_ICO}")

    target_sources(MTodo PRIVATE "${MTODO_RC}")

    # Ensure the .ico exists before MTodo tries to compile the .rc.
    add_custom_target(mtodo_icon_gen DEPENDS "${MTODO_ICO}")
    add_dependencies(MTodo mtodo_icon_gen)
endif ()

if (WIN32)
    target_link_libraries(MTodo dwmapi user32)
endif ()

if (WIN32 AND NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    set(DEBUG_SUFFIX)
    if (MSVC AND CMAKE_BUILD_TYPE MATCHES "Debug")
        set(DEBUG_SUFFIX "d")
    endif ()
    set(QT_INSTALL_PATH "${CMAKE_PREFIX_PATH}")
    if (NOT EXISTS "${QT_INSTALL_PATH}/bin")
        set(QT_INSTALL_PATH "${QT_INSTALL_PATH}/..")
        if (NOT EXISTS "${QT_INSTALL_PATH}/bin")
            set(QT_INSTALL_PATH "${QT_INSTALL_PATH}/..")
        endif ()
    endif ()
    if (EXISTS "${QT_INSTALL_PATH}/plugins/platforms/qwindows${DEBUG_SUFFIX}.dll")
        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E make_directory
                "$<TARGET_FILE_DIR:${PROJECT_NAME}>/plugins/platforms/")
        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy
                "${QT_INSTALL_PATH}/plugins/platforms/qwindows${DEBUG_SUFFIX}.dll"
                "$<TARGET_FILE_DIR:${PROJECT_NAME}>/plugins/platforms/")
    endif ()
    # TLS backend plugin (needed for HTTPS via QNetworkAccessManager)
    if (EXISTS "${QT_INSTALL_PATH}/plugins/tls")
        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E make_directory
                "$<TARGET_FILE_DIR:${PROJECT_NAME}>/plugins/tls/")
        foreach (TLS_BACKEND qopensslbackend qschannelbackend qcertonlybackend)
            if (EXISTS "${QT_INSTALL_PATH}/plugins/tls/${TLS_BACKEND}${DEBUG_SUFFIX}.dll")
                add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
                        COMMAND ${CMAKE_COMMAND} -E copy
                        "${QT_INSTALL_PATH}/plugins/tls/${TLS_BACKEND}${DEBUG_SUFFIX}.dll"
                        "$<TARGET_FILE_DIR:${PROJECT_NAME}>/plugins/tls/")
            endif ()
        endforeach ()
    endif ()
    # OpenSSL runtime DLLs (looked up in a few likely locations under Qt)
    foreach (SSL_DLL libssl-3-x64 libcrypto-3-x64)
        foreach (SSL_DIR
                "${QT_INSTALL_PATH}/bin"
                "${QT_INSTALL_PATH}/../../Tools/OpenSSLv3/Win_x64/bin"
                "${QT_INSTALL_PATH}/../../Tools/OpenSSL/Win_x64/bin")
            if (EXISTS "${SSL_DIR}/${SSL_DLL}.dll")
                add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
                        COMMAND ${CMAKE_COMMAND} -E copy
                        "${SSL_DIR}/${SSL_DLL}.dll"
                        "$<TARGET_FILE_DIR:${PROJECT_NAME}>")
                break()
            endif ()
        endforeach ()
    endforeach ()
    foreach (QT_LIB Core Gui Widgets Network)
        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy
                "${QT_INSTALL_PATH}/bin/Qt6${QT_LIB}${DEBUG_SUFFIX}.dll"
                "$<TARGET_FILE_DIR:${PROJECT_NAME}>")
    endforeach (QT_LIB)
endif ()

# ----------------------------------------------------------------------------
# Windows package target: uses windeployqt to gather Qt DLLs + plugins into
# build/package/<PROJECT_NAME>/, copies MinGW runtime DLLs alongside, strips
# the packaged exe, then zips the directory to
# build/<PROJECT_NAME>-<VERSION>-win64.zip via
#     cmake --build . --target package
# ----------------------------------------------------------------------------
if (WIN32 AND MTODO_ENABLE_WINDOWS_DEPLOY)
    if (NOT MTODO_MINGW_BIN_DIR)
        get_filename_component(MTODO_MINGW_BIN_DIR "${CMAKE_CXX_COMPILER}" DIRECTORY)
    endif ()

    get_target_property(_qmake_executable Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(_qt_bin_dir "${_qmake_executable}" DIRECTORY)
    find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${_qt_bin_dir}")

    # MinGW runtime DLLs shipped alongside the exe.
    set(MTODO_MINGW_RUNTIME_DLLS "")
    foreach (runtime_dll libgcc_s_seh-1.dll libstdc++-6.dll libwinpthread-1.dll)
        set(runtime_path "${MTODO_MINGW_BIN_DIR}/${runtime_dll}")
        if (EXISTS "${runtime_path}")
            list(APPEND MTODO_MINGW_RUNTIME_DLLS "${runtime_path}")
        endif ()
    endforeach ()

    if (WINDEPLOYQT_EXECUTABLE)
        set(PACKAGE_DIR "${CMAKE_BINARY_DIR}/package/${PROJECT_NAME}")

        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E make_directory "${PACKAGE_DIR}"
                COMMAND ${CMAKE_COMMAND} -E copy
                    "$<TARGET_FILE:${PROJECT_NAME}>" "${PACKAGE_DIR}"
                COMMENT "Preparing Windows package directory..."
        )

        if (MTODO_MINGW_RUNTIME_DLLS)
            add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        ${MTODO_MINGW_RUNTIME_DLLS} "${PACKAGE_DIR}/"
                    COMMAND_EXPAND_LISTS
                    COMMENT "Copying MinGW runtime DLLs..."
            )
        endif ()

        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
                COMMAND "${WINDEPLOYQT_EXECUTABLE}"
                    --no-translations
                    --no-system-d3d-compiler
                    --no-compiler-runtime
                    --no-opengl-sw
                    --dir "${PACKAGE_DIR}"
                    "${PACKAGE_DIR}/${PROJECT_NAME}.exe"
                COMMENT "Running windeployqt..."
        )

        # Strip the packaged exe / MinGW DLLs to shrink the zip.
        find_program(STRIP_EXECUTABLE strip HINTS "${MTODO_MINGW_BIN_DIR}")
        if (STRIP_EXECUTABLE)
            add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
                    COMMAND "${STRIP_EXECUTABLE}" --strip-all
                        "${PACKAGE_DIR}/${PROJECT_NAME}.exe"
                    COMMAND "${STRIP_EXECUTABLE}" --strip-unneeded
                        "${PACKAGE_DIR}/libstdc++-6.dll"
                        "${PACKAGE_DIR}/libgcc_s_seh-1.dll"
                        "${PACKAGE_DIR}/libwinpthread-1.dll"
                    COMMENT "Stripping debug symbols from packaged binaries..."
            )
        endif ()

        add_custom_target(package
                COMMAND ${CMAKE_COMMAND} -E tar "cfv"
                    "${CMAKE_BINARY_DIR}/${PROJECT_NAME}-${VERSION}-win64.zip"
                    --format=zip "${PROJECT_NAME}"
                WORKING_DIRECTORY ${CMAKE_BINARY_DIR}/package
                COMMENT "Creating zip package ${PROJECT_NAME}-${VERSION}-win64.zip..."
                DEPENDS ${PROJECT_NAME}
        )
    else ()
        message(WARNING
            "windeployqt not found; the 'package' target is disabled. "
            "Set MTODO_ENABLE_WINDOWS_DEPLOY=OFF to silence, or add Qt's "
            "bin dir to your PATH / CMAKE_PREFIX_PATH.")
    endif ()
endif ()
