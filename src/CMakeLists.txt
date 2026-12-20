add_executable(korinafm)

target_sources(korinafm PRIVATE
    main.cpp
    archives.cpp archives.h
    amigadisk.cpp amigadisk.h
    amigamounts.cpp amigamounts.h
    amigardb.cpp amigardb.h
    amigasettings.cpp amigasettings.h
    newdiskdialog.cpp newdiskdialog.h
    settingsdialog.cpp settingsdialog.h
    mainwindow.cpp mainwindow.h
    pane.cpp pane.h
    dirview.cpp dirview.h
    commandpalette.cpp commandpalette.h
    fileops.cpp fileops.h
    viewerloader.cpp viewerloader.h viewerplugin.h
    korinafm.qrc
    icons/icons.qrc
)

target_link_libraries(korinafm PRIVATE
    Qt6::Widgets
    KF6::CoreAddons
    KF6::ConfigCore
    KF6::I18n
    KF6::IconThemes
    KF6::JobWidgets
    KF6::KIOCore
    KF6::KIOGui
    KF6::KIOWidgets
    KF6::KIOFileWidgets
    KF6::WidgetsAddons
    KF6::XmlGui
    LibArchive::LibArchive
)

if(APPLE)
    set_target_properties(korinafm PROPERTIES
        MACOSX_BUNDLE_BUNDLE_NAME "KorinaFM"
        MACOSX_BUNDLE_GUI_IDENTIFIER "org.kde.korinafm"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_LONG_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_COPYRIGHT "GPL-2.0-only OR GPL-3.0-only OR LicenseRef-KDE-Accepted-GPL"
    )
endif()

install(TARGETS korinafm ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})

# Amiga icons for Places entries.
ecm_install_icons(ICONS
    icons/16-places-korinafm-amiga.svg
    icons/22-places-korinafm-amiga.svg
    icons/sc-places-korinafm-amiga.svg
    icons/16-places-korinafm-amiga-check.svg
    icons/22-places-korinafm-amiga-check.svg
    icons/sc-places-korinafm-amiga-check.svg
    DESTINATION ${KDE_INSTALL_ICONDIR}
    THEME hicolor
)

# The plugins (archive worker, F3 viewer) relative to the program, so an install outside
# Qt's own prefix (cmake --install build --prefix ~/.local) still finds them.
if(NOT IS_ABSOLUTE "${KDE_INSTALL_BINDIR}" AND NOT IS_ABSOLUTE "${KDE_INSTALL_PLUGINDIR}")
    file(RELATIVE_PATH korinafm_plugin_reldir "/prefix/${KDE_INSTALL_BINDIR}" "/prefix/${KDE_INSTALL_PLUGINDIR}")
    target_compile_definitions(korinafm PRIVATE KORINAFM_PLUGIN_RELDIR="${korinafm_plugin_reldir}")
endif()

add_subdirectory(viewer)
