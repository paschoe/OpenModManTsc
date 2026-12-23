#ifndef OM_TSC_STORE_H
#define OM_TSC_STORE_H

#include "tsc/Model.h"

namespace tsc
{
class Store
{
public:
  explicit Store(fs::path root);

  std::string putFile(const fs::path& source);
  fs::path blobPath(const std::string& hash) const;
  bool contains(const std::string& hash) const;
  void copyBlobTo(const std::string& hash, const fs::path& target) const;
  fs::path root() const;

private:
  fs::path root_;
};
}

#endif
