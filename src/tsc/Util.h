#ifndef OM_TSC_UTIL_H
#define OM_TSC_UTIL_H

#include "tsc/Model.h"

namespace tsc
{
fs::path temporaryPath(const fs::path& target);
void replaceFile(const fs::path& source, const fs::path& target);
void copyFileVerified(const fs::path& source, const fs::path& target,
  const std::string& expectedHash);
void removeIfExists(const fs::path& path);
fs::path checkedTargetPath(const fs::path& root, const std::string& relativePath);
}

#endif
