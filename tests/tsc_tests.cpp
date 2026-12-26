#include "tsc/Manager.h"
#include "tsc/Hashing.h"
#include "tsc/Journal.h"
#include "tsc/Util.h"

#include <atomic>
#include <chrono>
#include <fstream>
#include <functional>
#include <iostream>
#include <vector>

namespace
{
namespace fs = tsc::fs;

class TempDirectory
{
public:
  TempDirectory()
  {
    static std::atomic<unsigned long long> counter{0};
    const auto ticks = std::chrono::high_resolution_clock::now().time_since_epoch().count();
    path_ = fs::temp_directory_path() / ("omtsc-tests-" + std::to_string(ticks) + "-" + std::to_string(counter.fetch_add(1)));
    fs::create_directories(path_);
  }

  ~TempDirectory()
  {
    std::error_code error;
    fs::remove_all(path_, error);
  }

  fs::path path(const std::string& relative = "") const
  {
    return relative.empty() ? path_ : path_ / fs::u8path(relative);
  }

private:
  fs::path path_;
};

class CurrentPathGuard
{
public:
  explicit CurrentPathGuard(const fs::path& path) : old_(fs::current_path())
  {
    fs::current_path(path);
  }

  ~CurrentPathGuard()
  {
    std::error_code error;
    fs::current_path(old_, error);
  }

private:
  fs::path old_;
};

void writeFile(const fs::path& path, const std::string& content)
{
  fs::create_directories(path.parent_path());
  std::ofstream output(path, std::ios::binary | std::ios::trunc);
  if(!output) {
    throw std::runtime_error("Cannot write test file: " + path.u8string());
  }
  output.write(content.data(), static_cast<std::streamsize>(content.size()));
}

std::string readFile(const fs::path& path)
{
  std::ifstream input(path, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

void expect(bool condition, const std::string& message)
{
  if(!condition) {
    throw std::runtime_error(message);
  }
}

template<typename Exception = tsc::Error, typename Function>
void expectThrow(Function&& function, const std::string& message)
{
  try {
    function();
  }
  catch(const Exception&) {
    return;
  }
  throw std::runtime_error(message);
}

void testPathsAndVersions()
{
  expect(tsc::normalizePath(fs::path("Content\\Route\\file.txt")) == "Content/Route/file.txt", "Path normalization failed");
  expect(tsc::pathKey("Content/Route/File.txt") == tsc::pathKey("content/route/file.TXT"), "Path keys are not case-insensitive");
  expectThrow([&] { tsc::normalizePath(fs::path("../outside")); }, "Parent path was accepted");
  expectThrow([&] { tsc::normalizePath(fs::path("Content/../outside")); }, "Embedded parent path was accepted");
  expectThrow([&] { tsc::normalizePath(fs::path("/absolute")); }, "Absolute path was accepted");
  expectThrow([&] { tsc::normalizePath(fs::path("C:/absolute")); }, "Drive path was accepted");
  expectThrow([&] { tsc::normalizePath(fs::path("Content/CON.txt")); }, "Reserved device name was accepted");
  expectThrow([&] { tsc::normalizePath(fs::path("Content/file.")); }, "Trailing dot was accepted");
  expectThrow([&] { tsc::normalizePath(fs::path("Content/file:stream")); }, "Alternate data stream was accepted");
  expectThrow([&] { tsc::normalizePath(fs::path("Content/bad?.txt")); }, "Reserved Windows character was accepted");
  const std::string earlyFog = std::string("Assets/SAD2016/KoeblitzerBerglandV3/Weather/TTB Fr") + "\xC3\xBC" + "hnebel.bin";
  tsc::validateUtf8(earlyFog);
  expect(tsc::normalizePath(fs::u8path(earlyFog)) == earlyFog, "UTF-8 path was not preserved");
  const std::string upperUmlaut = std::string("Content/") + "\xC3\x9C" + ".bin";
  const std::string lowerUmlaut = std::string("Content/") + "\xC3\xBC" + ".bin";
  expect(tsc::pathKey(upperUmlaut) == tsc::pathKey(lowerUmlaut), "Unicode umlaut case folding failed");
  const std::string upperGreek = std::string("Content/") + "\xCE\xA9";
  const std::string lowerGreek = std::string("Content/") + "\xCF\x89";
  expect(tsc::pathKey(upperGreek) == tsc::pathKey(lowerGreek), "Greek case folding failed");
  const std::string capitalSharpS = std::string("Content/") + "\xE1\xBA\x9E";
  const std::string smallSharpS = std::string("Content/") + "\xC3\x9F";
  expect(tsc::pathKey(capitalSharpS) == tsc::pathKey(smallSharpS), "Simple sharp-S case folding failed");
  const std::string lowerOUmlaut = std::string("Content/") + "\xC3\xB6" + ".bin";
  expect(tsc::pathKey(lowerUmlaut) != tsc::pathKey(lowerOUmlaut), "Distinct Unicode paths were folded together");
  expectThrow([] { tsc::validateUtf8(std::string("Content/\xC3\x28")); }, "Invalid UTF-8 continuation was accepted");
  expectThrow([] { tsc::validateUtf8(std::string("Content/\xC0\xAF")); }, "Overlong UTF-8 was accepted");
  expectThrow([] { tsc::validateUtf8(std::string("Content/\xED\xA0\x80")); }, "UTF-8 surrogate was accepted");
  expectThrow([] { tsc::validateUtf8(std::string("Content/\xE2\x82")); }, "Truncated UTF-8 was accepted");
  expect(tsc::compareVersions("1.2", "1.10") < 0, "Numeric version comparison failed");
  expect(tsc::compareVersions("1.2", "1.2.0") == 0, "Version padding failed");
  expectThrow([&] { tsc::compareVersions("999999999999999999999999", "1"); }, "Out-of-range version segment was not reported");
}

void testSnapshotDiff()
{
  TempDirectory temp;
  writeFile(temp.path("before/Content/route.txt"), "old");
  writeFile(temp.path("before/Content/same.txt"), "same");
  writeFile(temp.path("before/Assets/deleted.txt"), "deleted");
  writeFile(temp.path("after/Content/route.txt"), "new");
  writeFile(temp.path("after/Content/same.txt"), "same");
  writeFile(temp.path("after/Assets/added.txt"), "added");
  const tsc::Snapshot before = tsc::takeSnapshot(temp.path("before"));
  const tsc::Snapshot after = tsc::takeSnapshot(temp.path("after"));
  const tsc::Diff diff = tsc::diffSnapshots(before, after);
  expect(diff.addedModified.size() == 2, "Unexpected added/modified count");
  expect(diff.deletions.size() == 1 && diff.deletions.front() == "Assets/deleted.txt", "Unexpected deletion diff");
  tsc::saveSnapshot(after, temp.path("snapshot.xml"));
  const tsc::Snapshot loaded = tsc::loadSnapshot(temp.path("snapshot.xml"));
  expect(loaded.files.size() == after.files.size(), "Snapshot roundtrip failed");
  {
    CurrentPathGuard guard(temp.path());
    tsc::saveSnapshot(after, fs::path("relative-snapshot.xml"));
    expect(fs::exists(temp.path("relative-snapshot.xml")), "Relative output without a parent directory failed");
  }
  std::error_code linkError;
  fs::create_directory_symlink(temp.path("after"), temp.path("root-link"), linkError);
  if(!linkError) {
    expectThrow([&] { tsc::takeSnapshot(temp.path("root-link")); }, "Symbolic snapshot root was accepted");
  }
}

void testStreamingCopy()
{
  TempDirectory temp;
  writeFile(temp.path("source.txt"), "streaming-content");
  writeFile(temp.path("target.txt"), "original");
  tsc::HashAccumulator hash;
  const std::string first = "streaming";
  const std::string second = "-content";
  hash.update(first.data(), first.size());
  hash.update(second.data(), second.size());
  expect(hash.digest() == tsc::hashString("streaming-content"), "Streaming hash mismatch");
  expectThrow([&] { tsc::copyFileVerified(temp.path("source.txt"), temp.path("target.txt"), std::string(16, '0')); }, "Copy hash mismatch was accepted");
  expect(readFile(temp.path("target.txt")) == "original", "Hash mismatch replaced the target file");
  tsc::copyFileVerified(temp.path("source.txt"), temp.path("target.txt"), tsc::hashFile(temp.path("source.txt")));
  expect(readFile(temp.path("target.txt")) == "streaming-content", "Verified streaming copy failed");
}

std::size_t countFiles(const fs::path& root)
{
  std::size_t count = 0;
  if(!fs::is_directory(root)) {
    return count;
  }
  for(const auto& entry : fs::recursive_directory_iterator(root)) {
    if(entry.is_regular_file()) {
      ++count;
    }
  }
  return count;
}

void testModkitStore()
{
  TempDirectory temp;
  fs::create_directories(temp.path("game"));
  fs::create_directories(temp.path("before"));
  writeFile(temp.path("after/Content/a.txt"), "same-content");
  writeFile(temp.path("after/Assets/b.txt"), "same-content");
  tsc::Manager manager = tsc::Manager::initialize(temp.path("library"), temp.path("game"));
  expectThrow([&] {
    manager.createModkit("Upper", "Upper", "1.0", tsc::Category::Route,
      temp.path("before"), temp.path("after"), {}, true, true);
  }, "Uppercase modkit id was accepted");
  expectThrow([&] { manager.createProfile("con", "Reserved", tsc::ProfileKind::Route); }, "Reserved profile id was accepted");
  expectThrow([&] { manager.createProfile("trailing.", "Trailing", tsc::ProfileKind::Route); }, "Trailing-dot profile id was accepted");
  const tsc::Modkit modkit = manager.createModkit("sample", "Sample", "1.0", tsc::Category::Route,
    temp.path("before"), temp.path("after"), {}, true, true);
  expect(modkit.files.size() == 2, "Modkit file count mismatch");
  expect(tsc::validHash(modkit.hash), "Modkit hash is invalid");
  expect(countFiles(temp.path("library/blobs")) == 1, "Identical blobs were not deduplicated");
  expect(manager.loadModkit("sample", "1.0").hash == modkit.hash, "Modkit roundtrip failed");
  expect(manager.createModkit("sample", "Sample", "1.0", tsc::Category::Route,
    temp.path("before"), temp.path("after"), {}, true, true).hash == modkit.hash, "Idempotent create failed");
  writeFile(temp.path("after/Content/a.txt"), "changed");
  expectThrow([&] {
    manager.createModkit("sample", "Sample", "1.0", tsc::Category::Route,
      temp.path("before"), temp.path("after"), {}, true, true);
  }, "Immutable modkit version was overwritten");

  const fs::path manifestPath = temp.path("library/modkits/sample/1.0.xml");
  std::string manifest = readFile(manifestPath);
  const std::size_t hashAttribute = manifest.find("hash=\"");
  expect(hashAttribute != std::string::npos, "Manifest hash attribute is missing");
  const std::size_t hashValue = hashAttribute + 6;
  manifest[hashValue] = manifest[hashValue] == '0' ? '1' : '0';
  writeFile(manifestPath, manifest);
  expectThrow([&] { manager.loadModkit("sample", "1.0"); }, "Tampered manifest hash was accepted");
}

void testUtf8Roundtrip()
{
  TempDirectory temp;
  const std::string relative = std::string("Assets/SAD2016/KoeblitzerBerglandV3/Weather/TTB Fr") + "\xC3\xBC" + "hnebel.bin";
  const fs::path relativePath = fs::u8path(relative);
  const fs::path library = temp.path(std::string("bibliothek-") + "\xC3\xA4");
  const fs::path game = temp.path(std::string("spiel-") + "\xC3\xB6");
  fs::create_directories(game);
  fs::create_directories(temp.path("before"));
  writeFile(game / relativePath, "original");
  writeFile(temp.path("after") / relativePath, "modified");
  tsc::Manager manager = tsc::Manager::initialize(library, game);
  const std::string name = std::string("Im K") + "\xC3\xB6" + "blitzer Bergland 3v2";
  const tsc::Modkit modkit = manager.createModkit("utf8-mod", name, "1.0", tsc::Category::Route,
    temp.path("before"), temp.path("after"), {}, true, true);
  expect(modkit.files.size() == 1 && modkit.files.front().path == relative, "UTF-8 modkit path was not preserved");

  tsc::Manager opened = tsc::Manager::open(library);
  const tsc::Modkit loaded = opened.loadModkit(modkit.id, modkit.version);
  expect(loaded.name == name && loaded.files.front().path == relative, "UTF-8 XML roundtrip failed");
  opened.createProfile("utf8-profile", "UTF-8", tsc::ProfileKind::Route);
  opened.addModkit("utf8-profile", modkit.id, modkit.version);
  opened.activate("utf8-profile");
  expect(readFile(game / relativePath) == "modified", "UTF-8 file was not activated");
  expect(opened.loadState().files.at(tsc::pathKey(relative)).hadOriginal, "UTF-8 original backup was not tracked");

  opened.createProfile("empty-profile", "Empty", tsc::ProfileKind::Route);
  const tsc::ActivationReport report = opened.activate("empty-profile");
  expect(report.restored == 1, "UTF-8 original restore count mismatch");
  expect(readFile(game / relativePath) == "original", "UTF-8 original file was not restored");
}

void testActivationAndRestore()
{
  TempDirectory temp;
  writeFile(temp.path("game/Content/shared.txt"), "original");
  writeFile(temp.path("game/Assets/untouched.txt"), "untouched");
  fs::create_directories(temp.path("empty"));
  writeFile(temp.path("route/Content/shared.txt"), "route");
  writeFile(temp.path("route/Content/route-only.txt"), "route-only");
  writeFile(temp.path("scenario/Content/shared.txt"), "scenario");
  writeFile(temp.path("scenario/Content/scenario-only.txt"), "scenario-only");
  tsc::Manager manager = tsc::Manager::initialize(temp.path("library"), temp.path("game"));
  const tsc::Modkit routeModkit = manager.createModkit("route-mod", "Route", "1.0", tsc::Category::Route,
    temp.path("empty"), temp.path("route"), {}, true, true);
  const tsc::Modkit scenarioModkit = manager.createModkit("scenario-mod", "Scenario", "1.0", tsc::Category::Scenario,
    temp.path("empty"), temp.path("scenario"), {}, true, true);
  manager.createProfile("route-profile", "Route", tsc::ProfileKind::Route);
  manager.addModkit("route-profile", routeModkit.id, routeModkit.version);
  std::vector<tsc::ActivationProgress> progressEvents;
  tsc::ActivationReport report = manager.activate("route-profile", [&](const tsc::ActivationProgress& progress) {
    progressEvents.push_back(progress);
  });
  expect(report.copied == 2, "Route activation copy count mismatch");
  expect(progressEvents.size() == 2 && progressEvents.front().completed == 1 && progressEvents.back().completed == 2 &&
    progressEvents.back().total == 2, "Activation progress was not reported");
  expect(readFile(temp.path("game/Content/shared.txt")) == "route", "Route file was not activated");
  expect(readFile(temp.path("game/Assets/untouched.txt")) == "untouched", "Unmanaged file was changed");
  expect(manager.loadState().files.at(tsc::pathKey("Content/shared.txt")).hadOriginal, "Original backup was not tracked");

  manager.createProfile("scenario-profile", "Scenario", tsc::ProfileKind::Scenario, "route-profile");
  manager.addModkit("scenario-profile", scenarioModkit.id, scenarioModkit.version);
  expectThrow([&] { manager.activate("scenario-profile"); }, "Hash conflict was not blocked");
  expect(readFile(temp.path("game/Content/shared.txt")) == "route", "Conflict changed the active file");
  manager.setOverride("scenario-profile", "Content/shared.txt", scenarioModkit.id);
  manager.activate("scenario-profile");
  expect(readFile(temp.path("game/Content/shared.txt")) == "scenario", "Confirmed override was not activated");
  expect(fs::exists(temp.path("game/Content/scenario-only.txt")), "Scenario file is missing");

  manager.activate("route-profile");
  expect(readFile(temp.path("game/Content/shared.txt")) == "route", "Route winner was not restored");
  expect(!fs::exists(temp.path("game/Content/scenario-only.txt")), "Scenario-only file was not removed");

  manager.createProfile("empty-profile", "Empty", tsc::ProfileKind::Route);
  report = manager.activate("empty-profile");
  expect(report.restored == 1, "Original restore count mismatch");
  expect(readFile(temp.path("game/Content/shared.txt")) == "original", "Original file was not restored");
  expect(!fs::exists(temp.path("game/Content/route-only.txt")), "Managed route file was not removed");

  manager.activate("route-profile");
  writeFile(temp.path("game/Content/shared.txt"), "external");
  expectThrow([&] { manager.activate("scenario-profile"); }, "External modification was not detected");
  expect(readFile(temp.path("game/Content/shared.txt")) == "external", "External modification was overwritten");
}

void testCaseVariantConflicts()
{
  TempDirectory temp;
  fs::create_directories(temp.path("game"));
  fs::create_directories(temp.path("empty"));
  writeFile(temp.path("after-a/Content/File.txt"), "a");
  writeFile(temp.path("after-b/content/file.txt"), "b");
  tsc::Manager manager = tsc::Manager::initialize(temp.path("library"), temp.path("game"));
  const tsc::Modkit modkitA = manager.createModkit("case-a", "Case A", "1.0", tsc::Category::Assets,
    temp.path("empty"), temp.path("after-a"), {}, true, true);
  const tsc::Modkit modkitB = manager.createModkit("case-b", "Case B", "1.0", tsc::Category::Assets,
    temp.path("empty"), temp.path("after-b"), {}, true, true);
  manager.createProfile("combined", "Combined", tsc::ProfileKind::Route);
  manager.addModkit("combined", modkitA.id, modkitA.version);
  manager.addModkit("combined", modkitB.id, modkitB.version);
  expectThrow([&] { manager.activate("combined"); }, "Case-variant candidates were not blocked");
  expect(!fs::exists(temp.path("game/Content/File.txt")), "Case-variant conflict wrote a file");
  expect(!fs::exists(temp.path("game/content/file.txt")), "Case-variant conflict wrote a second file");

  manager.createProfile("single-a", "Single A", tsc::ProfileKind::Route);
  manager.addModkit("single-a", modkitA.id, modkitA.version);
  manager.activate("single-a");
  manager.createProfile("single-b", "Single B", tsc::ProfileKind::Route);
  manager.addModkit("single-b", modkitB.id, modkitB.version);
  expectThrow([&] { manager.activate("single-b"); }, "Case-variant profile path change was not blocked");
  expect(readFile(temp.path("game/Content/File.txt")) == "a", "Case-variant profile change modified the active file");

  const std::string unicodeUpper = std::string("Content/") + "\xC3\x9C" + "ber.txt";
  const std::string unicodeLower = std::string("Content/") + "\xC3\xBC" + "ber.txt";
  writeFile(temp.path("unicode-source-a") / fs::u8path(unicodeUpper), "upper");
  writeFile(temp.path("unicode-source-b") / fs::u8path(unicodeLower), "lower");
  const tsc::Modkit unicodeA = manager.createModkit("unicode-a", "Unicode A", "1.0", tsc::Category::Assets,
    temp.path("empty"), temp.path("unicode-source-a"), {}, true, true);
  const tsc::Modkit unicodeB = manager.createModkit("unicode-b", "Unicode B", "1.0", tsc::Category::Assets,
    temp.path("empty"), temp.path("unicode-source-b"), {}, true, true);
  manager.createProfile("unicode-combined", "Unicode combined", tsc::ProfileKind::Route);
  manager.addModkit("unicode-combined", unicodeA.id, unicodeA.version);
  manager.addModkit("unicode-combined", unicodeB.id, unicodeB.version);
  expectThrow([&] { manager.activate("unicode-combined"); }, "Unicode case-variant candidates were not blocked");
  expect(readFile(temp.path("game/Content/File.txt")) == "a", "Unicode case conflict changed the active state");
}

void testDeletionAndDependencies()
{
  TempDirectory temp;
  writeFile(temp.path("game/Content/obsolete.txt"), "original");
  writeFile(temp.path("before/Content/obsolete.txt"), "original");
  fs::create_directories(temp.path("after"));
  fs::create_directories(temp.path("empty"));
  tsc::Manager manager = tsc::Manager::initialize(temp.path("library"), temp.path("game"));
  expectThrow([&] {
    manager.createModkit("delete-mod", "Delete", "1.0", tsc::Category::Assets,
      temp.path("before"), temp.path("after"), {}, true, false);
  }, "Deletion was not separately confirmed");
  const tsc::Modkit deletion = manager.createModkit("delete-mod", "Delete", "1.0", tsc::Category::Assets,
    temp.path("before"), temp.path("after"), {}, true, true);
  expect(deletion.deletions.size() == 1, "Deletion was not captured");
  manager.createProfile("delete-profile", "Delete", tsc::ProfileKind::Route);
  manager.addModkit("delete-profile", deletion.id, deletion.version);
  manager.activate("delete-profile");
  expect(!fs::exists(temp.path("game/Content/obsolete.txt")), "Confirmed deletion was not activated");
  manager.createProfile("empty-profile", "Empty", tsc::ProfileKind::Route);
  manager.activate("empty-profile");
  expect(readFile(temp.path("game/Content/obsolete.txt")) == "original", "Deleted original was not restored");

  const tsc::Modkit base = manager.createModkit("base", "Base", "1.5", tsc::Category::Assets,
    temp.path("empty"), temp.path("empty"), {}, true, true);
  const tsc::Modkit dependent = manager.createModkit("dependent", "Dependent", "1.0", tsc::Category::Route,
    temp.path("empty"), temp.path("empty"), {{"base", "1.0", "2.0"}}, true, true);
  manager.createProfile("missing-dependency", "Missing", tsc::ProfileKind::Route);
  manager.addModkit("missing-dependency", dependent.id, dependent.version);
  expectThrow([&] { manager.activate("missing-dependency"); }, "Missing dependency was not blocked");
  manager.addModkit("missing-dependency", base.id, base.version);
  manager.activate("missing-dependency");

  const tsc::Modkit cycleA = manager.createModkit("cycle-a", "Cycle A", "1.0", tsc::Category::Assets,
    temp.path("empty"), temp.path("empty"), {{"cycle-b", "", ""}}, true, true);
  const tsc::Modkit cycleB = manager.createModkit("cycle-b", "Cycle B", "1.0", tsc::Category::Assets,
    temp.path("empty"), temp.path("empty"), {{"cycle-a", "", ""}}, true, true);
  manager.createProfile("cycle-profile", "Cycle", tsc::ProfileKind::Route);
  manager.addModkit("cycle-profile", cycleA.id, cycleA.version);
  manager.addModkit("cycle-profile", cycleB.id, cycleB.version);
  expectThrow([&] { manager.activate("cycle-profile"); }, "Dependency cycle was not blocked");
}

void testGroupedJournalRecovery()
{
  TempDirectory temp;
  writeFile(temp.path("game/Content/a.txt"), "after-a");
  writeFile(temp.path("game/Content/b.txt"), "before-b");
  writeFile(temp.path("before-a.txt"), "before-a");
  writeFile(temp.path("before-b.txt"), "before-b");
  writeFile(temp.path("after-b.txt"), "after-b");
  tsc::Manager manager = tsc::Manager::initialize(temp.path("library"), temp.path("game"));
  tsc::Store store(temp.path("library/blobs"));
  const std::string beforeHashA = store.putFile(temp.path("before-a.txt"));
  const std::string beforeHashB = store.putFile(temp.path("before-b.txt"));
  const std::string afterHashA = tsc::hashFile(temp.path("game/Content/a.txt"));
  const std::string afterHashB = tsc::hashFile(temp.path("after-b.txt"));
  tsc::State oldState;
  oldState.activeProfileId = "old-profile";
  tsc::saveState(oldState, temp.path("library/state.xml"));
  fs::copy_file(temp.path("library/state.xml"), temp.path("library/state.rollback.xml"));
  const tsc::JournalOperation first{"Content/a.txt", tsc::OperationType::Copy, true, beforeHashA, true, afterHashA, tsc::OperationStatus::Prepared};
  const tsc::JournalOperation second{"Content/b.txt", tsc::OperationType::Copy, true, beforeHashB, true, afterHashB, tsc::OperationStatus::Prepared};
  {
    tsc::JournalWriter writer(temp.path("library/journal.log"), tsc::JournalOpenMode::Create, true);
    writer.appendOperation(0, first);
    writer.appendOperationAndApplied(1, second, 0);
  }
  manager.recover();
  expect(readFile(temp.path("game/Content/a.txt")) == "before-a", "Grouped journal did not roll back the applied operation");
  expect(readFile(temp.path("game/Content/b.txt")) == "before-b", "Grouped journal changed the prepared operation");
  expect(manager.loadState().activeProfileId == "old-profile", "Grouped journal did not restore state");
  expect(!fs::exists(temp.path("library/journal.log")), "Grouped journal was not cleaned up");
}

void testRecovery()
{
  TempDirectory temp;
  writeFile(temp.path("game/Content/file.txt"), "after");
  writeFile(temp.path("before.txt"), "before");
  tsc::Manager manager = tsc::Manager::initialize(temp.path("library"), temp.path("game"));
  tsc::Store store(temp.path("library/blobs"));
  const std::string beforeHash = store.putFile(temp.path("before.txt"));
  const std::string afterHash = tsc::hashFile(temp.path("game/Content/file.txt"));
  tsc::State oldState;
  oldState.activeProfileId = "old-profile";
  tsc::saveState(oldState, temp.path("library/state.xml"));
  fs::copy_file(temp.path("library/state.xml"), temp.path("library/state.rollback.xml"));
  const tsc::JournalOperation operation{"Content/file.txt", tsc::OperationType::Copy, true, beforeHash, true, afterHash, tsc::OperationStatus::Applied};
  const fs::path logPath = temp.path("library/journal.log");
  const fs::path legacyPath = temp.path("library/journal.xml");
  const auto writeLog = [&](tsc::OperationStatus status) {
    tsc::JournalOperation prepared = operation;
    prepared.status = tsc::OperationStatus::Prepared;
    tsc::JournalWriter writer(logPath, tsc::JournalOpenMode::Create, true);
    writer.appendOperation(0, prepared);
    if(status != tsc::OperationStatus::Prepared) {
      writer.appendStatus(0, status);
    }
  };

  writeLog(tsc::OperationStatus::Applied);
  manager.recover();
  expect(readFile(temp.path("game/Content/file.txt")) == "before", "Journal rollback did not restore before-state");
  expect(manager.loadState().activeProfileId == "old-profile", "Journal rollback did not restore state");
  expect(!fs::exists(logPath), "Journal was not cleaned up");

  writeFile(temp.path("game/Content/file.txt"), "after");
  fs::copy_file(temp.path("library/state.xml"), temp.path("library/state.rollback.xml"), fs::copy_options::overwrite_existing);
  writeLog(tsc::OperationStatus::Applied);
  writeFile(temp.path("game/Content/file.txt"), "external");
  expectThrow([&] { manager.recover(); }, "Recovery conflict was not detected");
  expect(readFile(temp.path("game/Content/file.txt")) == "external", "Recovery overwrote an external change");

  writeFile(temp.path("game/Content/file.txt"), "after");
  writeLog(tsc::OperationStatus::Prepared);
  expectThrow([&] { manager.recover(); }, "Uncertain prepared operation was rolled back automatically");
  expect(readFile(temp.path("game/Content/file.txt")) == "after", "Recovery overwrote an uncertain prepared operation");
  expect(fs::exists(logPath), "Uncertain recovery discarded its journal");

  writeFile(temp.path("game/Content/file.txt"), "before");
  manager.recover();
  expect(readFile(temp.path("game/Content/file.txt")) == "before", "Prepared before-state was not preserved");
  expect(!fs::exists(logPath), "Repeated recovery did not clean up its journal");

  writeFile(temp.path("game/Content/file.txt"), "after");
  fs::copy_file(temp.path("library/state.xml"), temp.path("library/state.rollback.xml"), fs::copy_options::overwrite_existing);
  writeLog(tsc::OperationStatus::Applied);
  const std::string logContent = readFile(logPath);
  expect(!logContent.empty() && logContent.back() == '\n', "Journal test record is not newline terminated");
  writeFile(logPath, logContent.substr(0, logContent.size() - 1));
  expectThrow([&] { manager.recover(); }, "Truncated journal record was not detected");
  expect(readFile(temp.path("game/Content/file.txt")) == "after", "Truncated journal caused an unsafe rollback");
  expect(fs::exists(logPath), "Truncated journal was discarded");
  fs::remove(logPath);

  tsc::Journal legacyJournal;
  legacyJournal.hadState = true;
  legacyJournal.operations.push_back(operation);
  tsc::saveLegacyJournal(legacyJournal, legacyPath);
  manager.recover();
  expect(readFile(temp.path("game/Content/file.txt")) == "before", "Legacy journal rollback failed");
  expect(!fs::exists(legacyPath), "Legacy journal was not cleaned up");

  writeFile(temp.path("game/Content/file.txt"), "after");
  writeLog(tsc::OperationStatus::Applied);
  tsc::saveLegacyJournal(legacyJournal, legacyPath);
  expectThrow([&] { manager.recover(); }, "Simultaneous new and legacy journals were not rejected");
  expect(readFile(temp.path("game/Content/file.txt")) == "after", "Conflicting journals caused a file change");
}
}

int main()
{
  const std::vector<std::pair<std::string, std::function<void()>>> tests = {
    {"paths and versions", testPathsAndVersions},
    {"snapshot diff", testSnapshotDiff},
    {"streaming copy", testStreamingCopy},
    {"modkit store", testModkitStore},
    {"utf8 roundtrip", testUtf8Roundtrip},
    {"activation and restore", testActivationAndRestore},
    {"case-variant conflicts", testCaseVariantConflicts},
    {"deletion and dependencies", testDeletionAndDependencies},
    {"grouped journal recovery", testGroupedJournalRecovery},
    {"recovery", testRecovery}
  };
  std::size_t failures = 0;
  for(const auto& test : tests) {
    try {
      test.second();
      std::cout << "[PASS] " << test.first << "\n";
    }
    catch(const std::exception& error) {
      ++failures;
      std::cerr << "[FAIL] " << test.first << ": " << error.what() << "\n";
    }
  }
  std::cout << tests.size() - failures << "/" << tests.size() << " tests passed\n";
  return failures == 0 ? 0 : 1;
}
