cmake_minimum_required(VERSION 3.28)

# CMake cannot build C++ modules with the Xcode generator: the Xcode project only
# wraps the Ninja build and defines none of the targets below (XcodeNinja.cmake).
if(CMAKE_GENERATOR STREQUAL "Xcode")
    set(CMAKE_CONFIGURATION_TYPES Debug CACHE STRING "The Ninja tree behind the Xcode targets is a Debug build" FORCE)
    project(autofilesync LANGUAGES NONE)
    include(cmake/XcodeNinja.cmake)
    return()
endif()

# Must be known before the first project() call to take effect.
# The bundle embeds the Homebrew libraries, which are built for the macOS of the
# Homebrew bottles; an older target only claims a compatibility the bundle does
# not have. Build trees configured with an older target are raised as well.
# Info.plist takes LSMinimumSystemVersion from this target.
if(APPLE)
    set(AFS_MACOS_MINIMUM 26.0)
    if(NOT CMAKE_OSX_DEPLOYMENT_TARGET OR CMAKE_OSX_DEPLOYMENT_TARGET VERSION_LESS AFS_MACOS_MINIMUM)
        set(CMAKE_OSX_DEPLOYMENT_TARGET ${AFS_MACOS_MINIMUM} CACHE STRING "Minimum macOS version" FORCE)
    endif()
    include(AFS_Core/cmake/AppleLlvm.cmake)
endif()

project(autofilesync LANGUAGES CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(AFS_BUILD_TESTS "Build the integration tests (AFS_Core) and GUI tests (AFS_Desktop)" OFF)
option(AFS_BUILD_DEMO "Build afs_demo, the scripted demo for the introduction video (AFS_Desktop/demo)" OFF)

# All programs land directly in the build directory (build/autofilesync,
# build/Release/autofilesync ...): the scripts, IDE configurations and install
# instructions address them there, and the help book is copied next to them.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

if(AFS_BUILD_TESTS)
    enable_testing()
endif()

# Message catalogues: msgfmt turns po/<language>.po into the layout gettext
# looks for next to the executable (locale/<language>/LC_MESSAGES/autofilesync.mo).
# Without msgfmt the programs show the bare message ids: the ids are technical
# keys, so there is no language left to fall back on. msgfmt is not required the
# way libintl is (see AfsCore.cmake) - a missing catalogue is a packaging fault,
# a missing libintl would be compiled-in.
# Defined before the subdirectories so that AFS_Desktop can depend on the target.
# Each catalogue is compiled from a copy that carries the build's stamp, so the
# program can tell a catalogue of another version apart (CatalogueStamp.cmake).
find_program(MSGFMT_EXECUTABLE msgfmt)
if(MSGFMT_EXECUTABLE)
    include(AFS_Core/cmake/CatalogueStamp.cmake)
    file(GLOB AFS_PO_FILES ${CMAKE_CURRENT_SOURCE_DIR}/po/*.po)
    foreach(po_file ${AFS_PO_FILES})
        get_filename_component(language ${po_file} NAME_WE)
        set(mo_dir ${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/locale/${language}/LC_MESSAGES)
        set(stamped_po ${CMAKE_BINARY_DIR}/po/${language}.po)
        add_custom_command(OUTPUT ${mo_dir}/autofilesync.mo
            COMMAND ${CMAKE_COMMAND} -E make_directory ${mo_dir}
            COMMAND ${CMAKE_COMMAND} -DPO=${po_file} -DOUT=${stamped_po} -DSTAMP=${AFS_CATALOGUE_STAMP}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/AFS_Core/cmake/StampCatalogue.cmake
            COMMAND ${MSGFMT_EXECUTABLE} -o ${mo_dir}/autofilesync.mo ${stamped_po}
            DEPENDS ${po_file} ${AFS_POT_FILE}
            COMMENT "Compiling the message catalogue ${language}")
        list(APPEND AFS_MO_FILES ${mo_dir}/autofilesync.mo)
    endforeach()
    add_custom_target(translations ALL DEPENDS ${AFS_MO_FILES})
endif()

# AFS_Core: synchronisation engine, GPLv3. Builds without AFS_Desktop.
add_subdirectory(AFS_Core)
# AFS_Desktop: the wxWidgets application "autofilesync" on top of AFS_Core.
add_subdirectory(AFS_Desktop)
# backgroundsync: headless daemon running the same sync engine as the GUI.
# Binary dir renamed: the target is also called "backgroundsync", which would
# otherwise collide with this directory under CMAKE_RUNTIME_OUTPUT_DIRECTORY.
# Added after AFS_Desktop: on macOS it copies itself into the autofilesync bundle.
add_subdirectory(backgroundsync backgroundsync_build)
