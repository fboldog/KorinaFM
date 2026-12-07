# Read-only KIO worker for every archive format libarchive reads (lha/lzh, rar, 7z, zip,
# tar.*, iso, cab, cpio, ar/deb, rpm, xar). URLs look like libarchive:/path/to/a.lha/dir/file
kcoreaddons_add_plugin(kio_libarchive SOURCES libarchiveworker.cpp INSTALL_NAMESPACE "kf6/kio")
target_link_libraries(kio_libarchive PRIVATE KF6::KIOCore LibArchive::LibArchive)
