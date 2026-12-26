cmake_minimum_required(VERSION 3.24)
project(BackupMaster VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT MSVC OR MSVC_VERSION LESS 1929 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "BackupMaster requires MSVC 19.29 or newer (x64)")
endif()
add_compile_options(/W4 /utf-8 "$<$<COMPILE_LANGUAGE:CXX>:/permissive->")
add_compile_definitions(NOMINMAX WIN32_LEAN_AND_MEAN)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets)
find_package(OpenSSL 3 REQUIRED COMPONENTS Crypto)
find_package(GTest 1.14 CONFIG REQUIRED)

set(core_sources
    src/core/operations/backup/directory_scanner.cpp
    src/core/codec/crypto/checksum.cpp
    src/core/archive/stream/file_stream.cpp
    src/core/filesystem/file_system_adapter.cpp
)
add_library(backup_core SHARED src/api/core.cpp ${core_sources})
target_compile_definitions(backup_core PRIVATE BM_BUILD_DLL BM_VERSION="${PROJECT_VERSION}")
target_include_directories(backup_core PUBLIC include PRIVATE src)
target_link_libraries(backup_core PRIVATE OpenSSL::Crypto kernel32 advapi32)

add_executable(backup_master src/cli/main.cpp)
set_target_properties(backup_master PROPERTIES OUTPUT_NAME backup-master)
target_link_libraries(backup_master PRIVATE backup_core)

add_executable(backup_master_gui WIN32 src/gui/main.cpp)
set_target_properties(backup_master_gui PROPERTIES OUTPUT_NAME backup-master-gui)
target_link_libraries(backup_master_gui PRIVATE backup_core Qt6::Widgets)
add_custom_command(TARGET backup_master_gui POST_BUILD
    COMMAND "$<TARGET_FILE_DIR:Qt6::Core>/windeployqt.exe"
        --no-translations --no-compiler-runtime "$<TARGET_FILE:backup_master_gui>"
    VERBATIM)

enable_testing()
add_executable(backup_core_tests tests/version_test.cpp ${core_sources})
target_include_directories(backup_core_tests PRIVATE src)
target_link_libraries(backup_core_tests PRIVATE backup_core GTest::gtest_main)
include(GoogleTest)
gtest_discover_tests(backup_core_tests DISCOVERY_MODE PRE_TEST)
add_test(NAME cli_help COMMAND backup_master --help)
set_tests_properties(cli_help PROPERTIES PASS_REGULAR_EXPRESSION "backup-master")
add_test(NAME cli_unavailable COMMAND backup_master backup)
set_tests_properties(cli_unavailable PROPERTIES WILL_FAIL TRUE)
add_test(NAME gui_smoke COMMAND backup_master_gui --smoke-test)
set_tests_properties(gui_smoke PROPERTIES TIMEOUT 15)
target_sources(backup_core_tests PRIVATE tests/error_test.cpp)
target_sources(backup_core_tests PRIVATE tests/progress_test.cpp)
target_sources(backup_core_tests PRIVATE tests/task_coordinator_test.cpp)
target_sources(backup_core_tests PRIVATE tests/archive_types_test.cpp)
target_sources(backup_core_tests PRIVATE tests/filesystem_test.cpp)
target_sources(backup_core_tests PRIVATE tests/byte_stream_test.cpp)
target_sources(backup_core_tests PRIVATE tests/checksum_test.cpp)
target_link_libraries(backup_core_tests PRIVATE OpenSSL::Crypto)
target_sources(backup_core_tests PRIVATE tests/scanner_test.cpp)
