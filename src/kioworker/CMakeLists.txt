# KIO worker for every archive format libarchive reads (lha/lzh, rar, 7z, zip,
# tar.*, iso, cab, cpio, ar/deb, rpm, xar): libarchive:/path/to/a.lha/dir/file
# The same plugin serves adf:/path/to/disk.adf/dir/file for Amiga floppy images, which can
# also be changed (through xdftool).
kcoreaddons_add_plugin(kio_libarchive
    SOURCES libarchiveworker.cpp ${CMAKE_SOURCE_DIR}/src/amigadisk.cpp ${CMAKE_SOURCE_DIR}/src/amigasettings.cpp
    INSTALL_NAMESPACE "kf6/kio"
)
target_include_directories(kio_libarchive PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kio_libarchive PRIVATE KF6::KIOCore KF6::ConfigCore LibArchive::LibArchive)
