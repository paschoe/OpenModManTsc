#ifndef OM_TSC_HASHING_H
#define OM_TSC_HASHING_H

#include "tsc/Model.h"

namespace tsc
{
std::string hashFile(const fs::path& path);
std::string hashBytes(const void* data, std::size_t size);
std::string hashString(const std::string& value);
bool validHash(const std::string& hash);
std::string computeModkitHash(const Modkit& modkit);
void verifyModkitHash(const Modkit& modkit);
}

#endif
