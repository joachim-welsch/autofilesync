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
#include "PairComputerDialog.h"
#include "PairDeviceDialog.h"
#include <UtilitiesConfig.h>
import afs_desktop.utilwx;
import afs_core.config;
import afs_core.device_link;
import utilities.translation;

using namespace AFS_Core;
using translation::translate;

namespace {
constexpr int TIMER_MILLISECONDS = 500;
constexpr int TEXT_WIDTH = 460;
constexpr int CODE_POINTS = 22;
} // namespace

wxString
pair_result_text(peer::PairResult result) // [PairComputerDialog.md#results]
{
  using peer::PairResult;
  switch (result) {
  case PairResult::NotFound:
    return translate("pair_computer_not_found");
  case PairResult::WrongCode:
    return translate("pair_computer_wrong_code");
  case PairResult::Closed:
    return translate("pair_computer_closed");
  case PairResult::SameComputer:
    return translate("pair_computer_same");
  case PairResult::Paired:
  case PairResult::Failed:
    break;
  }
  return translate("pair_computer_failed");
}

void PairComputerDialog::bind_events()
{
  Bind(wxEVT_TIMER, &PairComputerDialog::on_timer, this, ID_PAIRCOMPUTER_TIMER);
  Bind(wxEVT_BUTTON, &PairComputerDialog::on_connect, this,
       ID_PAIRCOMPUTER_CONNECT);
  Bind(wxEVT_BUTTON, &PairComputerDialog::on_close_button, this, wxID_CLOSE);
}

PairComputerDialog::PairComputerDialog(wxWindow *parent, wxWindowID id,
                                       const wxString &title)
    : wxDialog(parent, id, title, wxDefaultPosition, wxDefaultSize,
               wxDEFAULT_DIALOG_STYLE),
      timer_(this, ID_PAIRCOMPUTER_TIMER)
{
  bind_events();
  wxBoxSizer *main_sizer = new wxBoxSizer(wxVERTICAL);
  wxStaticText *intro =
      new wxStaticText(this, wxID_STATIC, translate("pair_computer_intro"));
  intro->Wrap(FromDIP(TEXT_WIDTH));
  main_sizer->Add(intro, 0, wxALL, 10);
  main_sizer->Add(own_code_box(), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM,
                  10);
  main_sizer->Add(other_code_box(), 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM,
                  10);
  status_ = new wxStaticText(this, ID_PAIRCOMPUTER_STATUS,
                             translate("pair_computer_waiting"));
  status_->SetFont(status_->GetFont().Bold());
  main_sizer->Add(status_, 0, wxLEFT | wxRIGHT | wxBOTTOM, 10);
  wxStaticText *trust = new wxStaticText(
      this, wxID_STATIC,
      translate("pair_computer_trust")); // [PairComputerDialog.md#trust]
  trust->SetForegroundColour(
      wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
  trust->Wrap(FromDIP(TEXT_WIDTH));
  main_sizer->Add(trust, 0, wxLEFT | wxRIGHT | wxBOTTOM, 10);
  main_sizer->Add(CreateStdDialogButtonSizer(wxCLOSE), 0, wxEXPAND | wxALL, 10);
  SetEscapeId(wxID_CLOSE);
  SetSizer(main_sizer);
  show_offer();
  connect_button_->SetDefault();
  other_code_->SetFocus();
  Fit();
  Centre();
  timer_.Start(TIMER_MILLISECONDS);
}

PairComputerDialog::~PairComputerDialog()
{
  timer_.Stop();
  DeviceLink &link = DeviceLink::instance();
  link.pairing().end(); // [PairDeviceDialog.md#token-ends-with-the-dialog]
  if (Config::instance().devices_snapshot().empty() && link.running())
    link.stop(); // [PairDeviceDialog.md#link-lifetime]
}

wxSizer *PairComputerDialog::own_code_box() // [PairComputerDialog.md#own-code]
{
  wxStaticBoxSizer *box =
      new wxStaticBoxSizer(wxVERTICAL, this, translate("pair_computer_this"));
  wxWindow *parent = box->GetStaticBox();
  own_code_ = new wxStaticText(parent, ID_PAIRCOMPUTER_OWN_CODE, wxEmptyString);
  wxFont font = own_code_->GetFont().Bold();
  font.SetPointSize(CODE_POINTS);
  own_code_->SetFont(font);
  box->Add(own_code_, 0, wxALIGN_CENTER_HORIZONTAL | wxALL, 6);
  details_ = new wxStaticText(parent, wxID_STATIC, wxEmptyString);
  details_->SetForegroundColour(
      wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
  box->Add(details_, 0, wxLEFT | wxRIGHT | wxBOTTOM, 6);
  return box;
}

wxSizer *
PairComputerDialog::other_code_box() // [PairComputerDialog.md#other-code]
{
  wxStaticBoxSizer *box =
      new wxStaticBoxSizer(wxVERTICAL, this, translate("pair_computer_other"));
  wxWindow *parent = box->GetStaticBox();
  wxFlexGridSizer *grid = new wxFlexGridSizer(2, FromDIP(8), FromDIP(8));
  grid->AddGrowableCol(1);
  grid->Add(new wxStaticText(parent, wxID_STATIC,
                             utilwx::field_label("pair_computer_code")),
            0, wxALIGN_CENTER_VERTICAL);
  other_code_ = new wxTextCtrl(parent, ID_PAIRCOMPUTER_OTHER_CODE);
  grid->Add(other_code_, 1, wxEXPAND);
  grid->Add(new wxStaticText(parent, wxID_STATIC,
                             utilwx::field_label("pair_computer_address")),
            0, wxALIGN_CENTER_VERTICAL);
  address_ = new wxTextCtrl(parent, ID_PAIRCOMPUTER_ADDRESS);
  address_->SetHint(translate(
      "pair_computer_address_hint")); // [PairComputerDialog.md#address]
  grid->Add(address_, 1, wxEXPAND);
  box->Add(grid, 0, wxEXPAND | wxALL, 6);
  connect_button_ = new wxButton(parent, ID_PAIRCOMPUTER_CONNECT,
                                 translate("pair_computer_connect"));
  box->Add(connect_button_, 0, wxALIGN_RIGHT | wxLEFT | wxRIGHT | wxBOTTOM, 6);
  return box;
}

void PairComputerDialog::show_offer() // [PairComputerDialog.md#show_offer]
{
  if (!start_device_link() &&
      !DeviceLink::instance()
           .hosted_elsewhere()) { // [PairDeviceDialog.md#hosted-elsewhere]
    own_code_->SetLabel(L"–");
    show_status(translate("pair_computer_link_unavailable"));
    return;
  }
  const PairingOffer offer = DeviceLink::instance().offer();
  own_code_->SetLabel(
      wxString::FromUTF8(grouped_code(pairing_code(offer.token))));
  wxString addresses;
  for (const auto &address : offer.addresses)
    addresses += (addresses.empty() ? "" : ", ") + wxString::FromUTF8(address);
  details_->SetLabel(translate(
      "pair_details", {wxString::FromUTF8(offer.pc_name).ToStdWstring(),
                       addresses.ToStdWstring(), std::to_wstring(offer.port)}));
  GetSizer()->Layout();
}

void PairComputerDialog::show_status(const wxString &text)
{
  status_->SetLabel(text);
  status_->Wrap(FromDIP(TEXT_WIDTH));
  Layout();
  Fit();
}

void PairComputerDialog::show_paired(
    const Device &device) // [PairComputerDialog.md#paired]
{
  paired_ = device;
  timer_.Stop();
  other_code_->Disable();
  address_->Disable();
  connect_button_->Disable();
  show_status(
      translate("pair_done", {wxString::FromUTF8(device.name).ToStdWstring()}));
}

void PairComputerDialog::on_timer(wxTimerEvent &)
{
  DeviceLink &link = DeviceLink::instance();
  if (const auto device = link.take_paired(); device && device->computer()) {
    show_paired(*device);
    return;
  }
  if (link.pairing().open()) {
    closed_ticks_ = 0;
    return;
  }
  if (++closed_ticks_ >= 2) // [PairDeviceDialog.md#renewed-code]
    show_offer();
}

void PairComputerDialog::on_connect(
    wxCommandEvent &) // [PairComputerDialog.md#connect]
{
  constexpr size_t CODE_LENGTH = 8;
  const std::string code =
      normalized_code(std::string(other_code_->GetValue().ToUTF8()));
  if (code.size() != CODE_LENGTH) {
    show_status(translate("pair_computer_code_incomplete"));
    other_code_->SetFocus();
    return;
  }
  show_status(translate("pair_computer_searching"));
  Update();
  peer::PairOutcome outcome;
  {
    wxBusyCursor wait;
    outcome = peer::pair_with(
        code, std::string(address_->GetValue().Strip(wxString::both).ToUTF8()));
  }
  if (outcome.device)
    show_paired(*outcome.device);
  else
    show_status(pair_result_text(outcome.result));
}

void PairComputerDialog::on_close_button(wxCommandEvent &)
{
  EndModal(wxID_CLOSE);
}
