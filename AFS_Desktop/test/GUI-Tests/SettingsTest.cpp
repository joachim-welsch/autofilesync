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
#include "SandboxTree.h"
#include "RestoredSettings.h"
#include "SettingsDialogDriver.h"
#include "SettingsDialog.h"
#include <wx/spinctrl.h>
#include "UserActions.h"
#include <fstream>
#include <wx/html/helpctrl.h>
#include <wx/taskbar.h>
#include <sstream>
#ifdef _WIN32
#include <wx/msw/registry.h>
#endif
#include <UtilitiesConfig.h>
import afs_desktop.id;
import afs_desktop.text_resources;
import afs_desktop.utilwx;
import afs_core.config;
import afs_core.file_delete;
import afs_core.parallel_sync;
import utilities.recycle_bin;

using namespace AFS_Core;

namespace fs = std::filesystem;
using utilwx::tul;

namespace guitest {
namespace {

wxString help_book_title(MainWindow &window)
{
  const wxHtmlBookRecArray &books =
      dynamic_cast<wxHtmlHelpController &>(window.get_help_controller())
          .GetHelpData()
          ->GetBookRecArray();
  return books.empty() ? wxString() : books[0].GetTitle();
}

void apply_settings(MainWindow &window, const SettingsInput &input)
{
  ModalDialogWatcher::instance().expect(txt::settings(),
                                        fill_settings_dialog(input));
  activate_menu_item(window, tul(id::EditSettings));
  pump();
}

class RestoredLanguage { // [SettingsTest.md#RestoredLanguage]
public:
  explicit RestoredLanguage(MainWindow &window) : window_(window) {}
  ~RestoredLanguage()
  {
    if (Config::instance().settings().language().empty())
      return;
    SettingsInput system;
    system.language = translation::translate("language_system");
    apply_settings(window_, system);
  }
  RestoredLanguage(const RestoredLanguage &) = delete;
  RestoredLanguage &operator=(const RestoredLanguage &) = delete;

private:
  MainWindow &window_;
};

#ifdef _WIN32
const wxString RUN_KEY =
    "HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Run";
const wxString RUN_VALUE = "AutoFileSync";

class RestoredRunEntry { // [SettingsTest.md#RestoredRunEntry]
public:
  RestoredRunEntry() : key_(RUN_KEY), had_(key_.HasValue(RUN_VALUE))
  {
    if (had_)
      key_.QueryValue(RUN_VALUE, command_);
  }
  ~RestoredRunEntry()
  {
    if (had_)
      key_.SetValue(RUN_VALUE, command_);
    else if (key_.HasValue(RUN_VALUE))
      key_.DeleteValue(RUN_VALUE);
  }
  std::optional<wxString> command() const
  {
    wxString command;
    return key_.HasValue(RUN_VALUE) && key_.QueryValue(RUN_VALUE, command)
               ? std::optional(command)
               : std::nullopt;
  }

private:
  wxRegKey key_;
  bool had_;
  wxString command_;
};
#endif

} // namespace

TEST_F(
    GuiTest,
    EinstellungenKommenInDieKonfiguration) // [SettingsTest.md#EinstellungenKommenInDieKonfiguration]
{
  const RestoredSettings restored;
  const Settings &settings = Config::instance().settings();
  ASSERT_FALSE(settings.start_sync_at_start());
  ASSERT_FALSE(settings.start_minimized());
  ASSERT_FALSE(settings.show_infos());
  SettingsInput input;
  input.start_sync_at_start = true;
  input.start_minimized = true;
  input.show_errors = true;
  input.show_warnings = true;
  input.show_infos = true;

  apply_settings(main_window(), input);

  EXPECT_TRUE(settings.start_sync_at_start());
  EXPECT_TRUE(settings.start_minimized());
  EXPECT_TRUE(settings.show_errors());
  EXPECT_TRUE(settings.show_warnings());
  EXPECT_TRUE(settings.show_infos());
  EXPECT_FALSE(Config::instance().changed())
      << "Die geänderten Einstellungen wurden nicht sofort gespeichert.";
  std::ostringstream saved_file;
  saved_file << std::ifstream(GuiTestSandbox::config_file()).rdbuf();
  EXPECT_NE(saved_file.str().find("\"ShowInfos\": \"true\""), std::string::npos)
      << "Die Einstellung steht nicht in der Datei.";
}

TEST_F(
    GuiTest,
    SpracheSchaltetSofortUmUndKommtInDieKonfiguration) // [SettingsTest.md#SpracheSchaltetSofortUmUndKommtInDieKonfiguration]
{
  const RestoredSettings restored;
  ASSERT_TRUE(Config::instance().settings().language().empty());
  const RestoredLanguage system_language(main_window());
  const wxString book_before = help_book_title(main_window());
  SettingsInput english;
  english.language = "English";

  apply_settings(main_window(), english);

  EXPECT_EQ(Config::instance().settings().language(), "en");
  EXPECT_EQ(main_window().GetMenuBar()->GetMenuLabelText(0), "File")
      << "Das Menü wurde nicht sofort umgestellt.";
  EXPECT_EQ(main_window().GetToolBar()->GetToolShortHelp(tul(id::EditSettings)),
            "Global settings")
      << "Die Werkzeugleiste wurde nicht umgestellt.";
  std::ostringstream saved_file;
  saved_file << std::ifstream(GuiTestSandbox::config_file()).rdbuf();
  EXPECT_NE(saved_file.str().find("\"Language\": \"en\""), std::string::npos)
      << "Die Sprache steht nicht in der Datei.";
  EXPECT_EQ(help_book_title(main_window()), "AutoFileSync Help")
      << "Die Hilfe blieb in der alten Sprache."; // [SettingsTest.md#help-follows-language]

  SettingsInput system;
  system.language = translation::translate("language_system");
  apply_settings(main_window(), system);

  EXPECT_TRUE(Config::instance().settings().language().empty());
  EXPECT_EQ(main_window().GetMenuBar()->GetMenuLabel(0),
            translation::translate("menu_file"))
      << "Die Sprache des Betriebssystems kam nicht zurück.";
  EXPECT_EQ(help_book_title(main_window()), book_before)
      << "Die Hilfe kam nicht in die Sprache des Betriebssystems zurück.";
}

TEST_F(
    GuiTest,
    WerkzeugleisteZahnradOeffnetEinstellungen) // [SettingsTest.md#WerkzeugleisteZahnradOeffnetEinstellungen]
{
  ModalDialogWatcher::instance().answer(txt::settings(), wxID_CANCEL);

  ASSERT_TRUE(activate_toolbar_tool(main_window(), tul(id::EditSettings)))
      << "Die Werkzeugleiste hat kein Zahnrad.";
  pump();

  EXPECT_FALSE(ModalDialogWatcher::instance().has_pending_expectations())
      << "Das Zahnrad öffnete die globalen Einstellungen nicht.";
  EXPECT_TRUE(ModalDialogWatcher::instance().unexpected_dialogs().empty());
}

TEST_F(
    GuiTest,
    MinimierenStattSchliessenVerstecktAnstattZuBeenden) // [SettingsTest.md#MinimierenStattSchliessenVerstecktAnstattZuBeenden]
{
  const RestoredSettings restored;
  SettingsInput input;
  input.minimize_instead_of_close = true;
  apply_settings(main_window(), input);
  ASSERT_TRUE(Config::instance().settings().minimize_instead_of_close());
  ASSERT_TRUE(main_window().IsShown());

  main_window().Close();
  pump();

  EXPECT_EQ(
      !main_window().IsShown(),
      wxTaskBarIcon::IsAvailable()) // [SettingsTest.md#hidden-only-with-tray]
      << "Das Fenster darf beim Schließen nur versteckt werden, wenn ein "
         "Tray-Symbol es zurückholen kann.";
  EXPECT_NE(wxTheApp->GetTopWindow(), nullptr)
      << "Das Fenster wurde trotz Einstellung zerstört.";
  main_window().Iconize(false);
  main_window().Show();
  pump();
  EXPECT_TRUE(main_window().IsShown());
}

TEST_F(GuiTest,
       UebertragungsgrenzeWirdUebernommen) // [SettingsTest.md#transfer-limit]
{
  const RestoredSettings restored;
  ASSERT_EQ(Config::instance().settings().transfer_limit_kb(), 0u)
      << "Die Vorgabe ist nicht \"unbegrenzt\".";
  SettingsInput input;
  input.transfer_limit_kb = 500;

  apply_settings(main_window(), input);

  EXPECT_EQ(Config::instance().settings().transfer_limit_kb(), 500u);
}

TEST_F(
    GuiTest,
    PapierkorbFristWirdUebernommenUndGiltNurMitPapierkorb) // [SettingsTest.md#recycle-bin-days]
{
  const RestoredSettings restored;
  ASSERT_EQ(Config::instance().settings().recycle_bin_days(), 0u)
      << "Die Vorgabe ist nicht \"unbegrenzt\".";
  SettingsInput input;
  input.recycle_bin_days = 90;
  apply_settings(main_window(), input);
  EXPECT_EQ(Config::instance().settings().recycle_bin_days(), 90u);

  ModalDialogWatcher::instance().expect(txt::settings(), [](wxDialog &dialog) {
    wxWindow *days = find(dialog, ID_RECYCLEBIN_DAYS_SPIN);
    EXPECT_TRUE(wait_until([&dialog] { return dialog.IsShownOnScreen(); }));
    EXPECT_EQ(static_cast<wxSpinCtrl *>(days)->GetValue(), 90)
        << "Der Dialog zeigt die gespeicherte Frist nicht.";
    EXPECT_TRUE(days->IsEnabled());
    EXPECT_TRUE(select_radio_option(find(dialog, ID_DELETE_MODE_RADIO), 1));
    EXPECT_FALSE(days->IsEnabled())
        << "Die Frist bleibt bei \"Endgültig löschen\" bedienbar.";
    dialog.EndModal(wxID_CANCEL);
  });
  activate_menu_item(main_window(), tul(id::EditSettings));
  pump();
}

TEST_F(
    GuiTest,
    EndgueltigLoeschenLoeschtOhnePapierkorb) // [SettingsTest.md#EndgueltigLoeschenLoeschtOhnePapierkorb]
{
  const RestoredSettings restored;
  const SandboxTree tree(GuiTestSandbox::root() / "endgueltig",
                         {{"weg.txt", "x"}});
  SettingsInput input;
  input.delete_mode = DeleteMode::Permanent;
  apply_settings(main_window(), input);
  ASSERT_EQ(Config::instance().settings().delete_mode(), DeleteMode::Permanent);
  const std::size_t items_before = RecycleBin::instance().list_items().size();

  ASSERT_TRUE(delete_file(tree.path("weg.txt").wstring()));

  EXPECT_FALSE(tree.exists("weg.txt"));
  EXPECT_EQ(RecycleBin::instance().list_items().size(), items_before)
      << "Die Datei landete trotz \"Endgültig löschen\" im Papierkorb.";
}

#ifdef _WIN32
TEST_F(GuiTest,
       AutostartSchreibtRunEintrag) // [SettingsTest.md#RestoredRunEntry]
{
  const RestoredSettings restored;
  const RestoredRunEntry run_entry;
  SettingsInput input;
  input.autostart = true;
  apply_settings(main_window(), input);

  const std::optional<wxString> command = run_entry.command();
  ASSERT_TRUE(command.has_value()) << "Der Run-Eintrag wurde nicht angelegt.";
  EXPECT_TRUE(command->Lower().Contains("guitests.exe"))
      << "Der Run-Eintrag zeigt nicht auf das laufende Programm: " << *command;

  input.autostart = false;
  apply_settings(main_window(), input);
  EXPECT_FALSE(run_entry.command().has_value())
      << "Der Run-Eintrag blieb nach dem Abwählen stehen.";
}
#endif

TEST_F(GuiTest,
       GleichzeitigeLaeufeWerdenUebernommen) // [SettingsTest.md#parallel]
{
  const RestoredSettings restored;
  const Settings &settings = Config::instance().settings();
  ASSERT_FALSE(settings.parallel_sync()) << "Die Vorgabe ist nicht \"aus\".";
  ASSERT_EQ(settings.worker_threads(), 0u)
      << "Die Vorgabe ist nicht \"automatisch\".";
  SettingsInput input;
  input.parallel_sync = true;
  input.worker_threads = 2;

  apply_settings(main_window(), input);

  EXPECT_TRUE(settings.parallel_sync());
  EXPECT_EQ(settings.worker_threads(), 2u);
  std::ostringstream saved_file;
  saved_file << std::ifstream(GuiTestSandbox::config_file()).rdbuf();
  EXPECT_NE(saved_file.str().find("\"ParallelSync\": \"true\""),
            std::string::npos)
      << "Die Einstellung steht nicht in der Datei.";
  EXPECT_NE(saved_file.str().find("\"WorkerThreads\": \"2\""),
            std::string::npos);

  SettingsInput automatic;
  automatic.worker_threads = 0;
  apply_settings(main_window(), automatic);

  EXPECT_TRUE(settings.parallel_sync());
  EXPECT_EQ(settings.worker_threads(), 0u);
}

TEST_F(
    GuiTest,
    AnzahlGleichzeitigerLaeufeGiltNurMitHaken) // [SettingsTest.md#parallel-choice]
{
  const RestoredSettings restored;
  ModalDialogWatcher::instance().expect(txt::settings(), [](wxDialog &dialog) {
    auto *workers =
        dynamic_cast<wxChoice *>(find(dialog, ID_WORKER_THREADS_CHOICE));
    EXPECT_TRUE(wait_until([&dialog] { return dialog.IsShownOnScreen(); }));
    ASSERT_NE(workers, nullptr);
    EXPECT_FALSE(workers->IsEnabled())
        << "Die Anzahl ist ohne Haken bedienbar.";
    EXPECT_EQ(workers->GetSelection(), 0);
    EXPECT_TRUE(workers->GetString(0).Contains(
        wxString::Format("%u", parallel_sync::automatic_workers())))
        << "\"Automatisch\" nennt die Anzahl nicht: " << workers->GetString(0);
    EXPECT_EQ(workers->GetString(1), "2");
    EXPECT_EQ(workers->GetString(workers->GetCount() - 1),
              wxString::Format("%u", parallel_sync::max_workers()));
    EXPECT_TRUE(set_check_box(find(dialog, ID_PARALLEL_SYNC_CHECK), true));
    EXPECT_TRUE(workers->IsEnabled())
        << "Die Anzahl bleibt trotz Haken gesperrt.";
    dialog.EndModal(wxID_CANCEL);
  });

  activate_menu_item(main_window(), tul(id::EditSettings));
  pump();

  EXPECT_FALSE(Config::instance().settings().parallel_sync())
      << "Abbrechen hat den Haken übernommen.";
}

TEST_F(
    GuiTest,
    EineZuGrosseAnzahlBleibtOhneAenderungErhalten) // [SettingsTest.md#parallel-kept]
{
  const RestoredSettings restored;
  Config::instance().settings().parallel_sync(true);
  Config::instance().settings().worker_threads(500);
  SettingsInput input;
  input.show_infos = true;

  apply_settings(main_window(), input);

  EXPECT_TRUE(Config::instance().settings().show_infos());
  EXPECT_EQ(Config::instance().settings().worker_threads(), 500u)
      << "OK hat eine Anzahl überschrieben, die der Dialog nur nicht anzeigen "
         "kann.";
}

} // namespace guitest
