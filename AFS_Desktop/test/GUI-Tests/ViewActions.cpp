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
#include "ViewActions.h"
#include "EventPump.h"
#include "UserActions.h"
#include "Canvas.h"
#include "GridCtrl.h"
#include "MainWindow.h"
#include <wx/treectrl.h>
import afs_desktop.utilwx;
using namespace AFS_Core;

using utilwx::tul;

namespace guitest {
namespace {

wxTreeCtrl *tree_of(MainWindow &window, const char *canvas_name)
{
  wxWindow *canvas = wxWindow::FindWindowByName(canvas_name, &window);
  return canvas != nullptr
             ? dynamic_cast<wxTreeCtrl *>(find(*canvas, ID_SRC_TREE_CTRL))
             : nullptr;
}

} // namespace

void show_view(MainWindow &window, id view)
{
  activate_menu_item(window, tul(view));
  pump();
}

GridCtrl *grid_view(MainWindow &window)
{
  return dynamic_cast<GridCtrl *>(find(window, tul(id::GridCtrl)));
}

wxTreeCtrl *source_tree(MainWindow &window)
{
  return tree_of(window, "source");
}

wxTreeCtrl *target_tree(MainWindow &window)
{
  return tree_of(window, "target");
}

} // namespace guitest
