#include "tsc/Store.h"

#include "tsc/Hashing.h"
#include "tsc/Util.h"

#include <algorithm>
#include <cctype>

namespace tsc
{
Store::Store(fs::path root) : root_(std::move(root))
{
}

std::string Store::putFile(const fs::path& source)
{
  const std::string hash = hashFile(source);
  const fs::path target = blobPath(hash);
  if(fs::exists(target)) {
    if(!fs::is_regular_file(target) || hashFile(target) != hash) {
      throw Error("Existing store blob is invalid: " + target.u8string());
    }
    return hash;
  }
  copyFileVerified(source, target, hash);
  return hash;
}

fs::path Store::blobPath(const std::string& hash) const
{
  if(!validHash(hash)) {
    throw Error("Invalid XXH3-64 hash: " + hash);
  }
  std::string normalized = hash;
  std::transform(normalized.begin(), normalized.end(), normalized.begin(), [](unsigned char value) {
    return static_cast<char>(std::tolower(value));
  });
  return root_ / normalized.substr(0, 2) / normalized;
}

bool Store::contains(const std::string& hash) const
{
  return fs::is_regular_file(blobPath(hash));
}

void Store::copyBlobTo(const std::string& hash, const fs::path& target) const
{
  const fs::path source = blobPath(hash);
  if(!fs::is_regular_file(source)) {
    throw Error("Store blob not found: " + hash);
  }
  copyFileVerified(source, target, hash);
}

fs::path Store::root() const
{
  return root_;
}
}
