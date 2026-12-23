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
module;
#include <UtilitiesConfig.h>
#include <string>
#include <type_traits>
#include <wx/string.h>
export module afs_desktop.utilwx;
export import afs_core.ssh_account;

extern "C++" {
class wxWindow;
} // not <wx/window.h>: g++ 15 rejects an interface that reaches wxColour (TU-local wxALPHA_OPAQUE)

export namespace utilwx {

[[nodiscard]] bool confirm(wxWindow *parent, const wxString &question,
                           const wxString &caption,
                           const wxString &action); // [utilwx.md#confirm]
void open_folder(wxWindow *parent,
                 const std::wstring &folder); // [utilwx.md#open_folder]
wxString place_of(const AFS_Core::SshAccount &account); // [utilwx.md#place_of]
wxString field_label(const char *msgid); // [utilwx.md#field_label]

template <typename E> constexpr auto tul(E e) noexcept
{
  return static_cast<std::underlying_type_t<E>>(e);
}

} // namespace utilwx
