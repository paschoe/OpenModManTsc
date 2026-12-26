#ifndef OM_TSC_MODEL_H
#define OM_TSC_MODEL_H

#include <cstdint>
#include <filesystem>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace tsc
{
namespace fs = std::filesystem;

class Error : public std::runtime_error
{
public:
  explicit Error(const std::string& message) : std::runtime_error(message) {}
};

enum class Category
{
  Assets,
  Route,
  RollingStock,
  Scenario
};

enum class ProfileKind
{
  Route,
  Scenario
};

struct FileEntry
{
  std::string path;
  std::string hash;
  std::uint64_t size = 0;
};

struct Dependency
{
  std::string id;
  std::string minVersion;
  std::string maxVersion;
};

struct Modkit
{
  std::string id;
  std::string name;
  std::string version;
  Category category = Category::Assets;
  std::string hash;
  std::vector<FileEntry> files;
  std::vector<std::string> deletions;
  std::vector<Dependency> dependencies;
};

struct ModkitRef
{
  std::string id;
  std::string version;
  std::string hash;
};

struct FileOverride
{
  std::string path;
  std::string modkitId;
};

struct Profile
{
  std::string id;
  std::string name;
  ProfileKind kind = ProfileKind::Route;
  std::string routeProfileId;
  std::vector<ModkitRef> modkits;
  std::vector<FileOverride> overrides;
};

struct StateFile
{
  std::string path;
  std::string hash;
  std::string sourceModkit;
  std::string originalHash;
  bool hadOriginal = false;
};

struct State
{
  std::string activeProfileId;
  std::map<std::string, StateFile> files;
};

struct Snapshot
{
  std::map<std::string, FileEntry> files;
};

struct Diff
{
  std::vector<FileEntry> addedModified;
  std::vector<std::string> deletions;
};

struct ActivationReport
{
  std::size_t copied = 0;
  std::size_t removed = 0;
  std::size_t restored = 0;
  std::size_t unchanged = 0;
};

struct ActivationProgress
{
  std::size_t completed = 0;
  std::size_t total = 0;
  std::string path;
};

enum class OperationType
{
  Copy,
  Remove,
  Restore
};

enum class OperationStatus
{
  Prepared,
  Applied,
  RolledBack
};

struct JournalOperation
{
  std::string path;
  OperationType type = OperationType::Copy;
  bool beforeExists = false;
  std::string beforeHash;
  bool afterExists = false;
  std::string afterHash;
  OperationStatus status = OperationStatus::Prepared;
};

struct Journal
{
  bool hadState = false;
  std::vector<JournalOperation> operations;
};

void validateUtf8(const std::string& value);
std::string normalizePath(const fs::path& path);
std::string pathKey(const std::string& normalizedPath);
Category parseCategory(const std::string& value);
ProfileKind parseProfileKind(const std::string& value);
std::string categoryName(Category category);
std::string profileKindName(ProfileKind kind);
int compareVersions(const std::string& left, const std::string& right);
}

#endif
