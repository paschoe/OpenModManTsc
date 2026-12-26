#include "tsc/Hashing.h"

#include "xxhash/xxhash.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <iomanip>
#include <memory>
#include <sstream>
#include <tuple>
#include <utility>
#include <vector>

namespace tsc
{
namespace
{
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

struct HashAccumulator::Impl
{
  XXH3_state_t* state = nullptr;

  Impl()
  {
    state = XXH3_createState();
    if(!state) {
      throw Error("Cannot initialize hash state");
    }
    if(XXH3_64bits_reset(state) == XXH_ERROR) {
      XXH3_freeState(state);
      state = nullptr;
      throw Error("Cannot initialize hash state");
    }
  }

  ~Impl()
  {
    if(state) {
      XXH3_freeState(state);
    }
  }
};

HashAccumulator::HashAccumulator() : impl_(std::make_unique<Impl>())
{
}

HashAccumulator::~HashAccumulator() = default;

void HashAccumulator::update(const void* data, std::size_t size)
{
  if(size > 0 && XXH3_64bits_update(impl_->state, data, size) == XXH_ERROR) {
    throw Error("Cannot update hash state");
  }
}

std::string HashAccumulator::digest() const
{
  return digestString(XXH3_64bits_digest(impl_->state));
}

std::string hashFile(const fs::path& path)
{
  std::ifstream input(path, std::ios::binary);
  if(!input) {
    throw Error("Cannot open file for hashing: " + path.u8string());
  }
  HashAccumulator hash;
  std::array<char, 64 * 1024> buffer;
  while(input) {
    input.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
    const std::streamsize count = input.gcount();
    if(count > 0) {
      hash.update(buffer.data(), static_cast<std::size_t>(count));
    }
  }
  if(!input.eof()) {
    throw Error("Cannot read file for hashing: " + path.u8string());
  }
  return hash.digest();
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
  struct FileHashEntry
  {
    std::string key;
    std::string path;
    const FileEntry* file;
  };
  std::vector<FileHashEntry> files;
  files.reserve(modkit.files.size());
  for(const FileEntry& file : modkit.files) {
    std::string path = normalizePath(fs::u8path(file.path));
    files.push_back({pathKey(path), std::move(path), &file});
  }
  std::sort(files.begin(), files.end(), [](const FileHashEntry& left, const FileHashEntry& right) {
    return left.key < right.key;
  });
  for(const FileHashEntry& entry : files) {
    appendField(canonical, entry.path);
    appendField(canonical, entry.file->hash);
    appendField(canonical, std::to_string(entry.file->size));
  }
  struct DeletionHashEntry
  {
    std::string key;
    std::string path;
  };
  std::vector<DeletionHashEntry> deletions;
  deletions.reserve(modkit.deletions.size());
  for(const std::string& deletion : modkit.deletions) {
    std::string path = normalizePath(fs::u8path(deletion));
    deletions.push_back({pathKey(path), std::move(path)});
  }
  std::sort(deletions.begin(), deletions.end(), [](const DeletionHashEntry& left, const DeletionHashEntry& right) {
    return left.key < right.key;
  });
  for(const DeletionHashEntry& entry : deletions) {
    appendField(canonical, entry.path);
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
