#include "tsc/Manager.h"

#include "tsc/Hashing.h"
#include "tsc/Journal.h"
#include "tsc/Util.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <tuple>

namespace tsc
{
namespace
{
struct DesiredFile
{
  std::string path;
  std::string hash;
  std::string sourceModkit;
  bool deletion = false;
};

struct EffectiveModkit
{
  Modkit modkit;
  std::size_t order = 0;
};

struct PlannedOperation
{
  JournalOperation journal;
  std::string sourceHash;
};

int categoryRank(Category category)
{
  switch(category) {
    case Category::Assets: return 0;
    case Category::Route: return 1;
    case Category::RollingStock: return 2;
    case Category::Scenario: return 3;
  }
  return 99;
}

std::string joinConflicts(const std::vector<std::string>& conflicts)
{
  std::ostringstream message;
  message << "File conflicts require an explicit per-file override:";
  for(const std::string& conflict : conflicts) {
    message << "\n  " << conflict;
  }
  return message.str();
}

bool versionInRange(const std::string& version, const Dependency& dependency)
{
  if(!dependency.minVersion.empty() && compareVersions(version, dependency.minVersion) < 0) {
    return false;
  }
  if(!dependency.maxVersion.empty() && compareVersions(version, dependency.maxVersion) > 0) {
    return false;
  }
  return true;
}
}

Manager Manager::initialize(const fs::path& libraryRoot, const fs::path& gameRoot)
{
  if(!fs::is_directory(gameRoot)) {
    throw Error("Game root is not a directory: " + gameRoot.u8string());
  }
  fs::create_directories(libraryRoot);
  const fs::path library = fs::canonical(libraryRoot);
  const fs::path game = fs::canonical(gameRoot);
  fs::create_directories(library / "blobs");
  fs::create_directories(library / "modkits");
  fs::create_directories(library / "profiles");
  const fs::path installation = library / "installation.xml";
  if(fs::exists(installation)) {
    throw Error("Library is already initialized: " + library.u8string());
  }
  saveInstallation(game, installation);
  return Manager(library, game);
}

Manager Manager::open(const fs::path& libraryRoot)
{
  const fs::path library = fs::canonical(libraryRoot);
  const fs::path game = loadInstallation(library / "installation.xml");
  if(!fs::is_directory(game)) {
    throw Error("Configured game root is not a directory: " + game.u8string());
  }
  return Manager(library, fs::canonical(game));
}

Manager::Manager(fs::path libraryRoot, fs::path gameRoot)
  : libraryRoot_(std::move(libraryRoot)), gameRoot_(std::move(gameRoot)), store_(libraryRoot_ / "blobs")
{
}

void Manager::validateId(const std::string& id) const
{
  if(id.empty() || id == "." || id == "..") {
    throw Error("Id must not be empty");
  }
  for(const unsigned char value : id) {
    if(value >= 'A' && value <= 'Z') {
      throw Error("Ids and versions must use lowercase letters: " + id);
    }
    const bool alphaNumeric = (value >= 'a' && value <= 'z') || (value >= '0' && value <= '9');
    if(!alphaNumeric && value != '-' && value != '_' && value != '.') {
      throw Error("Id or version contains unsupported characters: " + id);
    }
  }
  if(normalizePath(fs::u8path(id)) != id) {
    throw Error("Id or version is not a portable path component: " + id);
  }
}

fs::path Manager::modkitPath(const std::string& id, const std::string& version) const
{
  validateId(id);
  validateId(version);
  return libraryRoot_ / "modkits" / id / (version + ".xml");
}

fs::path Manager::profilePath(const std::string& id) const
{
  validateId(id);
  return libraryRoot_ / "profiles" / (id + ".xml");
}

fs::path Manager::statePath() const
{
  return libraryRoot_ / "state.xml";
}

fs::path Manager::journalPath() const
{
  return libraryRoot_ / "journal.log";
}

fs::path Manager::legacyJournalPath() const
{
  return libraryRoot_ / "journal.xml";
}

fs::path Manager::rollbackStatePath() const
{
  return libraryRoot_ / "state.rollback.xml";
}

const fs::path& Manager::libraryRoot() const
{
  return libraryRoot_;
}

const fs::path& Manager::gameRoot() const
{
  return gameRoot_;
}

Modkit Manager::createModkit(const std::string& id, const std::string& name,
  const std::string& version, Category category, const fs::path& before,
  const fs::path& after, const std::vector<Dependency>& dependencies,
  bool acceptChanges, bool acceptDeletions)
{
  validateId(id);
  validateId(version);
  const Snapshot beforeSnapshot = takeSnapshot(before);
  const Snapshot afterSnapshot = takeSnapshot(after);
  const Diff diff = diffSnapshots(beforeSnapshot, afterSnapshot);
  if(!acceptChanges && (!diff.addedModified.empty() || !diff.deletions.empty())) {
    throw Error("Review the diff and confirm with --accept before creating the modkit");
  }
  if(!diff.deletions.empty() && !acceptDeletions) {
    throw Error("The diff contains deletions; confirm them separately with --accept-deletions");
  }
  Modkit modkit;
  modkit.id = id;
  modkit.name = name;
  modkit.version = version;
  modkit.category = category;
  modkit.dependencies = dependencies;
  for(const Dependency& dependency : modkit.dependencies) {
    validateId(dependency.id);
    if(!dependency.minVersion.empty()) validateId(dependency.minVersion);
    if(!dependency.maxVersion.empty()) validateId(dependency.maxVersion);
    if(!dependency.minVersion.empty() && !dependency.maxVersion.empty() && compareVersions(dependency.minVersion, dependency.maxVersion) > 0) {
      throw Error("Invalid dependency range for: " + dependency.id);
    }
  }
  for(const FileEntry& file : diff.addedModified) {
    const fs::path source = checkedTargetPath(after, file.path);
    const std::string storedHash = store_.putFile(source);
    std::error_code sizeError;
    const std::uintmax_t sourceSize = fs::file_size(source, sizeError);
    if(storedHash != file.hash || sizeError || sourceSize != file.size || hashFile(source) != storedHash) {
      throw Error("Source file changed while creating modkit: " + file.path);
    }
    modkit.files.push_back(file);
  }
  for(const std::string& deletion : diff.deletions) {
    modkit.deletions.push_back(normalizePath(fs::u8path(deletion)));
  }
  modkit.hash = computeModkitHash(modkit);
  const fs::path path = modkitPath(id, version);
  if(fs::exists(path)) {
    const Modkit existing = tsc::loadModkit(path);
    if(existing.hash == modkit.hash) {
      return existing;
    }
    throw Error("Modkit version is immutable: " + id + " " + version);
  }
  saveModkit(modkit, path);
  return tsc::loadModkit(path);
}

Modkit Manager::loadModkit(const std::string& id, const std::string& version) const
{
  return tsc::loadModkit(modkitPath(id, version));
}

std::vector<Modkit> Manager::listModkits() const
{
  std::vector<Modkit> result;
  const fs::path root = libraryRoot_ / "modkits";
  if(!fs::is_directory(root)) {
    return result;
  }
  for(const auto& entry : fs::recursive_directory_iterator(root)) {
    if(entry.is_regular_file() && entry.path().extension() == ".xml") {
      result.push_back(tsc::loadModkit(entry.path()));
    }
  }
  std::sort(result.begin(), result.end(), [](const Modkit& left, const Modkit& right) {
    return std::tie(left.id, left.version) < std::tie(right.id, right.version);
  });
  return result;
}

Profile Manager::createProfile(const std::string& id, const std::string& name,
  ProfileKind kind, const std::string& routeProfileId)
{
  validateId(id);
  if(kind == ProfileKind::Scenario) {
    if(routeProfileId.empty()) {
      throw Error("A scenario profile requires a route profile");
    }
    const Profile route = loadProfile(routeProfileId);
    if(route.kind != ProfileKind::Route) {
      throw Error("Referenced profile is not a route profile: " + routeProfileId);
    }
  }
  else if(!routeProfileId.empty()) {
    throw Error("A route profile cannot reference another route profile");
  }
  const fs::path path = profilePath(id);
  if(fs::exists(path)) {
    throw Error("Profile already exists: " + id);
  }
  Profile profile;
  profile.id = id;
  profile.name = name;
  profile.kind = kind;
  profile.routeProfileId = routeProfileId;
  saveProfile(profile, path);
  return profile;
}

Profile Manager::loadProfile(const std::string& id) const
{
  return tsc::loadProfile(profilePath(id));
}

Profile Manager::addModkit(const std::string& profileId, const std::string& modkitId,
  const std::string& version)
{
  Profile profile = loadProfile(profileId);
  const Modkit modkit = loadModkit(modkitId, version);
  for(const ModkitRef& ref : profile.modkits) {
    if(ref.id == modkitId) {
      if(ref.version == version && ref.hash == modkit.hash) {
        return profile;
      }
      throw Error("A profile cannot contain two versions of modkit: " + modkitId);
    }
  }
  profile.modkits.push_back({modkit.id, modkit.version, modkit.hash});
  saveProfile(profile, profilePath(profileId));
  return profile;
}

Profile Manager::setOverride(const std::string& profileId, const std::string& path,
  const std::string& modkitId)
{
  Profile profile = loadProfile(profileId);
  const std::string normalized = normalizePath(fs::u8path(path));
  std::vector<ModkitRef> available = profile.modkits;
  if(profile.kind == ProfileKind::Scenario) {
    const Profile route = loadProfile(profile.routeProfileId);
    available.insert(available.end(), route.modkits.begin(), route.modkits.end());
  }
  const auto found = std::find_if(available.begin(), available.end(), [&](const ModkitRef& ref) {
    return ref.id == modkitId;
  });
  if(found == available.end()) {
    throw Error("Override modkit is not part of the effective profile: " + modkitId);
  }
  const auto existing = std::find_if(profile.overrides.begin(), profile.overrides.end(), [&](const FileOverride& fileOverride) {
    return pathKey(fileOverride.path) == pathKey(normalized);
  });
  if(existing == profile.overrides.end()) {
    profile.overrides.push_back({normalized, modkitId});
  }
  else {
    existing->modkitId = modkitId;
    existing->path = normalized;
  }
  saveProfile(profile, profilePath(profileId));
  return profile;
}

State Manager::loadState() const
{
  return tsc::loadState(statePath());
}

ActivationReport Manager::activate(const std::string& profileId, ActivationProgressCallback progress)
{
  if(fs::exists(journalPath()) || fs::exists(legacyJournalPath())) {
    recover();
  }
  const Profile profile = loadProfile(profileId);
  std::vector<ModkitRef> refs;
  std::vector<FileOverride> overrides;
  if(profile.kind == ProfileKind::Scenario) {
    const Profile route = loadProfile(profile.routeProfileId);
    if(route.kind != ProfileKind::Route) {
      throw Error("Scenario route reference is not a route profile");
    }
    refs = route.modkits;
    overrides = route.overrides;
  }
  refs.insert(refs.end(), profile.modkits.begin(), profile.modkits.end());
  for(const FileOverride& fileOverride : profile.overrides) {
    const auto existing = std::find_if(overrides.begin(), overrides.end(), [&](const FileOverride& candidate) {
      return pathKey(candidate.path) == pathKey(fileOverride.path);
    });
    if(existing == overrides.end()) {
      overrides.push_back(fileOverride);
    }
    else {
      *existing = fileOverride;
    }
  }

  std::vector<EffectiveModkit> effective;
  std::map<std::string, std::size_t> byId;
  for(const ModkitRef& ref : refs) {
    Modkit modkit = loadModkit(ref.id, ref.version);
    if(modkit.hash != ref.hash) {
      throw Error("Pinned modkit hash mismatch: " + ref.id + " " + ref.version);
    }
    const auto existing = byId.find(ref.id);
    if(existing != byId.end()) {
      if(effective[existing->second].modkit.hash != modkit.hash) {
        throw Error("Multiple versions of one modkit in profile: " + ref.id);
      }
      continue;
    }
    byId.emplace(ref.id, effective.size());
    effective.push_back({modkit, effective.size()});
  }

  std::vector<std::vector<std::size_t>> dependents(effective.size());
  std::vector<std::size_t> indegree(effective.size(), 0);
  for(std::size_t index = 0; index < effective.size(); ++index) {
    std::set<std::size_t> uniqueDependencies;
    for(const Dependency& dependency : effective[index].modkit.dependencies) {
      const auto found = byId.find(dependency.id);
      if(found == byId.end()) {
        throw Error("Missing dependency " + dependency.id + " for " + effective[index].modkit.id);
      }
      const std::size_t dependencyIndex = found->second;
      if(!versionInRange(effective[dependencyIndex].modkit.version, dependency)) {
        throw Error("Dependency version out of range: " + dependency.id);
      }
      if(dependencyIndex == index) {
        throw Error("Modkit depends on itself: " + effective[index].modkit.id);
      }
      if(uniqueDependencies.insert(dependencyIndex).second) {
        dependents[dependencyIndex].push_back(index);
        ++indegree[index];
      }
    }
  }

  std::vector<EffectiveModkit> ordered;
  std::vector<bool> emitted(effective.size(), false);
  for(std::size_t count = 0; count < effective.size(); ++count) {
    std::size_t best = effective.size();
    for(std::size_t index = 0; index < effective.size(); ++index) {
      if(emitted[index] || indegree[index] != 0) {
        continue;
      }
      if(best == effective.size() || categoryRank(effective[index].modkit.category) < categoryRank(effective[best].modkit.category) ||
        (categoryRank(effective[index].modkit.category) == categoryRank(effective[best].modkit.category) && effective[index].order < effective[best].order)) {
        best = index;
      }
    }
    if(best == effective.size()) {
      throw Error("Dependency cycle detected in profile: " + profileId);
    }
    emitted[best] = true;
    ordered.push_back(effective[best]);
    for(const std::size_t dependent : dependents[best]) {
      --indegree[dependent];
    }
  }

  std::map<std::string, std::vector<DesiredFile>> candidates;
  for(const EffectiveModkit& item : ordered) {
    for(const std::string& deletion : item.modkit.deletions) {
      const std::string path = normalizePath(fs::u8path(deletion));
      candidates[pathKey(path)].push_back({path, "", item.modkit.id, true});
    }
    for(const FileEntry& file : item.modkit.files) {
      const std::string path = normalizePath(fs::u8path(file.path));
      candidates[pathKey(path)].push_back({path, file.hash, item.modkit.id, false});
      if(!store_.contains(file.hash)) {
        throw Error("Missing store blob for " + path + ": " + file.hash);
      }
    }
  }

  std::map<std::string, FileOverride> overrideByPath;
  for(const FileOverride& fileOverride : overrides) {
    overrideByPath[pathKey(fileOverride.path)] = fileOverride;
  }
  std::map<std::string, DesiredFile> desired;
  std::vector<std::string> conflicts;
  for(const auto& item : candidates) {
    const std::string& key = item.first;
    const std::vector<DesiredFile>& options = item.second;
    const auto caseVariant = std::find_if(options.begin(), options.end(), [&](const DesiredFile& candidate) {
      return candidate.path != options.front().path;
    });
    if(caseVariant != options.end()) {
      throw Error("Case-variant paths require an explicit mapping: " + options.front().path + " and " + caseVariant->path);
    }
    const auto override = overrideByPath.find(key);
    if(override != overrideByPath.end()) {
      const auto selected = std::find_if(options.begin(), options.end(), [&](const DesiredFile& candidate) {
        return candidate.sourceModkit == override->second.modkitId;
      });
      if(selected == options.end()) {
        throw Error("Override modkit has no candidate for path: " + options.front().path);
      }
      desired[key] = *selected;
      overrideByPath.erase(override);
      continue;
    }
    const auto different = std::find_if(options.begin(), options.end(), [&](const DesiredFile& candidate) {
      return candidate.hash != options.front().hash || candidate.deletion != options.front().deletion;
    });
    if(different != options.end()) {
      std::ostringstream conflict;
      conflict << options.front().path << " (";
      for(std::size_t index = 0; index < options.size(); ++index) {
        if(index > 0) conflict << ", ";
        conflict << options[index].sourceModkit << "=" << (options[index].deletion ? "delete" : options[index].hash);
      }
      conflict << ")";
      conflicts.push_back(conflict.str());
    }
    else {
      desired[key] = options.back();
    }
  }
  if(!overrideByPath.empty()) {
    throw Error("Override path is not present in the effective profile: " + overrideByPath.begin()->second.path);
  }
  if(!conflicts.empty()) {
    throw Error(joinConflicts(conflicts));
  }

  const State oldState = loadState();
  State newState;
  newState.activeProfileId = profileId;
  std::vector<PlannedOperation> operations;
  ActivationReport report;
  std::set<std::string> keys;
  for(const auto& item : desired) keys.insert(item.first);
  for(const auto& item : oldState.files) keys.insert(item.first);

  for(const std::string& key : keys) {
    const auto desiredItem = desired.find(key);
    const auto oldItem = oldState.files.find(key);
    if(desiredItem != desired.end() && oldItem != oldState.files.end() && desiredItem->second.path != oldItem->second.path) {
      throw Error("Case-variant path change requires an explicit mapping: " + oldItem->second.path + " and " + desiredItem->second.path);
    }
    const std::string path = desiredItem != desired.end() ? desiredItem->second.path : oldItem->second.path;
    const fs::path target = checkedTargetPath(gameRoot_, path);
    const bool currentExists = fs::exists(target);
    if(currentExists && !fs::is_regular_file(target)) {
      throw Error("Activation target is not a regular file: " + target.u8string());
    }
    const std::string currentHash = currentExists ? hashFile(target) : "";
    bool hadOriginal = false;
    std::string originalHash;
    if(oldItem != oldState.files.end()) {
      const bool expectedExists = !oldItem->second.hash.empty();
      if(currentExists != expectedExists || (currentExists && currentHash != oldItem->second.hash)) {
        throw Error("Externally modified managed file: " + path);
      }
      hadOriginal = oldItem->second.hadOriginal;
      originalHash = oldItem->second.originalHash;
      if(hadOriginal && !store_.contains(originalHash)) {
        throw Error("Original backup is missing for: " + path);
      }
    }
    else if(currentExists) {
      hadOriginal = true;
      originalHash = store_.putFile(target);
    }

    if(desiredItem != desired.end()) {
      const DesiredFile& wanted = desiredItem->second;
      StateFile stateFile;
      stateFile.path = wanted.path;
      stateFile.hash = wanted.hash;
      stateFile.sourceModkit = wanted.sourceModkit;
      stateFile.hadOriginal = hadOriginal;
      stateFile.originalHash = originalHash;
      newState.files[key] = stateFile;
      const bool afterExists = !wanted.deletion;
      if(currentExists == afterExists && (!afterExists || currentHash == wanted.hash)) {
        ++report.unchanged;
        continue;
      }
      PlannedOperation operation;
      operation.journal.path = wanted.path;
      operation.journal.type = afterExists ? OperationType::Copy : OperationType::Remove;
      operation.journal.beforeExists = currentExists;
      operation.journal.beforeHash = currentHash;
      operation.journal.afterExists = afterExists;
      operation.journal.afterHash = afterExists ? wanted.hash : "";
      operation.sourceHash = wanted.hash;
      operations.push_back(operation);
    }
    else {
      if(oldItem == oldState.files.end()) {
        continue;
      }
      if(hadOriginal) {
        if(!currentExists || currentHash != originalHash) {
          PlannedOperation operation;
          operation.journal.path = path;
          operation.journal.type = OperationType::Restore;
          operation.journal.beforeExists = currentExists;
          operation.journal.beforeHash = currentHash;
          operation.journal.afterExists = true;
          operation.journal.afterHash = originalHash;
          operation.sourceHash = originalHash;
          operations.push_back(operation);
        }
        else {
          ++report.unchanged;
        }
      }
      else if(currentExists) {
        PlannedOperation operation;
        operation.journal.path = path;
        operation.journal.type = OperationType::Remove;
        operation.journal.beforeExists = true;
        operation.journal.beforeHash = currentHash;
        operation.journal.afterExists = false;
        operations.push_back(operation);
      }
      else {
        ++report.unchanged;
      }
    }
  }

  for(const PlannedOperation& operation : operations) {
    if(operation.journal.beforeExists && !store_.contains(operation.journal.beforeHash)) {
      throw Error("Rollback blob is missing for: " + operation.journal.path);
    }
  }

  const bool hadState = fs::exists(statePath());
  if(hadState) {
    copyFileVerified(statePath(), rollbackStatePath(), "");
  }
  else {
    removeIfExists(rollbackStatePath());
  }
  try {
    {
      JournalWriter writer(journalPath(), JournalOpenMode::Create, hadState);
      for(std::size_t index = 0; index < operations.size(); ++index) {
        const PlannedOperation& planned = operations[index];
        if(index == 0) {
          writer.appendOperation(index, planned.journal);
        }
        else {
          writer.appendOperationAndApplied(index, planned.journal, index - 1);
          if(progress) {
            progress(ActivationProgress{index, operations.size(), operations[index - 1].journal.path});
          }
        }
        const fs::path target = checkedTargetPath(gameRoot_, planned.journal.path);
        switch(planned.journal.type) {
          case OperationType::Copy:
            store_.copyBlobTo(planned.sourceHash, target);
            ++report.copied;
            break;
          case OperationType::Remove:
            removeIfExists(target);
            ++report.removed;
            break;
          case OperationType::Restore:
            store_.copyBlobTo(planned.sourceHash, target);
            ++report.restored;
            break;
        }
      }
      if(!operations.empty()) {
        const std::size_t last = operations.size() - 1;
        writer.appendStatus(last, OperationStatus::Applied);
        if(progress) {
          progress(ActivationProgress{operations.size(), operations.size(), operations.back().journal.path});
        }
      }
    }
    saveState(newState, statePath());
    removeIfExists(journalPath());
    removeIfExists(rollbackStatePath());
  }
  catch(const std::exception& operationError) {
    try {
      recover();
    }
    catch(const std::exception& recoveryError) {
      throw Error(std::string(operationError.what()) + "; recovery failed: " + recoveryError.what());
    }
    throw;
  }
  return report;
}

void Manager::recover()
{
  const bool hasJournal = fs::exists(journalPath());
  const bool hasLegacyJournal = fs::exists(legacyJournalPath());
  if(hasJournal && hasLegacyJournal) {
    throw Error("Multiple journals found; manual recovery required");
  }
  if(!hasJournal && !hasLegacyJournal) {
    return;
  }
  const fs::path activeJournalPath = hasJournal ? journalPath() : legacyJournalPath();
  Journal journal = hasJournal ? loadJournal(activeJournalPath) : loadLegacyJournal(activeJournalPath);
  std::unique_ptr<JournalWriter> writer;
  if(hasJournal) {
    writer = std::make_unique<JournalWriter>(activeJournalPath, JournalOpenMode::Append);
  }
  const auto markRolledBack = [&](std::size_t operationIndex) {
    journal.operations[operationIndex].status = OperationStatus::RolledBack;
    if(writer) {
      writer->appendStatus(operationIndex, OperationStatus::RolledBack);
    }
    else {
      saveLegacyJournal(journal, activeJournalPath);
    }
  };
  for(std::size_t index = journal.operations.size(); index > 0; --index) {
    const std::size_t operationIndex = index - 1;
    JournalOperation& operation = journal.operations[operationIndex];
    const fs::path target = checkedTargetPath(gameRoot_, operation.path);
    const bool currentExists = fs::exists(target);
    const std::string currentHash = currentExists ? hashFile(target) : "";
    const bool matchesAfter = currentExists == operation.afterExists && (!operation.afterExists || currentHash == operation.afterHash);
    const bool matchesBefore = currentExists == operation.beforeExists && (!operation.beforeExists || currentHash == operation.beforeHash);
    if(operation.status == OperationStatus::RolledBack) {
      if(!matchesBefore) {
        throw Error("Recovery conflict after rollback for: " + operation.path);
      }
      continue;
    }
    if(operation.status == OperationStatus::Prepared) {
      if(!matchesBefore) {
        throw Error("Recovery is uncertain for a prepared operation; manual decision required for: " + operation.path);
      }
      markRolledBack(operationIndex);
      continue;
    }
    if(!matchesAfter) {
      throw Error("Recovery conflict; automatic rollback stopped for: " + operation.path);
    }
    if(operation.beforeExists) {
      store_.copyBlobTo(operation.beforeHash, target);
    }
    else if(currentExists) {
      removeIfExists(target);
    }
    markRolledBack(operationIndex);
  }
  writer.reset();
  if(journal.hadState) {
    if(!fs::is_regular_file(rollbackStatePath())) {
      throw Error("Rollback state is missing");
    }
    copyFileVerified(rollbackStatePath(), statePath(), "");
  }
  else {
    removeIfExists(statePath());
  }
  removeIfExists(activeJournalPath);
  removeIfExists(rollbackStatePath());
}
}
