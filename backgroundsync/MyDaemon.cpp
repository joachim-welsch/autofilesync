/*
 * Copyright (C) 2026 Joachim Welsch <https://welsch-software.com>
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * This file is part of backgroundsync, the background service of AutoFileSync.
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
#include <tuple>
#include "MyDaemon.h"
#include <UtilitiesConfig.h>
import afs_core.config;
import afs_core.device_link;
import afs_core.synchronize;
import utilities.logging;
import utilities.stop_wait;
import utilities.translation;

using namespace AFS_Core;

MyDaemon::~MyDaemon() { stop(); }

void MyDaemon::start()
{
  if (worker_thread_.joinable())
    return;
  Config::instance().pathname(
      Config::
          get_root_pathname()); // the GUI's file, so both sync the same items
  load_config();
  worker_thread_ =
      std::jthread([this](std::stop_token stop) { run(std::move(stop)); });
}

void MyDaemon::stop()
{
  if (!worker_thread_.joinable())
    return;
  DeviceLink::instance()
      .stop(); // first: a pass it waits for needs the worker's run
  worker_thread_.request_stop();
  worker_thread_.join();
}

void MyDaemon::load_config()
{
  std::ignore = Config::instance().read(Config::instance().pathname());
  translation::set_language(
      Config::instance()
          .settings()
          .language()); // the language chosen in the GUI, also after a reload
  Logging::instance()
      .open_file(); // read() leaves the file closed when the configured name equals the default name
  if (const auto mismatch =
          translation::catalogue_mismatch()) // [MyDaemon.md#catalogue-check]
    log_warning(*mismatch);
}

void MyDaemon::reload_config()
{
  Synchronize::
      destroy(); // joins the running pass, so no item of the old configuration outlives the reload
  load_config();
  log_info(translation::translate("config_reloaded"),
           Config::instance().pathname());
  Synchronize::create(SyncType::Continuous, nullptr, SyncRole::Background);
}

void MyDaemon::run(std::stop_token stop)
{
  Synchronize::create(SyncType::Continuous, nullptr, SyncRole::Background);
  do {
    cut_log_daily_();
    if (Config::instance().file_changed_on_disk())
      reload_config();
    keep_device_link();
  } while (stop_wait::passed(stop, std::chrono::seconds(1)));
  Synchronize::destroy();
}

void MyDaemon::keep_device_link() // [MyDaemon.md#device-link]
{
  DeviceLink &link = DeviceLink::instance();
  if (link.running() || Config::instance().devices_snapshot().empty() ||
      std::chrono::steady_clock::now() < next_link_try_)
    return;
  next_link_try_ = std::chrono::steady_clock::now() + std::chrono::minutes(1);
  std::ignore = link.start(DeviceLink::default_dir());
}
