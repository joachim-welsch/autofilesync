/*
 * Copyright (C) 2026 Joachim Welsch <https://welsch-software.com>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This file is part of AFS_Core, the synchronisation engine of AutoFileSync.
 *
 * AutoFileSync is free software: you can redistribute it and/or modify it under
 * the terms of the GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option) any later
 * version.
 *
 * AutoFileSync is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
 * FOR A PARTICULAR PURPOSE. See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along with
 * AutoFileSync. If not, see <https://www.gnu.org/licenses/>.
 */
module;
#include <UtilitiesConfig.h>
#include <filesystem>
#include <string>
#include <vector>
export module afs_core.cloud_folders;

export namespace AFS_Core {

struct CloudFolder {
    std::wstring provider;
    std::filesystem::path path;
    bool operator==(const CloudFolder&) const = default;
};

using CloudFolders = std::vector<CloudFolder>;

namespace cloud_folders {  // [CloudFolders.md#cloud_folders]
CloudFolders detect();  // [CloudFolders.md#detect]
}

} // namespace AFS_Core
