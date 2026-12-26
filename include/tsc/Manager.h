#ifndef OM_TSC_MANAGER_H
#define OM_TSC_MANAGER_H

#include "tsc/Manifest.h"
#include "tsc/Snapshot.h"
#include "tsc/Store.h"

#include <functional>

namespace tsc
{
using ActivationProgressCallback = std::function<void(const ActivationProgress&)>;

class Manager
{
public:
  static Manager initialize(const fs::path& libraryRoot, const fs::path& gameRoot);
  static Manager open(const fs::path& libraryRoot);

  Modkit createModkit(const std::string& id, const std::string& name,
    const std::string& version, Category category, const fs::path& before,
    const fs::path& after, const std::vector<Dependency>& dependencies,
    bool acceptChanges, bool acceptDeletions);
  Modkit loadModkit(const std::string& id, const std::string& version) const;
  std::vector<Modkit> listModkits() const;

  Profile createProfile(const std::string& id, const std::string& name,
    ProfileKind kind, const std::string& routeProfileId = "");
  Profile loadProfile(const std::string& id) const;
  Profile addModkit(const std::string& profileId, const std::string& modkitId,
    const std::string& version);
  Profile setOverride(const std::string& profileId, const std::string& path,
    const std::string& modkitId);

  ActivationReport activate(const std::string& profileId, ActivationProgressCallback progress = {});
  State loadState() const;
  void recover();

  const fs::path& libraryRoot() const;
  const fs::path& gameRoot() const;

private:
  Manager(fs::path libraryRoot, fs::path gameRoot);

  fs::path modkitPath(const std::string& id, const std::string& version) const;
  fs::path profilePath(const std::string& id) const;
  fs::path statePath() const;
  fs::path journalPath() const;
  fs::path legacyJournalPath() const;
  fs::path rollbackStatePath() const;
  void validateId(const std::string& id) const;

  fs::path libraryRoot_;
  fs::path gameRoot_;
  Store store_;
};
}

#endif
