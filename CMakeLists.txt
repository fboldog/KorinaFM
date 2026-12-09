cmake_minimum_required(VERSION 3.22)

project(korinafm VERSION 0.1.0 LANGUAGES CXX)

set(QT_MIN_VERSION "6.6.0")
set(KF_MIN_VERSION "6.10.0")

find_package(ECM ${KF_MIN_VERSION} REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)
include(ECMInstallIcons)
include(FeatureSummary)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core Gui Widgets)
find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS
    CoreAddons
    Config
    I18n
    IconThemes
    JobWidgets
    KIO
    TextEditor
    WidgetsAddons
    XmlGui
)

find_package(LibArchive 3.3 REQUIRED)
set_package_properties(LibArchive PROPERTIES PURPOSE "Browsing lha, rar, iso, cab, cpio and other archives")

add_subdirectory(src)
add_subdirectory(src/kioworker)

if(BUILD_TESTING)
    add_subdirectory(tests)
endif()

# The menu entry runs the program by its full path: a prefix such as ~/.local/bin is not
# always on the PATH the desktop session starts programs with.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS org.kde.korinafm.desktop)
file(READ org.kde.korinafm.desktop korinafm_desktop)
set(korinafm_exec "${KDE_INSTALL_FULL_BINDIR}/korinafm")
if(korinafm_exec MATCHES " ")
    set(korinafm_exec "\"${korinafm_exec}\"")
endif()
string(REPLACE "Exec=korinafm " "Exec=${korinafm_exec} " korinafm_desktop "${korinafm_desktop}")
file(GENERATE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/org.kde.korinafm.desktop CONTENT "${korinafm_desktop}")
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/org.kde.korinafm.desktop DESTINATION ${KDE_INSTALL_APPDIR})

feature_summary(WHAT ALL INCLUDE_QUIET_PACKAGES FATAL_ON_MISSING_REQUIRED_PACKAGES)
