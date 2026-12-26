#include "tsc/Util.h"

#include "tsc/Hashing.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cctype>
#include <fstream>
#include <functional>

#ifdef _WIN32
#include <windows.h>
#endif

namespace tsc
{
namespace
{
std::atomic<unsigned long long> counter{0};
}

fs::path temporaryPath(const fs::path& target)
{
  const auto ticks = std::chrono::high_resolution_clock::now().time_since_epoch().count();
  const auto sequence = counter.fetch_add(1);
  const auto targetHash = std::hash<std::string>{}(target.u8string());
  return target.parent_path() / (".omtsc-" + std::to_string(targetHash) + "-" +
    std::to_string(ticks) + "-" + std::to_string(sequence) + ".tmp");
}

void replaceFile(const fs::path& source, const fs::path& target)
{
#ifdef _WIN32
  if(!MoveFileExW(source.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
    throw Error("Cannot replace file: " + target.u8string());
  }
#else
  fs::rename(source, target);
#endif
}

void copyFileVerified(const fs::path& source, const fs::path& target,
  const std::string& expectedHash)
{
  if(!fs::is_regular_file(source)) {
    throw Error("File not found: " + source.u8string());
  }
  if(!target.parent_path().empty() && !fs::is_directory(target.parent_path())) {
    fs::create_directories(target.parent_path());
  }
  const fs::path temporary = temporaryPath(target);
  try {
    std::ifstream input(source, std::ios::binary);
    if(!input) {
      throw Error("Cannot open file for copying: " + source.u8string());
    }
    std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
    if(!output) {
      throw Error("Cannot open temporary file for copying: " + temporary.u8string());
    }
    HashAccumulator hash;
    std::array<char, 64 * 1024> buffer;
    while(input) {
      input.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
      const std::streamsize count = input.gcount();
      if(count > 0) {
        hash.update(buffer.data(), static_cast<std::size_t>(count));
        output.write(buffer.data(), count);
        if(!output) {
          throw Error("Cannot write temporary file: " + temporary.u8string());
        }
      }
    }
    if(!input.eof()) {
      throw Error("Cannot read file for copying: " + source.u8string());
    }
    output.close();
    if(!output) {
      throw Error("Cannot close temporary file: " + temporary.u8string());
    }
    if(!expectedHash.empty() && hash.digest() != expectedHash) {
      throw Error("Hash mismatch while copying: " + source.u8string());
    }
    replaceFile(temporary, target);
  }
  catch(...) {
    removeIfExists(temporary);
    throw;
  }
}

void removeIfExists(const fs::path& path)
{
  std::error_code error;
  fs::remove(path, error);
  if(error) {
    throw Error("Cannot remove " + path.u8string() + ": " + error.message());
  }
}

bool validHash(const std::string& hash)
{
  if(hash.size() != 16) {
    return false;
  }
  for(const unsigned char value : hash) {
    if(!std::isxdigit(value)) {
      return false;
    }
  }
  return true;
}

fs::path checkedTargetPath(const fs::path& root, const std::string& relativePath)
{
  const std::string normalized = normalizePath(fs::u8path(relativePath));
  fs::path current = root;
  fs::path relative = fs::u8path(normalized);
  for(const auto& component : relative) {
    current /= component;
    const fs::file_status status = fs::symlink_status(current);
    if(fs::exists(status) && fs::is_symlink(status)) {
      throw Error("Symbolic links are not allowed in activation paths: " + current.u8string());
    }
  }
  return current;
}
}
