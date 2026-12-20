# The F3 viewer, a plugin so KTextEditor isn't loaded at startup (see src/viewerloader.cpp).
add_library(korinafm_viewer MODULE
    viewerplugin.cpp
    viewerdialog.cpp viewerdialog.h
    ${CMAKE_SOURCE_DIR}/src/amigaicon.cpp
)
target_include_directories(korinafm_viewer PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(korinafm_viewer PRIVATE TRANSLATION_DOMAIN="korinafm")
target_link_libraries(korinafm_viewer PRIVATE
    Qt6::Widgets
    KF6::I18n
    KF6::JobWidgets
    KF6::KIOCore
    KF6::TextEditor
)
# In the build tree main.cpp adds bin/plugins to the library paths, so an uninstalled
# build finds it too.
set_target_properties(korinafm_viewer PROPERTIES
    PREFIX ""
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin/plugins/korinafm
)
install(TARGETS korinafm_viewer DESTINATION ${KDE_INSTALL_PLUGINDIR}/korinafm)
