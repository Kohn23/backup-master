cmake_minimum_required(VERSION 3.20)

project(BackupMaster VERSION 0.6.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(backup_core
    src/archive_format.cpp
    src/archive_service.cpp
    src/compression.cpp
    src/crypto.cpp
    src/filter.cpp
    src/manifest.cpp
    src/metadata.cpp
    src/scanner.cpp
    src/special_files.cpp
    src/symlink.cpp
)
target_include_directories(backup_core PUBLIC include)
target_include_directories(backup_core PRIVATE src)

if(WIN32)
    target_link_libraries(backup_core PRIVATE advapi32 bcrypt)
endif()

if(MSVC)
    target_compile_options(backup_core PRIVATE /W4 /permissive-)
else()
    target_compile_options(backup_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(backup-master src/main.cpp)
target_link_libraries(backup-master PRIVATE backup_core)
target_include_directories(backup-master PRIVATE src)

if(WIN32)
    add_executable(backup-master-gui WIN32 src/gui_main.cpp)
    target_link_libraries(backup-master-gui PRIVATE backup_core comctl32 comdlg32 shell32)
    if(MSVC)
        target_compile_options(backup-master-gui PRIVATE /W4 /permissive-)
    else()
        target_compile_options(backup-master-gui PRIVATE -Wall -Wextra -Wpedantic -municode)
        target_link_options(backup-master-gui PRIVATE -municode)
    endif()
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(backup_core_tests tests/archive_tests.cpp)
    target_link_libraries(backup_core_tests PRIVATE backup_core)
    target_include_directories(backup_core_tests PRIVATE src)
    add_test(NAME backup_core_tests COMMAND backup_core_tests)
endif()

