include(ECMAddTests)
find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Test)

ecm_add_test(archivetest.cpp
    TEST_NAME archivetest
    LINK_LIBRARIES Qt6::Test KF6::KIOCore LibArchive::LibArchive
)
# The worker must be built before the test can list archives with it.
add_dependencies(archivetest kio_libarchive)

ecm_add_test(detectiontest.cpp ${CMAKE_SOURCE_DIR}/src/archives.cpp
    TEST_NAME detectiontest
    LINK_LIBRARIES Qt6::Test KF6::KIOCore LibArchive::LibArchive
)
target_include_directories(detectiontest PRIVATE ${CMAKE_SOURCE_DIR}/src)
