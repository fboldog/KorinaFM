add_executable(korinafm)

target_sources(korinafm PRIVATE
    main.cpp
    archives.cpp archives.h
    mainwindow.cpp mainwindow.h
    pane.cpp pane.h
    dirview.cpp dirview.h
    commandpalette.cpp commandpalette.h
    fileops.cpp fileops.h
    viewerdialog.cpp viewerdialog.h
    korinafm.qrc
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
    KF6::TextEditor
    KF6::WidgetsAddons
    KF6::XmlGui
    LibArchive::LibArchive
)

install(TARGETS korinafm ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
