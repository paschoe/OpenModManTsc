#include "tsc/Hashing.h"

#include "xxhash/xxhash.h"

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <memory>
#include <sstream>
#include <tuple>
#include <vector>

namespace tsc
{
namespace
{
struct StateDeleter
{
  void operator()(XXH3_state_t* state) const
  {
    XXH3_freeState(state);
  }
};

std::string digestString(XXH64_hash_t digest)
{
  std::ostringstream output;
  output << std::hex << std::nouppercase << std::setw(16) << std::setfill('0') << digest;
  return output.str();
}

void appendField(std::string& target, const std::string& value)
{
  target += std::to_string(value.size());
  target += ':';
  target += value;
  target += ';';
}
}

std::string hashFile(const fs::path& path)
{
  std::ifstream input(path, std::ios::binary);
  if(!input) {
    throw Error("Cannot open file for hashing: " + path.u8string());
  }
  std::unique_ptr<XXH3_state_t, StateDeleter> state(XXH3_createState());
  if(!state || XXH3_64bits_reset(state.get()) == XXH_ERROR) {
    throw Error("Cannot initialize hash state");
  }
  std::vector<char> buffer(1024 * 1024);
  while(input) {
    input.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
    const std::streamsize count = input.gcount();
    if(count > 0 && XXH3_64bits_update(state.get(), buffer.data(), static_cast<std::size_t>(count)) == XXH_ERROR) {
      throw Error("Cannot update hash for: " + path.u8string());
    }
  }
  if(!input.eof()) {
    throw Error("Cannot read file for hashing: " + path.u8string());
  }
  return digestString(XXH3_64bits_digest(state.get()));
}

std::string hashBytes(const void* data, std::size_t size)
{
  return digestString(XXH3_64bits(data, size));
}

std::string hashString(const std::string& value)
{
  return hashBytes(value.data(), value.size());
}

std::string computeModkitHash(const Modkit& modkit)
{
  std::string canonical;
  appendField(canonical, "openmodman-tsc-modkit-1");
  appendField(canonical, modkit.id);
  appendField(canonical, modkit.name);
  appendField(canonical, modkit.version);
  appendField(canonical, categoryName(modkit.category));
  std::vector<FileEntry> files = modkit.files;
  std::sort(files.begin(), files.end(), [](const FileEntry& left, const FileEntry& right) {
    return pathKey(left.path) < pathKey(right.path);
  });
  for(const FileEntry& file : files) {
    appendField(canonical, normalizePath(fs::u8path(file.path)));
    appendField(canonical, file.hash);
    appendField(canonical, std::to_string(file.size));
  }
  std::vector<std::string> deletions = modkit.deletions;
  std::sort(deletions.begin(), deletions.end(), [](const std::string& left, const std::string& right) {
    return pathKey(left) < pathKey(right);
  });
  for(const std::string& path : deletions) {
    appendField(canonical, normalizePath(fs::u8path(path)));
  }
  std::vector<Dependency> dependencies = modkit.dependencies;
  std::sort(dependencies.begin(), dependencies.end(), [](const Dependency& left, const Dependency& right) {
    return std::tie(left.id, left.minVersion, left.maxVersion) < std::tie(right.id, right.minVersion, right.maxVersion);
  });
  for(const Dependency& dependency : dependencies) {
    appendField(canonical, dependency.id);
    appendField(canonical, dependency.minVersion);
    appendField(canonical, dependency.maxVersion);
  }
  return hashString(canonical);
}

void verifyModkitHash(const Modkit& modkit)
{
  if(!validHash(modkit.hash) || computeModkitHash(modkit) != modkit.hash) {
    throw Error("Modkit manifest hash mismatch: " + modkit.id + " " + modkit.version);
  }
}
}
