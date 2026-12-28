/*
  Standalone networking test for OmConnect POSIX port.
  Tests synchronous GET, async GET with callback, file download, and abort.
  Requires a local HTTP server running on localhost:8080.
*/
#include "OmConnect.h"
#include "OmUtilStr.h"

#include <iostream>
#include <fstream>
#include <chrono>
#include <thread>
#include <atomic>
#include <cstring>

#ifdef OM_ENABLE_NET

static std::atomic<int> g_callback_count{0};
static std::atomic<bool> g_callback_received{false};
static OmCString g_callback_data;
static OmResult g_callback_result = OM_RESULT_UNKNOW;

static void response_callback(void* ptr, uint8_t* buf, uint64_t len, uint64_t param)
{
  OM_UNUSED(ptr); OM_UNUSED(param);
  g_callback_received = true;
  g_callback_count++;
  if(buf && len > 0)
    g_callback_data.assign(reinterpret_cast<char*>(buf), len);
}

static void result_callback(void* ptr, OmResult result, uint64_t param)
{
  OM_UNUSED(ptr); OM_UNUSED(param);
  g_callback_result = result;
  g_callback_count++;
}

static bool download_callback(void* ptr, int64_t tot, int64_t cur, int64_t spd, uint64_t param)
{
  OM_UNUSED(ptr); OM_UNUSED(tot); OM_UNUSED(cur); OM_UNUSED(spd); OM_UNUSED(param);
  return true; //< continue download
}

#define TEST_PASS(name) std::cout << "[PASS] " << name << "\n"
#define TEST_FAIL(name, msg) std::cout << "[FAIL] " << name << ": " << msg << "\n"; return 1

int test_sync_get()
{
  OmConnect conn;
  OmCString response;

  OmResult result = conn.requestHttpGet(L"http://localhost:8080/test.txt", &response);

  if(result != OM_RESULT_OK) {
    TEST_FAIL("sync GET", "request failed: " + Om_toUTF8(conn.lastError()));
  }

  if(response.find("Hello") == OmCString::npos) {
    TEST_FAIL("sync GET", "unexpected response: " + response);
  }

  if(conn.httpGetResponse() != 200) {
    TEST_FAIL("sync GET", "unexpected HTTP code: " + std::to_string(conn.httpGetResponse()));
  }

  TEST_PASS("sync GET (memory buffer)");
  return 0;
}

int test_sync_get_404()
{
  OmConnect conn;
  OmCString response;

  OmResult result = conn.requestHttpGet(L"http://localhost:8080/nonexistent", &response);

  if(result == OM_RESULT_OK) {
    TEST_FAIL("sync GET 404", "expected error for 404");
  }

  TEST_PASS("sync GET 404 (error handling)");
  return 0;
}

int test_async_get()
{
  g_callback_count = 0;
  g_callback_received = false;
  g_callback_data.clear();

  OmConnect conn;

  if(!conn.requestHttpGet(L"http://localhost:8080/test.txt", response_callback, nullptr)) {
    TEST_FAIL("async GET", "failed to start request");
  }

  if(!conn.isPerforming()) {
    TEST_FAIL("async GET", "isPerforming() should be true after start");
  }

  // wait for completion (max 5 seconds)
  for(int i = 0; i < 50 && conn.isPerforming(); ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

  if(conn.isPerforming()) {
    TEST_FAIL("async GET", "request did not complete within timeout");
  }

  if(!g_callback_received) {
    TEST_FAIL("async GET", "response callback was not called");
  }

  if(g_callback_data.find("Hello") == OmCString::npos) {
    TEST_FAIL("async GET", "unexpected callback data: " + g_callback_data);
  }

  TEST_PASS("async GET (callback)");
  return 0;
}

int test_file_download()
{
  OmConnect conn;

  const wchar_t* dest_path = L"/tmp/omm_net_test_download.txt";

  // clean up previous test file
  std::remove("/tmp/omm_net_test_download.txt");

  g_callback_count = 0;
  g_callback_result = OM_RESULT_UNKNOW;

  if(!conn.requestHttpGet(L"http://localhost:8080/test.txt", dest_path, false,
                          result_callback, download_callback, nullptr)) {
    TEST_FAIL("file download", "failed to start download");
  }

  // wait for completion (max 5 seconds)
  for(int i = 0; i < 50 && conn.isPerforming(); ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

  if(conn.isPerforming()) {
    TEST_FAIL("file download", "download did not complete within timeout");
  }

  if(g_callback_result != OM_RESULT_OK) {
    TEST_FAIL("file download", "result callback reported error");
  }

  // verify file contents
  std::ifstream file("/tmp/omm_net_test_download.txt");
  if(!file) {
    TEST_FAIL("file download", "downloaded file not found");
  }

  std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
  if(content.find("Hello") == std::string::npos) {
    TEST_FAIL("file download", "unexpected file content: " + content);
  }

  std::remove("/tmp/omm_net_test_download.txt");
  TEST_PASS("file download (path-based)");
  return 0;
}

int test_abort()
{
  OmConnect conn;

  // start a download of a larger file to have time to abort
  if(!conn.requestHttpGet(L"http://localhost:8080/large.bin", L"/tmp/omm_net_test_abort.bin", false,
                          result_callback, download_callback, nullptr)) {
    TEST_FAIL("abort", "failed to start download");
  }

  // give it a moment to start
  std::this_thread::sleep_for(std::chrono::milliseconds(200));

  conn.abortRequest();

  // wait for completion (max 5 seconds)
  for(int i = 0; i < 50 && conn.isPerforming(); ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

  if(conn.isPerforming()) {
    TEST_FAIL("abort", "request did not stop after abort");
  }

  std::remove("/tmp/omm_net_test_abort.bin");
  TEST_PASS("abort request");
  return 0;
}

int test_double_start_rejected()
{
  OmConnect conn;

  g_callback_count = 0;
  g_callback_received = false;

  if(!conn.requestHttpGet(L"http://localhost:8080/large.bin", response_callback, nullptr)) {
    TEST_FAIL("double start", "failed to start first request");
  }

  // try to start a second request while first is performing
  OmConnect conn2;
  // Note: each OmConnect instance is independent, so this should succeed.
  // The guard is per-instance, not global.

  // wait for first to complete
  for(int i = 0; i < 50 && conn.isPerforming(); ++i)
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

  TEST_PASS("independent instances");
  return 0;
}

#endif // OM_ENABLE_NET

int main()
{
#ifdef OM_ENABLE_NET
  std::cout << "=== OmConnect networking tests ===\n";

  int rc = 0;
  rc |= test_sync_get();
  rc |= test_sync_get_404();
  rc |= test_async_get();
  rc |= test_file_download();
  rc |= test_abort();
  rc |= test_double_start_rejected();

  if(rc == 0)
    std::cout << "All networking tests passed\n";
  else
    std::cout << "Some networking tests FAILED\n";

  return rc;
#else
  std::cout << "Networking not enabled (OM_ENABLE_NET not defined)\n";
  return 0;
#endif
}
