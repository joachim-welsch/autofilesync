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
#include "GuiTest.h"
#include "EventPump.h"
#include "GuiTestSandbox.h"
#include "ModalDialogWatcher.h"
#include "SyncActions.h"
#include "SyncItemDialogDriver.h"
#include "UserActions.h"
#include "Canvas.h"
#include "Config.h"
#include "id.h"
#include "TextResources.h"
#include "Translation.h"
#include "utilwx.h"
#include <wx/treectrl.h>

using namespace AFS_Core;

using utilwx::tul;

namespace guitest {
namespace {

const wxString sync_item_name = "guitest-baumansicht";

struct SourceTree {  // [TreeViewContextMenuTest.md#SourceTree]
    wxTreeCtrl* tree = nullptr;
    wxTreeItemId item;
    explicit SourceTree(wxFrame& window)
    {
        activate_menu_item(window, tul(id::View_Tree));
        pump();
        if (wxWindow* canvas = wxWindow::FindWindowByName("source", &window))
            tree = dynamic_cast<wxTreeCtrl*>(find(*canvas, ID_SRC_TREE_CTRL));
        if (tree != nullptr)
            item = find_tree_item_for_path(*tree, GuiTestSandbox::source_dir());
    }
};

SyncItemInput sandbox_sync()
{
    return SyncItemInput{sync_item_name, GuiTestSandbox::source_dir().string(), GuiTestSandbox::target_dir().string()};
}

SyncItemInput with_new_source(SyncItemInput input)
{
    input.source = (GuiTestSandbox::root() / "neue-quelle").string();
    return input;
}

std::wstring source_in_config()
{
    const auto item = Config::instance().find_by_name(sync_item_name.ToStdWstring());
    return item ? item->source() : L"<fehlt>";
}

bool edit_and_delete_enabled_for(wxWindow& invoking_canvas)  // [TreeViewContextMenuTest.md#edit_and_delete_enabled_for]
{
    wxMenu menu;
    menu.Append(tul(id::EditSync), "&Editiere");
    menu.Append(tul(id::DeleteSync), L"&Lösche");
    menu.SetInvokingWindow(&invoking_canvas);
    menu.UpdateUI();
    menu.SetInvokingWindow(nullptr);
    return menu.IsEnabled(tul(id::EditSync)) && menu.IsEnabled(tul(id::DeleteSync));
}

}

TEST_F(GuiTest, KontextmenueInBaumansichtAktivWennSyncItemAusgewaehlt)
{
    const SyncItemInput input{sync_item_name,
        GuiTestSandbox::source_dir().string(), GuiTestSandbox::target_dir().string()};
    ModalDialogWatcher::instance().expect(txt::add_synchronisation(), fill_sync_item_dialog(input));
    activate_menu_item(main_window(), tul(id::File_new_Synchronization));
    pump();
    ASSERT_TRUE(Config::instance().find_by_name(sync_item_name.ToStdWstring()).has_value())
        << "Die Synchronisation wurde nicht angelegt.";

    activate_menu_item(main_window(), tul(id::View_Tree));
    pump();

    wxWindow* source_canvas = wxWindow::FindWindowByName("source", &main_window());
    ASSERT_NE(source_canvas, nullptr) << "Das Quell-Panel der Baumansicht wurde nicht gefunden.";
    wxTreeCtrl* tree = dynamic_cast<wxTreeCtrl*>(find(*source_canvas, ID_SRC_TREE_CTRL));
    ASSERT_NE(tree, nullptr) << "Der Baum des Quell-Panels wurde nicht gefunden.";

    tree->SelectItem(tree->GetRootItem());  // nothing belonging to the SyncItem selected yet: still grayed out
    pump();
    EXPECT_FALSE(edit_and_delete_enabled_for(*source_canvas))
        << "Das Kontextmenue sollte ohne Auswahl eines SyncItem deaktiviert sein.";

    const wxTreeItemId source_item = find_tree_item_for_path(*tree, GuiTestSandbox::source_dir());
    ASSERT_TRUE(source_item.IsOk()) << "Der Quellordner der Synchronisation fehlt im Baum.";
    tree->SelectItem(source_item);
    pump();
    EXPECT_TRUE(edit_and_delete_enabled_for(*source_canvas))
        << "Das Kontextmenue sollte bedienbar sein, wenn der Quellordner des SyncItem ausgewaehlt ist.";
}

TEST_F(GuiTest, DoppelklickImBaumOeffnetDieSynchronisation)  // [TreeViewContextMenuTest.md#keys-and-double-click]
{
    ASSERT_TRUE(add_sync_item(main_window(), sandbox_sync()));
    const SourceTree source(main_window());
    ASSERT_TRUE(source.item.IsOk()) << "Der Quellordner der Synchronisation fehlt im Baum.";

    const SyncItemInput edited = with_new_source(sandbox_sync());
    ModalDialogWatcher::instance().expect(txt::edit_synchronisation(), fill_sync_item_dialog(edited));
    ASSERT_TRUE(click_on(*source.tree, source.item, true)) << "Der Quellordner ließ sich nicht doppelt anklicken.";
    pump();

    EXPECT_EQ(source_in_config(), edited.source.ToStdWstring()) << "Der Doppelklick öffnete keinen Dialog oder die Änderung kam nicht an.";
}

TEST_F(GuiTest, EnterImBaumOeffnetDieSynchronisation)  // [TreeViewContextMenuTest.md#keys-and-double-click]
{
    ASSERT_TRUE(add_sync_item(main_window(), sandbox_sync()));
    const SourceTree source(main_window());
    ASSERT_TRUE(source.item.IsOk()) << "Der Quellordner der Synchronisation fehlt im Baum.";
    ASSERT_TRUE(click_on(*source.tree, source.item));

    const SyncItemInput edited = with_new_source(sandbox_sync());
    ModalDialogWatcher::instance().expect(txt::edit_synchronisation(), fill_sync_item_dialog(edited));
    ASSERT_TRUE(press_return());
    pump();

    EXPECT_EQ(source_in_config(), edited.source.ToStdWstring()) << "Enter öffnete keinen Dialog oder die Änderung kam nicht an.";
}

TEST_F(GuiTest, EntfImBaumLoeschtNachRueckfrage)  // [TreeViewContextMenuTest.md#keys-and-double-click]
{
    ASSERT_TRUE(add_sync_item(main_window(), sandbox_sync()));
    const SourceTree source(main_window());
    ASSERT_TRUE(source.item.IsOk()) << "Der Quellordner der Synchronisation fehlt im Baum.";
    ASSERT_TRUE(click_on(*source.tree, source.tree->GetItemParent(source.item)));
    ASSERT_TRUE(press_delete());
    pump();
    ASSERT_TRUE(Config::instance().find_by_name(sync_item_name.ToStdWstring()).has_value()) << "Entf auf einem bloßen Ordner hat gelöscht.";
    EXPECT_TRUE(ModalDialogWatcher::instance().answered_messages().empty()) << "Entf auf einem bloßen Ordner hat etwas gefragt.";

    ASSERT_TRUE(click_on(*source.tree, source.item));
    ModalDialogWatcher::instance().answer(translation::translate("confirm_delete_title"), wxID_YES);
    ASSERT_TRUE(press_delete());
    pump();

    ASSERT_EQ(ModalDialogWatcher::instance().answered_messages().size(), 1u) << "Es wurde ohne Rückfrage gelöscht.";
    EXPECT_FALSE(Config::instance().find_by_name(sync_item_name.ToStdWstring()).has_value()) << "Die Synchronisation steht noch in der Konfiguration.";
}

}
