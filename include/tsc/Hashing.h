#ifndef OM_TSC_HASHING_H
#define OM_TSC_HASHING_H

#include "tsc/Model.h"

#include <memory>

namespace tsc
{
class HashAccumulator
{
public:
  HashAccumulator();
  ~HashAccumulator();
  HashAccumulator(const HashAccumulator&) = delete;
  HashAccumulator& operator=(const HashAccumulator&) = delete;

  void update(const void* data, std::size_t size);
  std::string digest() const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
std::string hashFile(const fs::path& path);
std::string hashBytes(const void* data, std::size_t size);
std::string hashString(const std::string& value);
bool validHash(const std::string& hash);
std::string computeModkitHash(const Modkit& modkit);
void verifyModkitHash(const Modkit& modkit);
}

#endif
