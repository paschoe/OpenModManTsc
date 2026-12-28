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
  along with Open Mod Manager. If not, see <http://www.gnu.org/licenses/>.
*/
#ifndef OMCONNECT_H
#define OMCONNECT_H

#include "OmBase.h"

#ifdef _WIN32
#ifdef OM_ENABLE_NET
#include "OmBaseWin.h"
#endif
#else
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>
#include <cstdio>
#endif

/// \brief Network socket object
///
/// Class to manage network download and requests.
///
class OmConnect
{
  public: ///           - - - - - - - - - - - - - - - - - - - - - - - - - - - -

    /// \brief Constructor.
    ///
    /// Default constructor.
    ///
    OmConnect();

    /// \brief Destructor.
    ///
    /// Default destructor.
    ///
    ~OmConnect();

    /// \brief Http Get request data
    ///
    /// Send an HTTP GET request then return received data once done. This
    /// function does not use thread and block until response or time out.
    ///
    /// \param[in] url          : Target URL for HTTP request.
    /// \param[in] reponse      : Pointer to string to receive response data
    /// \param[in] limit        : Download max rate in bytes per seconds (0 for no limit)
    ///
    /// \return Result code of the request
    ///
    OmResult requestHttpGet(const OmWString& url, OmCString* reponse, uint32_t rate = 0);

    /// \brief Http Get request once
    ///
    /// Send an HTTP GET request then provides received data once done.
    ///
    /// \param[in] url          : Target URL for HTTP request.
    /// \param[in] response_cb  : Callback to get request response data.
    /// \param[in] user_ptr     : Custom pointer to pass to callback.
    /// \param[in] limit        : Download max rate in bytes per seconds (0 for no limit)
    ///
    /// \return True if request sent, false if a previous request still performing.
    ///
    bool requestHttpGet(const OmWString& url, Om_responseCb response_cb = nullptr, void* user_ptr = nullptr, uint32_t rate = 0);

    /// \brief Http Get request download
    ///
    /// Send an HTTP GET request to download file at specified location
    ///
    /// \param[in] url          : Target URL for HTTP request.
    /// \param[in] path         : Download destination file path.
    /// \param[in] resume       : Resume download and append data to existing destination file.
    /// \param[in] result_cb    : Callback to get request result.
    /// \param[in] download_cb  : Callback for download progression.
    /// \param[in] user_ptr     : Custom pointer to pass to callback
    /// \param[in] limit        : Download max rate in bytes per seconds (0 for no limit)
    ///
    /// \return True if request sent, false if a previous request still performing.
    ///
    bool requestHttpGet(const OmWString& url, const OmWString& path, bool resume, Om_resultCb result_cb = nullptr, Om_downloadCb download_cb = nullptr, void* user_ptr = nullptr, uint32_t rate = 0);

    /// \brief Http Get request download
    ///
    /// Send an HTTP GET request to download file at specified location
    ///
    /// \param[in] url          : Target URL for HTTP request.
    /// \param[in] hfile        : Download destination file handle.
    /// \param[in] resume       : Resume download and append data to existing destination file.
    /// \param[in] result_cb    : Callback to get request result.
    /// \param[in] download_cb  : Callback for download progression.
    /// \param[in] user_ptr     : Custom pointer to pass to callback
    /// \param[in] limit        : Download max rate in bytes per seconds (0 for no limit)
    ///
    /// \return True if request sent, false if a previous request still performing.
    ///
    bool requestHttpGet(const OmWString& url, void* hfile, bool resume, Om_resultCb result_cb = nullptr, Om_downloadCb download_cb = nullptr, void* user_ptr = nullptr, uint32_t rate = 0);

    /// \brief Http Get response code
    ///
    /// Returns HTTP GET request response code of the last performed request.
    ///
    /// \return HTTP response code
    ///
    int32_t httpGetResponse() const {
      return this->_req_response;
    }

    /// \brief Checks whether is performing
    ///
    /// Check whether this instance is currently performing request/transfer
    ///
    /// \return True if instance is performing, false otherwise
    ///
    bool isPerforming() const;

    /// \brief Abort request
    ///
    /// Force to abort the currently performing request if any.
    ///
    void abortRequest();

    /// \brief Get last error string.
    ///
    /// Returns the string of the last performing request error.
    ///
    /// \return Request perform error string.
    ///
    OmWString lastError() const;

    /// \brief Clear instance.
    ///
    /// Reset and free all parameters and data.
    ///
    void clear();

  private: ///          - - - - - - - - - - - - - - - - - - - - - - - - - - - -

    void*               _heasy;

    void*               _hmult;

    OmCString           _req_url;

    uint32_t            _req_result;

    uint32_t            _req_response;

    void*               _req_user_ptr;

    Om_responseCb       _req_response_cb;

    Om_resultCb         _req_result_cb;

    Om_downloadCb       _req_download_cb;

#ifdef _WIN32
    bool                _req_abort;
#else
    std::atomic<bool>   _req_abort;

    std::atomic<bool>   _perform_active;
#endif

    int64_t             _req_max_rate;

    uint8_t*            _get_data_buf;

    uint64_t            _get_data_len;

    uint64_t            _get_data_cap;

    void*               _get_file_hnd;  //< HANDLE on Win32, FILE* on POSIX

    bool                _get_file_own;

    uint32_t            _rate_accu;

#ifdef _WIN32
    double              _rate_time;
#else
    std::chrono::steady_clock::time_point _rate_time;
#endif

    int64_t             _progress_off;

    int64_t             _progress_tot;

    int64_t             _progress_now;

    double              _progress_bps;

#ifdef _WIN32
    void*               _perform_hth;

    void*               _perform_hwo;
#else
    std::thread         _perform_th;

    std::mutex          _perform_mutex;
#endif

#ifdef OM_ENABLE_NET

#ifdef _WIN32
    static DWORD WINAPI _perform_run_fn(void*);

    static VOID WINAPI  _perform_end_fn(void*,uint8_t);
#else
    static void         _perform_run_fn(void*);

    static void         _perform_end_fn(void*);
#endif

    static size_t       _perform_write_mem_fn(char*, size_t, size_t, void*);

    static size_t       _perform_write_fio_fn(char*, size_t, size_t, void*);

    static int          _perform_progress_fn(void*, int64_t, int64_t, int64_t, int64_t);

#endif // OM_ENABLE_NET
};

#endif // OMCONNECT_H
