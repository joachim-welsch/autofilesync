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
#include <wx/wxprec.h>
#ifndef WX_PRECOMP
#include <wx/wx.h>
#endif
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>
#include <string>
#include <cstdint>
#include <atomic>
#include <cstddef>
#include <chrono>
#include <set>
#include <variant>
#include <concepts>
#include <type_traits>
#include <utility>
import afs_core.llama_client;
import afs_core.help_knowledge;
import afs_core.sync_proposal;
import utilities.move_only_function;

class ChatDialog : public wxDialog { // [ChatDialog.md#ChatDialog]
public:
  using ApplyProposal =
      std::function<void(const AFS_Core::sync_proposal::Proposal
                             &proposal)>;      // [ChatDialog.md#ApplyProposal]
  using Situation = std::function<wxString()>; // [ChatDialog.md#Situation]
  ChatDialog(wxWindow *parent, wxWindowID id, const wxString &title,
             ApplyProposal apply_proposal, const wxString &help_book,
             Situation situation);
  ~ChatDialog() override;

private:
  struct Pending { // [ChatDialog.md#Pending]
    std::mutex mutex;
    ChatDialog *dialog = nullptr;
    std::jthread worker; // [ChatDialog.md#worker-joined]
  };

  void on_send(wxCommandEvent &);
  void on_proposal(wxCommandEvent &);
  void
  on_new_conversation(wxCommandEvent &); // [ChatDialog.md#on_new_conversation]
  void on_piece(wxThreadEvent &);
  void on_reply(wxThreadEvent &);
  void on_close(wxCloseEvent &);
  void on_input_key(wxKeyEvent &);
  void append_speaker(const wxString &speaker);
  void append_turn(const wxString &speaker, const wxString &text);
  void show_streamed(const wxString &piece);
  void replace_streamed_turn(const wxString &text);
  void show_proposal(
      const std::optional<AFS_Core::sync_proposal::Proposal> &proposal);
  void set_waiting(bool waiting);
  void show_start();
  void run_async(Utilities::MoveOnlyFunction<
                 AFS_Core::ChatReply(const AFS_Core::ChatPieceSink &)>
                     call); // [ChatDialog.md#run_async]

  wxTextCtrl *transcript_ = nullptr;
  wxTextCtrl *input_ = nullptr;
  wxButton *send_button_ = nullptr;
  wxButton *new_button_ = nullptr;
  wxButton *proposal_button_ = nullptr; // [ChatDialog.md#proposal-button]
  wxStaticText *status_ = nullptr;
  AFS_Core::ChatHistory history_;
  std::vector<AFS_Core::help_knowledge::Section> help_; // [ChatDialog.md#help_]
  bool answer_streaming_ = false; // [ChatDialog.md#answer_streaming_]
  long turn_start_ = 0;
  wxString streamed_;
  std::size_t shown_ = 0; // [ChatDialog.md#block-held-back]
  std::optional<AFS_Core::sync_proposal::Proposal> proposal_;
  ApplyProposal apply_proposal_;
  Situation situation_;
  std::shared_ptr<AFS_Core::LlamaClient> client_ =
      std::make_shared<AFS_Core::LlamaClient>(); // [ChatDialog.md#client_]
  std::shared_ptr<Pending> pending_ = std::make_shared<Pending>();

  wxDECLARE_EVENT_TABLE();
};

enum {
  ID_CHAT_INPUT = wxID_HIGHEST + 200,
  ID_CHAT_SEND,
  ID_CHAT_REPLY,
  ID_CHAT_PIECE,
  ID_CHAT_PROPOSAL,
  ID_CHAT_TRANSCRIPT, // [ChatDialog.md#ID_CHAT_TRANSCRIPT]
  ID_CHAT_NEW
};
