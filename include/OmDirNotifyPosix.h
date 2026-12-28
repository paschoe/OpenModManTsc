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

#include <atomic>
#include <mutex>
#include <thread>

/// \brief Directory monitoring class (POSIX/inotify backend)
///
/// Class to provide directory changes monitoring using Linux inotify.
///
/// The callback receives the full path of the changed item as \c param
/// (reinterpret_cast<const wchar_t*>(param)), matching the Win32 backend.
///
class OmDirNotify
{
  public:

    /// \brief Constructor.
    ///
    /// Default constructor.
    ///
    OmDirNotify();

    /// \brief Destructor.
    ///
    /// Stops monitoring if active.
    ///
    ~OmDirNotify();

    /// \brief Set notification callback
    ///
    /// Set callback function and custom pointer for changes notifications.
    ///
    /// \param[in] notify_cb  : Callback for changes notifications
    /// \param[in] user_ptr   : Custom pointer passed to callback
    ///
    void setCallback(Om_notifyCb notify_cb, void* user_ptr);

    /// \brief Start monitoring
    ///
    /// Starts the monitoring of the directory specified in path.
    ///
    /// \param[in] path       : Path to directory to monitor
    ///
    void startMonitor(const OmWString& path);

    /// \brief Stop monitoring
    ///
    /// Stop the currently running monitoring if any.
    ///
    void stopMonitor();

    /// \brief Check whether is monitoring
    ///
    /// Returns whether this instance is currently monitoring a directory.
    ///
    /// \return True if directory monitoring, false otherwise
    ///
    bool isMonitoring() const {
      return this->_running.load();
    }

  private: ///          - - - - - - - - - - - - - - - - - - - - - - - - - - - -

    OmWString             _path;

    Om_notifyCb           _notify_cb;

    void*                 _user_ptr;

    std::thread           _changes_th;

    std::atomic<bool>     _running;

    std::atomic<bool>     _stop_requested;

    int                   _inotify_fd;

    int                   _watch_fd;

    std::mutex            _cb_mutex;

    void                  _changes_run_fn();

    void                  _dispatch(OmNotify notify, const OmWString& path);

    /// Access-check queue: newly created items are retried until they can be
    /// opened exclusively, mirroring the Win32 _access_check_run_fn behavior
    /// so OM_NOTIFY_CREATED fires only when the file is fully available.
    OmWStringArray        _added_queue;

    std::mutex            _queue_mutex;

    void                  _access_check_add(const OmWString& path);

    bool                  _access_check_try(const OmWString& path);

};

#endif // OMDIRNOTIFYPOSIX_H
