/*
  This file is part of Open Mod Manager.

  Open Mod Manager is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  Open Mod Manager is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with Open Mod Manager.  If not, see <http://www.gnu.org/licenses/>.
*/
#ifndef OMDIRNOTIFYPOSIX_H
#define OMDIRNOTIFYPOSIX_H

#include "OmBase.h"

/// \brief No-op directory monitor for platforms without a ported backend.
///
/// The local library can still be loaded and refreshed explicitly. Live
/// filesystem notifications require a native backend for the target platform.
///
class OmDirNotify
{
  public:

    OmDirNotify() : _notify_cb(nullptr), _user_ptr(nullptr) {}

    void setCallback(Om_notifyCb notify_cb, void* user_ptr)
    {
      this->_notify_cb = notify_cb;
      this->_user_ptr = user_ptr;
    }

    void startMonitor(const OmWString&) {}

    void stopMonitor() {}

    bool isMonitoring() const { return false; }

  private:

    Om_notifyCb _notify_cb;
    void*       _user_ptr;
};

#endif // OMDIRNOTIFYPOSIX_H
