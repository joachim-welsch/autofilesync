/*
 * Copyright (C) 2026 Joachim Welsch <https://welsch-software.com>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This file is part of AFS_Desktop, the desktop program of AutoFileSync.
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
#pragma once

#include <wx/defs.h>
import afs_desktop.id;

class MainWindow;
class GridCtrl;
class wxTreeCtrl;

namespace guitest { // [ViewActions.md#ViewActions]

void show_view(MainWindow &window, id view);
GridCtrl *grid_view(MainWindow &window);
wxTreeCtrl *source_tree(MainWindow &window);
wxTreeCtrl *target_tree(MainWindow &window);

} // namespace guitest
