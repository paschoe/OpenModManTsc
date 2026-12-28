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
#include "OmBase.h"
#include "OmUtilStr.h"
#include "OmUtilFs.h"

#include "OmDirNotifyPosix.h"

#include <cerrno>
#include <cstring>
#include <chrono>
#include <algorithm>
#include <filesystem>
#include <map>

#include <fcntl.h>
#include <unistd.h>
#include <sys/inotify.h>
#include <sys/stat.h>
#include <sys/select.h>

namespace fs = std::filesystem;

namespace
{
  const uint32_t OM_INOTIFY_MASK = IN_CREATE | IN_DELETE | IN_MODIFY |
    IN_MOVED_FROM | IN_MOVED_TO | IN_ATTRIB | IN_DELETE_SELF | IN_MOVE_SELF;
}

///
///  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -
///
OmDirNotify::OmDirNotify() :
  _notify_cb(nullptr),
  _user_ptr(nullptr),
  _running(false),
  _stop_requested(false),
  _inotify_fd(-1),
  _watch_fd(-1)
{
}

///
///  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -
///
OmDirNotify::~OmDirNotify()
{
  this->stopMonitor();
}

///
///  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -
///
void OmDirNotify::setCallback(Om_notifyCb notify_cb, void* user_ptr)
{
  std::lock_guard<std::mutex> lock(this->_cb_mutex);
  this->_notify_cb = notify_cb;
  this->_user_ptr = user_ptr;
}

///
///  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -
///
void OmDirNotify::stopMonitor()
{
  if(!this->_running.load())
    return;

  this->_stop_requested.store(true);

  if(this->_changes_th.joinable())
    this->_changes_th.join();

  if(this->_inotify_fd >= 0) {
    close(this->_inotify_fd);
    this->_inotify_fd = -1;
  }
  this->_watch_fd = -1;

  this->_running.store(false);
  this->_stop_requested.store(false);
  this->_path.clear();

  std::lock_guard<std::mutex> lock(this->_queue_mutex);
  this->_added_queue.clear();
}

///
///  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -
///
void OmDirNotify::startMonitor(const OmWString& path)
{
  if(this->_running.load())
    this->stopMonitor();

  const OmCString utf8_path = Om_toUTF8(path);

  this->_inotify_fd = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
  if(this->_inotify_fd < 0)
    return;

  this->_watch_fd = inotify_add_watch(this->_inotify_fd, utf8_path.c_str(), OM_INOTIFY_MASK);
  if(this->_watch_fd < 0) {
    close(this->_inotify_fd);
    this->_inotify_fd = -1;
    return;
  }

  this->_path = path;
  this->_stop_requested.store(false);
  this->_running.store(true);
  this->_changes_th = std::thread(&OmDirNotify::_changes_run_fn, this);
}

///
///  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -
///
void OmDirNotify::_dispatch(OmNotify notify, const OmWString& path)
{
  Om_notifyCb cb;
  void* user_ptr;
  {
    std::lock_guard<std::mutex> lock(this->_cb_mutex);
    cb = this->_notify_cb;
    user_ptr = this->_user_ptr;
  }
  if(cb)
    cb(user_ptr, notify, reinterpret_cast<uint64_t>(path.c_str()));
}

///
///  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -
///
void OmDirNotify::_access_check_add(const OmWString& path)
{
  std::lock_guard<std::mutex> lock(this->_queue_mutex);
  if(std::find(this->_added_queue.begin(), this->_added_queue.end(), path) == this->_added_queue.end())
    this->_added_queue.push_back(path);
}

///
///  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -
///
bool OmDirNotify::_access_check_try(const OmWString& path)
{
  const OmCString utf8_path = Om_toUTF8(path);

  struct stat st;
  if(stat(utf8_path.c_str(), &st) != 0)
    return false;

  if(S_ISDIR(st.st_mode))
    return true;

  // Try to open for writing to ensure the file is not still being written.
  const int fd = open(utf8_path.c_str(), O_WRONLY | O_NONBLOCK);
  if(fd < 0)
    return false;

  close(fd);
  return true;
}

///
///  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -  -
///
void OmDirNotify::_changes_run_fn()
{
  char buffer[64 * 1024] __attribute__((aligned(__alignof__(struct inotify_event))));

  // Map watch descriptor to its directory path
  std::map<int, OmWString> watch_paths;
  watch_paths[this->_watch_fd] = this->_path;

  // Add watches for all existing subdirectories (recursive).
  // inotify is not recursive natively.
  {
    const fs::path root(Om_toUTF8(this->_path));
    std::error_code ec;
    for(auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec);
        it != fs::recursive_directory_iterator(); it.increment(ec)) {
      if(ec) { ec.clear(); continue; }
      if(!it->is_directory(ec) || ec) continue;
      const OmCString sub_utf8 = it->path().string();
      const int wd = inotify_add_watch(this->_inotify_fd, sub_utf8.c_str(), OM_INOTIFY_MASK);
      if(wd >= 0)
        watch_paths[wd] = Om_toUTF16(sub_utf8);
    }
  }

  // Paths dispatched as OM_NOTIFY_ALTERED in the current batch, for coalescing
  OmWStringArray batch_modified;

  while(!this->_stop_requested.load()) {

    // Retry access check on pending created items
    OmWStringArray ready_created;
    {
      std::lock_guard<std::mutex> lock(this->_queue_mutex);
      size_t i = this->_added_queue.size();
      while(i--) {
        if(this->_access_check_try(this->_added_queue[i])) {
          ready_created.push_back(this->_added_queue[i]);
          this->_added_queue.erase(this->_added_queue.begin() + i);
        }
      }
    }
    for(const OmWString& path : ready_created)
      this->_dispatch(OM_NOTIFY_CREATED, path);

    // Wait for events with a short timeout for stop checks and access retries
    fd_set readfds;
    FD_ZERO(&readfds);
    FD_SET(this->_inotify_fd, &readfds);

    struct timeval timeout;
    timeout.tv_sec = 0;
    timeout.tv_usec = 50 * 1000; // 50 ms

    const int ready = select(this->_inotify_fd + 1, &readfds, nullptr, nullptr, &timeout);
    if(ready <= 0)
      continue;

    const ssize_t len = read(this->_inotify_fd, buffer, sizeof(buffer));
    if(len <= 0)
      continue;

    batch_modified.clear();

    for(const char* ptr = buffer; ptr < buffer + len; ) {
      const struct inotify_event* event = reinterpret_cast<const struct inotify_event*>(ptr);
      ptr += sizeof(struct inotify_event) + event->len;

      const auto it = watch_paths.find(event->wd);
      if(it == watch_paths.end())
        continue;

      const OmWString& dir_path = it->second;

      // Full path of the affected item
      OmWString item_path;
      if(event->len > 0 && event->name[0] != '\0')
        Om_concatPaths(item_path, dir_path, Om_toUTF16(event->name));
      else
        item_path = dir_path;

      // Map subitem events to the direct child of the monitored root,
      // matching the Win32 __get_item_name behavior: events inside a
      // subdirectory are reported as modifications of that subdirectory
      // (the direct child of root), not as events on the nested item.
      const bool is_subitem = (dir_path != this->_path);
      OmWString notify_path = item_path;
      if(is_subitem) {
        OmWString relative = item_path.substr(this->_path.size());
        if(!relative.empty() && (relative[0] == L'/' || relative[0] == L'\\'))
          relative = relative.substr(1);
        const size_t sep = relative.find_first_of(L"/\\");
        const OmWString direct_child = (sep == OmWString::npos) ? relative : relative.substr(0, sep);
        Om_concatPaths(notify_path, this->_path, direct_child);
      }

      if(event->mask & (IN_CREATE | IN_MOVED_TO)) {
        if(event->mask & IN_ISDIR) {
          // Watch newly created directories recursively
          const OmCString item_utf8 = Om_toUTF8(item_path);
          const int new_wd = inotify_add_watch(this->_inotify_fd, item_utf8.c_str(), OM_INOTIFY_MASK);
          if(new_wd >= 0)
            watch_paths[new_wd] = item_path;
        }
        if(is_subitem) {
          if(std::find(batch_modified.begin(), batch_modified.end(), notify_path) == batch_modified.end()) {
            batch_modified.push_back(notify_path);
            this->_dispatch(OM_NOTIFY_ALTERED, notify_path);
          }
        } else {
          this->_access_check_add(item_path);
        }
      }
      else if(event->mask & (IN_DELETE | IN_MOVED_FROM)) {
        if(event->mask & IN_ISDIR) {
          inotify_rm_watch(this->_inotify_fd, event->wd);
          watch_paths.erase(event->wd);
        }
        if(is_subitem) {
          if(std::find(batch_modified.begin(), batch_modified.end(), notify_path) == batch_modified.end()) {
            batch_modified.push_back(notify_path);
            this->_dispatch(OM_NOTIFY_ALTERED, notify_path);
          }
        } else {
          this->_dispatch(OM_NOTIFY_DELETED, item_path);
        }
      }
      else if(event->mask & (IN_MODIFY | IN_ATTRIB)) {
        if(std::find(batch_modified.begin(), batch_modified.end(), notify_path) == batch_modified.end()) {
          batch_modified.push_back(notify_path);
          this->_dispatch(OM_NOTIFY_ALTERED, notify_path);
        }
      }
      else if(event->mask & (IN_DELETE_SELF | IN_MOVE_SELF)) {
        inotify_rm_watch(this->_inotify_fd, event->wd);
        watch_paths.erase(event->wd);
      }
    }
  }
}
