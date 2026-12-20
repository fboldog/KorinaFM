include(ECMAddTests)
find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Test)

ecm_add_test(archivetest.cpp ${CMAKE_SOURCE_DIR}/src/amigadisk.cpp ${CMAKE_SOURCE_DIR}/src/amigasettings.cpp
    TEST_NAME archivetest
    LINK_LIBRARIES Qt6::Test KF6::KIOCore KF6::ConfigCore LibArchive::LibArchive
)
target_include_directories(archivetest PRIVATE ${CMAKE_SOURCE_DIR}/src)
# The worker must be built before the test can list archives with it.
add_dependencies(archivetest kio_libarchive)

ecm_add_test(detectiontest.cpp ${CMAKE_SOURCE_DIR}/src/archives.cpp ${CMAKE_SOURCE_DIR}/src/amigadisk.cpp ${CMAKE_SOURCE_DIR}/src/amigardb.cpp
    TEST_NAME detectiontest
    LINK_LIBRARIES Qt6::Test KF6::KIOCore LibArchive::LibArchive
)
target_include_directories(detectiontest PRIVATE ${CMAKE_SOURCE_DIR}/src)

ecm_add_test(amigaicontest.cpp ${CMAKE_SOURCE_DIR}/src/amigaicon.cpp
    TEST_NAME amigaicontest
    LINK_LIBRARIES Qt6::Test Qt6::Gui
)
target_include_directories(amigaicontest PRIVATE ${CMAKE_SOURCE_DIR}/src)

ecm_add_test(amigardbtest.cpp ${CMAKE_SOURCE_DIR}/src/amigardb.cpp
    TEST_NAME amigardbtest
    LINK_LIBRARIES Qt6::Test
)
target_include_directories(amigardbtest PRIVATE ${CMAKE_SOURCE_DIR}/src)

# Runs only with KORINAFM_AMIFUSE set and FUSE available; skips itself otherwise.
ecm_add_test(amifusetest.cpp ${CMAKE_SOURCE_DIR}/src/amigardb.cpp ${CMAKE_SOURCE_DIR}/src/amigamounts.cpp
    ${CMAKE_SOURCE_DIR}/src/amigasettings.cpp
    TEST_NAME amifusetest
    LINK_LIBRARIES Qt6::Test KF6::KIOCore KF6::ConfigCore
)
target_include_directories(amifusetest PRIVATE ${CMAKE_SOURCE_DIR}/src)
add_dependencies(amifusetest kio_libarchive)
