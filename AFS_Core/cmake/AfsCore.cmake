# Copyright (C) 2026 Joachim Welsch <https://welsch-software.com>
# SPDX-License-Identifier: GPL-3.0-or-later
#
# This file is part of AFS_Core, the synchronisation engine of Autofilesync.
#
# AFS_Core is free software: you can redistribute it and/or modify it under the
# terms of the GNU General Public License as published by the Free Software
# Foundation, either version 3 of the License, or (at your option) any later
# version.
#
# AFS_Core is distributed in the hope that it will be useful, but WITHOUT ANY
# WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR
# A PARTICULAR PURPOSE. See the GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License along with
# AFS_Core. If not, see <https://www.gnu.org/licenses/>.
# Everything needed to compile the AFS_Core sources: the source lists, the
# third-party dependencies and afs_core_add_library(), which turns them into a
# static library. The test projects include this file as well and compile the
# same sources a second time with their own preprocessor definitions (_TEST
# changes class layouts, so they cannot link the application's library).
#
# Variables are set per directory (include_guard(DIRECTORY)); the targets that
# hold the dependencies are global and only created once.
include_guard(DIRECTORY)

get_filename_component(AFS_CORE_DIR ${CMAKE_CURRENT_LIST_DIR}/.. ABSOLUTE)
include(${AFS_CORE_DIR}/../Utilities/cmake/Utilities.cmake)

set(AFS_CORE_SOURCES
    Age.cpp
    BinCleanup.cpp
    ChangeWatcher.cpp
    CopyLog.cpp
    Device.cpp
    EncryptionKey.cpp
    TargetEncryption.cpp
    DeviceIdentity.cpp
    DeviceLink.cpp
    DevicePairing.cpp
    PeerChannel.cpp
    PeerClient.cpp
    PeerProtocol.cpp
    PeerServer.cpp
    HelpKnowledge.cpp
    CheckPath.cpp
    FileDelete.cpp
    FileDifference.cpp
    Generations.cpp
    Global.cpp
    Libssh2Init.cpp
    LlamaClient.cpp
    LogAnalysis.cpp
    ModelLocation.cpp
    CloudFolders.cpp
    Restore.cpp
    RestoreTree.cpp
    WebDav.cpp
    HttpClient.cpp
    ItemStatus.cpp
    GoogleDrive.cpp
    OneDrive.cpp
    Dropbox.cpp
    S3.cpp
    GoogleAuth.cpp
    CloudStore.cpp
    SyncProposal.cpp
    ConfigSummary.cpp
    PasswordCrypto.cpp
    SecretBlob.cpp
    UserObject.cpp
    HostConnect.cpp
    Schedule.cpp
    SshAccount.cpp
    TransferLimit.cpp
    SftpConnection.cpp
    SshConnectTimeout.cpp
    SshDirInspector.cpp
    SshFileInspector.cpp
    SshHostKeyVerification.cpp
    SshLogin.cpp
    SyncArbiter.cpp
    ParallelSync.cpp
    SyncProgress.cpp
    SyncBase.cpp
    SyncControler.cpp
    SyncDir.cpp
    SyncFile.cpp
    SyncLink.cpp
    SyncFileSsh.cpp
    SyncPlan.cpp
    SyncState.cpp
    SyncTree.cpp
    Synchronize.cpp
    Config.cpp
    Settings.cpp
    SyncItem.cpp
)
list(TRANSFORM AFS_CORE_SOURCES PREPEND ${AFS_CORE_DIR}/src/)

# Module interface units of the core, compiled like UTILITIES_MODULES.
set(AFS_CORE_MODULES
    Age.cppm
    BinCleanup.cppm
    ChangeWatcher.cppm
    ChatTypes.cppm
    CheckPath.cppm
    CloudFolders.cppm
    CloudStore.cppm
    Config.cppm
    ConfigSummary.cppm
    CopyLog.cppm
    Device.cppm
    DeviceIdentity.cppm
    DeviceLink.cppm
    DevicePairing.cppm
    Dropbox.cppm
    EncryptionKey.cppm
    FileDelete.cppm
    FileDifference.cppm
    Generations.cppm
    Global.cppm
    GoogleAuth.cppm
    GoogleDrive.cppm
    HelpKnowledge.cppm
    HostConnect.cppm
    HttpClient.cppm
    ItemStatus.cppm
    Languages.cppm
    Libssh2Init.cppm
    LlamaClient.cppm
    LogAnalysis.cppm
    ModelLocation.cppm
    OneDrive.cppm
    PasswordCrypto.cppm
    PeerChannel.cppm
    PeerClient.cppm
    PeerProtocol.cppm
    PeerServer.cppm
    Restore.cppm
    RestoreTree.cppm
    S3.cppm
    Schedule.cppm
    SecretBlob.cppm
    Settings.cppm
    SftpConnection.cppm
    SshAccount.cppm
    SshConnectTimeout.cppm
    SshDirInspector.cppm
    SshFileInspector.cppm
    SshHostKeyVerification.cppm
    SshLogin.cppm
    SshUnreachable.cppm
    SyncArbiter.cppm
    ParallelSync.cppm
    SyncProgress.cppm
    SyncBase.cppm
    SyncControler.cppm
    SyncDir.cppm
    SyncFile.cppm
    SyncFileSsh.cppm
    SyncItem.cppm
    SyncLink.cppm
    SyncPlan.cppm
    SyncProposal.cppm
    SyncState.cppm
    SyncTree.cppm
    Synchronize.cppm
    TargetEncryption.cppm
    TransferLimit.cppm
    UserObject.cppm
    WebDav.cppm
)
list(TRANSFORM AFS_CORE_MODULES PREPEND ${AFS_CORE_DIR}/modules/)

if(NOT TARGET afs_core_deps)
    # Boost is used header-only (property_tree, algorithm).
    find_package(Boost 1.83 REQUIRED)
    # Homebrew's libssh links the OpenSSL its formula alias "openssl" names; another
    # OpenSSL found first (an older one linked with --force) would load two versions
    # into one process. The opt path also survives an upgrade, a Cellar path does not.
    if(APPLE AND NOT OPENSSL_ROOT_DIR)
        foreach(prefix /opt/homebrew /usr/local)
            if(EXISTS ${prefix}/opt/openssl/include/openssl/ssl.h)
                set(OPENSSL_ROOT_DIR ${prefix}/opt/openssl)
                break()
            endif()
        endforeach()
    endif()
    find_package(OpenSSL REQUIRED)
    find_package(Threads REQUIRED)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(LIBSSH REQUIRED libssh)
    find_package(CURL REQUIRED)  # WebDav.cpp speaks HTTP through libcurl
    find_package(CURL REQUIRED)  # HttpClient.cpp speaks HTTP through libcurl
    find_package(CURL REQUIRED)  # GoogleDrive.cpp speaks HTTP through libcurl
    find_package(CURL REQUIRED)  # OneDrive.cpp speaks HTTP through libcurl
    find_package(CURL REQUIRED)  # Dropbox.cpp speaks HTTP through libcurl
    find_package(CURL REQUIRED)  # S3.cpp speaks HTTP through libcurl
    find_package(CURL REQUIRED)  # GoogleAuth.cpp speaks HTTP through libcurl
    find_package(CURL REQUIRED)  # CloudStore.cpp speaks HTTP through libcurl

    # GNU gettext for the translated texts (Translation.cpp). Part of the C library on
    # glibc, a separate libintl on macOS and Windows. Required, not optional: the
    # message ids are technical keys, so a build without it shows
    # "source_dir_not_reachable" where a sentence belongs. Translation.cpp still
    # carries the fallback for that case because the Visual Studio projects build
    # without gettext - they define no TRANSLATION_WITH_GETTEXT.
    find_package(Intl REQUIRED)

    # LlamaClient runs the assistant chat locally through llama.cpp instead of a
    # cloud API - pinned to a commit so the build stays reproducible. Only the
    # "llama" static library is built: the CLI tools, server and tests this repo
    # has no use for are switched off before the subproject configures.
    # Not a shallow clone: upstream only keeps recent "master-<hash>" tags around
    # and prunes older ones (confirmed the hard way - a pin from a few hours
    # earlier had already lost its tag), and a shallow "--no-single-branch --depth
    # 1" clone can only check out a commit that is still some branch's tip. A full
    # clone always has the pinned commit, whether or not a tag still points at it.
    # The one-time clone (cached under <build>/_deps) takes a couple of minutes
    # on a fresh build tree; GIT_PROGRESS/FETCHCONTENT_QUIET keep that first run
    # from looking like a hung "Configuring CMake...". An existing checkout can be
    # reused with -DFETCHCONTENT_SOURCE_DIR_LLAMA_CPP=<path>.
    include(FetchContent)
    set(FETCHCONTENT_QUIET OFF)
    set(LLAMA_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(LLAMA_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(LLAMA_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
    set(LLAMA_BUILD_SERVER OFF CACHE BOOL "" FORCE)
    set(LLAMA_BUILD_APP OFF CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    if(APPLE)
        set(GGML_OPENMP OFF CACHE BOOL "" FORCE)  # llvm's clang would find its libomp, which the bundle would then have to carry (AppleLlvm.cmake)
    endif()
    FetchContent_Declare(
        llama_cpp
        GIT_REPOSITORY https://github.com/ggml-org/llama.cpp.git
        GIT_TAG        d2f83055d6e3b379b5d34c4837122a918cf402c2
        GIT_PROGRESS   TRUE
    )
    FetchContent_MakeAvailable(llama_cpp)

    add_library(afs_core_deps INTERFACE)
    target_include_directories(afs_core_deps SYSTEM INTERFACE ${Boost_INCLUDE_DIRS} ${LIBSSH_INCLUDE_DIRS})
    target_link_directories(afs_core_deps INTERFACE ${LIBSSH_LIBRARY_DIRS})
    target_link_libraries(afs_core_deps INTERFACE ${LIBSSH_LIBRARIES} CURL::libcurl OpenSSL::SSL OpenSSL::Crypto llama Threads::Threads)
    if(APPLE)
        target_link_libraries(afs_core_deps INTERFACE "-framework CoreServices")  # FSEvents for ChangeWatcher
    endif()
    target_include_directories(afs_core_deps SYSTEM INTERFACE ${Intl_INCLUDE_DIRS})
    target_link_libraries(afs_core_deps INTERFACE ${Intl_LIBRARIES})
    target_compile_definitions(afs_core_deps INTERFACE TRANSLATION_WITH_GETTEXT)

    # The OAuth client AutoFileSync presents to Google (GoogleAuth.md#client). It is not
    # part of the sources: google-client.cmake beside the top-level CMakeLists.txt, which
    # git ignores, or -DAFS_GOOGLE_CLIENT_ID=... on the command line supplies it. Without
    # it, or with AFS_GOOGLE_SIGN_IN=OFF, the program is built without the Google Drive
    # sign-in: a package handed to others must not carry the developer's own client.
    option(AFS_GOOGLE_SIGN_IN "Build the configured Google OAuth client in" ON)
    include(${AFS_CORE_DIR}/../google-client.cmake OPTIONAL)
    set(AFS_GOOGLE_CLIENT_ID "${AFS_GOOGLE_CLIENT_ID}" CACHE STRING "Google OAuth client id for Google Drive")
    set(AFS_GOOGLE_CLIENT_SECRET "${AFS_GOOGLE_CLIENT_SECRET}" CACHE STRING "Google OAuth client secret for Google Drive")
    if(AFS_GOOGLE_SIGN_IN AND AFS_GOOGLE_CLIENT_ID)
        target_compile_definitions(afs_core_deps INTERFACE
            AFS_GOOGLE_CLIENT_ID="${AFS_GOOGLE_CLIENT_ID}" AFS_GOOGLE_CLIENT_SECRET="${AFS_GOOGLE_CLIENT_SECRET}")
    else()
        message(STATUS "Google Drive sign-in: no client id (google-client.cmake) or AFS_GOOGLE_SIGN_IN=OFF, built without it")
    endif()

    # The same for the application registered with Microsoft for OneDrive
    # (GoogleAuth.md#microsoft): microsoft-client.cmake or -DAFS_MICROSOFT_CLIENT_ID=...
    # A public client has no secret.
    include(${AFS_CORE_DIR}/../microsoft-client.cmake OPTIONAL)
    set(AFS_MICROSOFT_CLIENT_ID "${AFS_MICROSOFT_CLIENT_ID}" CACHE STRING "Microsoft application (client) id for OneDrive")
    if(AFS_MICROSOFT_CLIENT_ID)
        target_compile_definitions(afs_core_deps INTERFACE AFS_MICROSOFT_CLIENT_ID="${AFS_MICROSOFT_CLIENT_ID}")
    else()
        message(STATUS "OneDrive sign-in: no client id (microsoft-client.cmake), built without it")
    endif()

    # And for the app registered with Dropbox (GoogleAuth.md#dropbox): dropbox-client.cmake
    # or -DAFS_DROPBOX_APP_KEY=... With PKCE the app secret is not used.
    include(${AFS_CORE_DIR}/../dropbox-client.cmake OPTIONAL)
    set(AFS_DROPBOX_APP_KEY "${AFS_DROPBOX_APP_KEY}" CACHE STRING "Dropbox app key")
    if(AFS_DROPBOX_APP_KEY)
        target_compile_definitions(afs_core_deps INTERFACE AFS_DROPBOX_APP_KEY="${AFS_DROPBOX_APP_KEY}")
    else()
        message(STATUS "Dropbox sign-in: no app key (dropbox-client.cmake), built without it")
    endif()
endif()

# afs_core_add_library(<target> [WXWIDGETS] [DEFINITIONS <def>...])
# Creates a static library from the core sources. WXWIDGETS compiles the
# wxWidgets hooks in (_WXWIDGETS) and links wxWidgets; DEFINITIONS are added as
# PUBLIC compile definitions so that consumers see the same class layouts.
function(afs_core_add_library target)
    cmake_parse_arguments(ARG "WXWIDGETS" "" "DEFINITIONS" ${ARGN})
    add_library(${target} STATIC ${AFS_CORE_SOURCES} ${UTILITIES_SOURCES})
    target_sources(${target} PUBLIC FILE_SET CXX_MODULES BASE_DIRS ${UTILITIES_DIR}/modules ${AFS_CORE_DIR}/modules FILES ${UTILITIES_MODULES} ${AFS_CORE_MODULES})
    target_include_directories(${target} PUBLIC ${AFS_CORE_DIR}/include)
    target_compile_features(${target} PUBLIC cxx_std_23)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        # g++ 15 fails to load a module lazily when the importer list-initialises a
        # std::chrono time point that the module holds as a member, too.
        target_compile_options(${target} PUBLIC -fno-module-lazy)
    endif()
    target_compile_definitions(${target} PUBLIC ${ARG_DEFINITIONS})
    include(${AFS_CORE_DIR}/cmake/CatalogueStamp.cmake)
    target_compile_definitions(${target} PRIVATE TRANSLATION_CATALOGUE_STAMP="${AFS_CATALOGUE_STAMP}")
    if(NOT WIN32)
        target_compile_definitions(${target} PUBLIC _UNIX)
    endif()
    if(APPLE)
        target_compile_definitions(${target} PUBLIC _MACOS)
    endif()
    target_link_libraries(${target} PUBLIC afs_core_deps)
    if(ARG_WXWIDGETS)
        include(${AFS_CORE_DIR}/cmake/AfsWxWidgets.cmake)
        target_compile_definitions(${target} PUBLIC _WXWIDGETS)
        target_link_libraries(${target} PUBLIC afs_wxwidgets)
    endif()
endfunction()
