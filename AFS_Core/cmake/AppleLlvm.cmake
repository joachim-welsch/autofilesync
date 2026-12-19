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

# C++ compiler for macOS, included before the first project() call.
# CMake cannot build C++ modules with AppleClang (no dependency scanner), so the
# C++ code is compiled by the clang of Homebrew's llvm. An explicitly chosen
# compiler (-DCMAKE_CXX_COMPILER or CXX) is left alone.
# The clang of llvm would use its own libc++ headers but links the libc++ of the
# system; the headers of the SDK keep the ABI that of AppleClang, with which the
# Homebrew libraries (wxWidgets, Boost ...) are built. The configuration file of
# llvm's clang names the SDK of the Command Line Tools, so the sysroot is set to
# the same SDK as the headers.
if(NOT APPLE OR DEFINED CMAKE_CXX_COMPILER OR DEFINED ENV{CXX})
    return()
endif()
find_program(AFS_LLVM_CLANGXX clang++ NO_DEFAULT_PATH
    PATHS /opt/homebrew/opt/llvm/bin /usr/local/opt/llvm/bin)
if(NOT AFS_LLVM_CLANGXX)
    message(FATAL_ERROR "C++ modules need the clang of Homebrew's llvm on macOS: brew install llvm")
endif()
get_filename_component(afs_llvm_bin ${AFS_LLVM_CLANGXX} DIRECTORY)
execute_process(COMMAND xcrun --show-sdk-path OUTPUT_VARIABLE afs_sdk OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
set(CMAKE_CXX_COMPILER ${AFS_LLVM_CLANGXX})
set(CMAKE_CXX_COMPILER_CLANG_SCAN_DEPS ${afs_llvm_bin}/clang-scan-deps CACHE FILEPATH "Module dependency scanner")
set(CMAKE_OSX_SYSROOT ${afs_sdk} CACHE PATH "SDK of the build")
set(CMAKE_CXX_FLAGS_INIT "-stdlib++-isystem ${afs_sdk}/usr/include/c++/v1")
