/*
  Portable implementation of the existing Open Mod Manager filesystem interface.
  The Win32 implementation remains in OmUtilFs.cpp for Windows targets.
*/
#include "OmBase.h"
#include "OmUtilPort.h"
#include "OmUtilFs.h"
#include "OmUtilStr.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>
#include <unistd.h>

namespace
{
namespace fs = std::filesystem;

fs::path pathOf(const OmWString& path)
{
  return OmPort::toPath(path);
}

OmWString stringOf(const fs::path& path)
{
  return OmPort::toString(path);
}

bool hiddenEntry(const fs::directory_entry& entry)
{
  return OmPort::isHidden(entry.path());
}

void listDirectory(OmWStringArray* ls, const OmWString& origin, bool absolute, bool hidden,
  bool directories, bool files)
{
  ls->clear();
  std::error_code error;
  fs::directory_iterator iterator(pathOf(origin), error);
  const fs::directory_iterator end;
  if(error)
    return;
  for(; iterator != end; iterator.increment(error)) {
    if(error)
      break;
    const fs::directory_entry entry = *iterator;
    const bool isDir = entry.is_directory(error);
    if(error || (isDir && !directories) || (!isDir && !files) || (!hidden && hiddenEntry(entry)))
      continue;
    ls->push_back(absolute ? stringOf(entry.path()) : stringOf(entry.path().filename()));
  }
}

void listRecursive(OmWStringArray* ls, const OmWString& origin, bool absolute, bool hidden,
  bool directories, bool files)
{
  ls->clear();
  const fs::path root = pathOf(origin);
  std::error_code error;
  fs::recursive_directory_iterator iterator(root, fs::directory_options::skip_permission_denied, error);
  const fs::recursive_directory_iterator end;
  if(error)
    return;
  for(; iterator != end; iterator.increment(error)) {
    if(error)
      break;
    const fs::directory_entry entry = *iterator;
    if(!hidden && hiddenEntry(entry)) {
      if(entry.is_directory(error))
        iterator.disable_recursion_pending();
      continue;
    }
    const bool isDir = entry.is_directory(error);
    if(error || (isDir && !directories) || (!isDir && !files))
      continue;
    ls->push_back(absolute ? stringOf(entry.path()) : stringOf(fs::relative(entry.path(), root, error)));
  }
}

bool hasSignature(const fs::path& path, bool quick)
{
  std::ifstream input(path, std::ios::binary);
  if(!input)
    return false;
  unsigned char buffer[65557] = {};
  input.read(reinterpret_cast<char*>(buffer), 130);
  const std::streamsize firstSize = input.gcount();
  if(firstSize < 128)
    return false;
  const uint32_t local = static_cast<uint32_t>(buffer[0]) |
    (static_cast<uint32_t>(buffer[1]) << 8) |
    (static_cast<uint32_t>(buffer[2]) << 16) |
    (static_cast<uint32_t>(buffer[3]) << 24);
  if(local != 0x04034B50 || quick)
    return local == 0x04034B50;

  input.clear();
  input.seekg(0, std::ios::end);
  const std::streamoff size = input.tellg();
  if(size < 128)
    return false;
  const std::streamoff offset = size > static_cast<std::streamoff>(sizeof(buffer)) ? size - sizeof(buffer) : 0;
  input.seekg(offset);
  input.read(reinterpret_cast<char*>(buffer), sizeof(buffer));
  const std::streamsize readSize = input.gcount();
  for(std::streamsize i = 0; i + 4 <= readSize; ++i) {
    const uint32_t signature = static_cast<uint32_t>(buffer[i]) |
      (static_cast<uint32_t>(buffer[i + 1]) << 8) |
      (static_cast<uint32_t>(buffer[i + 2]) << 16) |
      (static_cast<uint32_t>(buffer[i + 3]) << 24);
    if(signature == 0x02014B50)
      return true;
  }
  return false;
}

bool wildcardMatch(const OmWString& value, const OmWString& pattern)
{
  size_t valueIndex = 0;
  size_t patternIndex = 0;
  size_t star = OmWString::npos;
  size_t retry = 0;
  while(valueIndex < value.size()) {
    if(patternIndex < pattern.size() && (pattern[patternIndex] == L'?' ||
       std::towupper(pattern[patternIndex]) == std::towupper(value[valueIndex]))) {
      ++patternIndex;
      ++valueIndex;
    } else if(patternIndex < pattern.size() && pattern[patternIndex] == L'*') {
      star = patternIndex++;
      retry = valueIndex;
    } else if(star != OmWString::npos) {
      patternIndex = star + 1;
      valueIndex = ++retry;
    } else {
      return false;
    }
  }
  while(patternIndex < pattern.size() && pattern[patternIndex] == L'*')
    ++patternIndex;
  return patternIndex == pattern.size();
}
}

bool Om_isDirEmpty(const OmWString& path)
{
  std::error_code error;
  return fs::is_empty(pathOf(path), error) && !error;
}

int Om_dirCreate(const OmWString& path)
{
  std::error_code error;
  fs::create_directory(pathOf(path), error);
  return OmPort::errorCode(error);
}

int Om_dirCreateRecursive(const OmWString& path)
{
  std::error_code error;
  fs::create_directories(pathOf(path), error);
  return OmPort::errorCode(error);
}

int Om_dirDelete(const OmWString& path)
{
  std::error_code error;
  fs::remove(pathOf(path), error);
  return OmPort::errorCode(error);
}

int Om_dirDeleteRecursive(const OmWString& path)
{
  std::error_code error;
  fs::remove_all(pathOf(path), error);
  return OmPort::errorCode(error);
}

int Om_fileCopy(const OmWString& src, const OmWString& dst, bool ow)
{
  std::error_code error;
  if(!ow && fs::exists(pathOf(dst), error))
    return 0;
  fs::copy_file(pathOf(src), pathOf(dst), ow ? fs::copy_options::overwrite_existing : fs::copy_options::none, error);
  return OmPort::errorCode(error);
}

int Om_fileMove(const OmWString& src, const OmWString& dst)
{
  std::error_code error;
  fs::rename(pathOf(src), pathOf(dst), error);
  return OmPort::errorCode(error);
}

int Om_fileDelete(const OmWString& path)
{
  std::error_code error;
  fs::remove(pathOf(path), error);
  return OmPort::errorCode(error);
}

bool Om_isFile(const OmWString& path)
{
  std::error_code error;
  return fs::is_regular_file(pathOf(path), error) && !error;
}

bool Om_isDir(const OmWString& path)
{
  std::error_code error;
  return fs::is_directory(pathOf(path), error) && !error;
}

bool Om_isHidden(const OmWString& path)
{
  return OmPort::isHidden(pathOf(path));
}

bool Om_isSystem(const OmWString&)
{
  return false;
}

bool Om_isHiddenOrSystem(const OmWString& path)
{
  return Om_isHidden(path);
}

bool Om_pathExists(const OmWString& path)
{
  std::error_code error;
  return fs::exists(pathOf(path), error) && !error;
}

bool Om_pathIsNetwork(const OmWString& path)
{
  const fs::path value = pathOf(path);
  return value.has_root_name() && !value.root_name().empty();
}

bool Om_itemSetAttr(const OmWString&, uint32_t)
{
  return false;
}

bool Om_itemHasAttr(const OmWString&, uint32_t)
{
  return false;
}

bool Om_isFileZip(const OmWString& path, bool quick)
{
  return Om_isFile(path) && hasSignature(pathOf(path), quick);
}

bool Om_isFileZip(void*, bool)
{
  return false;
}

void Om_lsDir(OmWStringArray* ls, const OmWString& origin, bool absolute, bool hidden)
{
  listDirectory(ls, origin, absolute, hidden, true, false);
}

void Om_lsFile(OmWStringArray* ls, const OmWString& origin, bool absolute, bool hidden)
{
  listDirectory(ls, origin, absolute, hidden, false, true);
}

void Om_lsFileRecursive(OmWStringArray* ls, const OmWString& origin, bool absolute, bool hidden)
{
  listRecursive(ls, origin, absolute, hidden, false, true);
}

void Om_lsFileFiltered(OmWStringArray* ls, const OmWString& origin, const OmWString& filter, bool absolute, bool hidden)
{
  OmWStringArray entries;
  listDirectory(&entries, origin, absolute, hidden, false, true);
  ls->clear();
  for(const OmWString& entry : entries) {
    if(wildcardMatch(Om_getFilePart(entry), filter))
      ls->push_back(entry);
  }
}

void Om_lsAll(OmWStringArray* ls, const OmWString& origin, bool absolute, bool hidden)
{
  listDirectory(ls, origin, absolute, hidden, true, true);
}

void Om_lsAllRecursive(OmWStringArray* ls, const OmWString& origin, bool absolute, bool hidden)
{
  listRecursive(ls, origin, absolute, hidden, true, true);
}

void Om_lsAllFiltered(OmWStringArray* ls, const OmWString& origin, const OmWString& filter, bool absolute, bool hidden)
{
  OmWStringArray entries;
  listDirectory(&entries, origin, absolute, hidden, true, true);
  ls->clear();
  for(const OmWString& entry : entries) {
    if(wildcardMatch(Om_getFilePart(entry), filter))
      ls->push_back(entry);
  }
}

uint64_t Om_itemSize(const OmWString& path)
{
  const fs::path value = pathOf(path);
  std::error_code error;
  if(fs::is_regular_file(value, error))
    return fs::file_size(value, error);
  uint64_t result = 0;
  for(fs::recursive_directory_iterator iterator(value, fs::directory_options::skip_permission_denied, error), end;
      !error && iterator != end; iterator.increment(error)) {
    if(iterator->is_regular_file(error))
      result += iterator->file_size(error);
  }
  return result;
}

time_t Om_itemTime(const OmWString& path)
{
  std::error_code error;
  const fs::file_time_type value = fs::last_write_time(pathOf(path), error);
  if(error)
    return 0;
  const auto systemTime = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
    value - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
  return std::chrono::system_clock::to_time_t(systemTime);
}

int Om_moveToTrash(const OmWString&)
{
  return -1;
}

bool Om_checkAccess(const OmWString& path, unsigned mask)
{
  // POSIX access() mode bits: R_OK=4, W_OK=2, X_OK=1, F_OK=0
  // OM_ACCESS_* masks are defined to match these bits on POSIX.
  int mode = F_OK;
  if(mask & OM_ACCESS_DIR_READ)   mode |= R_OK;
  if(mask & OM_ACCESS_DIR_WRITE)  mode |= W_OK;
  if(mask & OM_ACCESS_FILE_EXEC)  mode |= X_OK;

  // For directories, also require X_OK (traverse) when reading or writing
  std::error_code ec;
  if(fs::is_directory(pathOf(path), ec) && (mode & (R_OK | W_OK)))
    mode |= X_OK;

	return ::access(pathOf(path).c_str(), mode) == 0;
}

OmCString Om_loadPlainText(const OmWString& path)
{
  OmCString result;
  Om_loadPlainText(&result, path);
  return result;
}

size_t Om_loadPlainText(OmCString* text, const OmWString& path)
{
  std::ifstream input(pathOf(path), std::ios::binary);
  if(!input)
    return 0;
  text->assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
  return text->size();
}

uint8_t* Om_loadBinary(uint64_t* size, const OmWString& path)
{
  *size = 0;
  std::ifstream input(pathOf(path), std::ios::binary);
  if(!input)
    return nullptr;
  const OmCString data((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
  uint8_t* result = static_cast<uint8_t*>(Om_alloc(data.size()));
  if(!result && !data.empty())
    return nullptr;
  std::copy(data.begin(), data.end(), result);
  *size = data.size();
  return result;
}

uint64_t Om_fileSize(void*)
{
  return 0;
}

int32_t Om_fileRename(void*, const OmWString&, bool)
{
  return -1;
}

int32_t Om_fileDelete(void*)
{
  return -1;
}

void Om_findFiles(OmWStringArray* result, const OmWStringArray& search, const OmWString& origin, bool hidden)
{
  OmWStringArray files;
  Om_lsFileRecursive(&files, origin, true, hidden);
  result->clear();
  for(const OmWString& file : files) {
    for(const OmWString& needle : search) {
      if(file.size() >= needle.size() && file.compare(file.size() - needle.size(), needle.size(), needle) == 0) {
        result->push_back(file);
        break;
      }
    }
  }
}
