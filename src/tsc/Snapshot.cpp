#include "tsc/Snapshot.h"

#include "tsc/Hashing.h"

#include <algorithm>

namespace tsc
{
Snapshot takeSnapshot(const fs::path& root)
{
  const fs::file_status rootStatus = fs::symlink_status(root);
  if(fs::is_symlink(rootStatus)) {
    throw Error("Symbolic links are not supported as snapshot roots: " + root.u8string());
  }
  if(!fs::is_directory(rootStatus)) {
    throw Error("Snapshot root is not a directory: " + root.u8string());
  }
  Snapshot snapshot;
  for(const auto& entry : fs::recursive_directory_iterator(root)) {
    if(entry.is_symlink()) {
      throw Error("Symbolic links are not supported in snapshots: " + entry.path().u8string());
    }
    if(entry.is_directory()) {
      continue;
    }
    if(!entry.is_regular_file()) {
      throw Error("Unsupported file type in snapshot: " + entry.path().u8string());
    }
    FileEntry file;
    file.path = normalizePath(entry.path().lexically_relative(root));
    file.hash = hashFile(entry.path());
    file.size = fs::file_size(entry.path());
    const std::string key = pathKey(file.path);
    const auto existing = snapshot.files.find(key);
    if(existing != snapshot.files.end() && existing->second.path != file.path) {
      throw Error("Case-insensitive path collision: " + existing->second.path + " and " + file.path);
    }
    snapshot.files[key] = file;
  }
  return snapshot;
}

Diff diffSnapshots(const Snapshot& before, const Snapshot& after)
{
  Diff diff;
  for(const auto& item : after.files) {
    const auto previous = before.files.find(item.first);
    if(previous == before.files.end() || previous->second.hash != item.second.hash || previous->second.size != item.second.size) {
      diff.addedModified.push_back(item.second);
    }
  }
  for(const auto& item : before.files) {
    if(after.files.find(item.first) == after.files.end()) {
      diff.deletions.push_back(item.second.path);
    }
  }
  std::sort(diff.addedModified.begin(), diff.addedModified.end(), [](const FileEntry& left, const FileEntry& right) {
    return pathKey(left.path) < pathKey(right.path);
  });
  std::sort(diff.deletions.begin(), diff.deletions.end(), [](const std::string& left, const std::string& right) {
    return pathKey(left) < pathKey(right);
  });
  return diff;
}
}
