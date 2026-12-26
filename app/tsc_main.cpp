#include "tsc/Manager.h"

#include <chrono>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace
{
namespace fs = tsc::fs;

struct Arguments
{
  std::map<std::string, std::vector<std::string>> values;
  std::set<std::string> flags;

  bool has(const std::string& name) const
  {
    return values.find(name) != values.end() || flags.find(name) != flags.end();
  }

  std::string get(const std::string& name) const
  {
    const auto found = values.find(name);
    if(found == values.end() || found->second.empty()) {
      throw tsc::Error("Missing option: --" + name);
    }
    return found->second.front();
  }

  std::string get(const std::string& name, const std::string& fallback) const
  {
    const auto found = values.find(name);
    return found == values.end() || found->second.empty() ? fallback : found->second.front();
  }
};

void printUsage()
{
  std::cout <<
    "OpenModManTsc MVP\n"
    "Usage: openmodman-tsc <command> [options]\n\n"
    "  init --library DIR --game DIR\n"
    "  snapshot --source DIR --output FILE\n"
    "  diff --before DIR --after DIR\n"
    "  modkit-create --library DIR --id ID --name NAME --version VER --category TYPE --before DIR --after DIR [--dependency ID:MIN:MAX]... [--accept] [--accept-deletions]\n"
    "  modkit-list --library DIR\n"
    "  profile-create --library DIR --id ID --name NAME --kind route|scenario [--route ID]\n"
    "  profile-add --library DIR --profile ID --modkit ID --version VER\n"
    "  profile-override --library DIR --profile ID --path PATH --modkit ID\n"
    "  profile-show --library DIR --profile ID\n"
    "  activate --library DIR --profile ID\n"
    "  status --library DIR\n"
    "  recover --library DIR\n"
    "  help\n\n"
    "Categories: assets, route, rollingstock, scenario\n";
}

Arguments parseArguments(int argc, char** argv)
{
  Arguments result;
  for(int index = 2; index < argc; ++index) {
    const std::string token = argv[index];
    if(token.rfind("--", 0) != 0 || token.size() == 2) {
      throw tsc::Error("Unexpected argument: " + token);
    }
    const std::string name = token.substr(2);
    if(name == "accept" || name == "accept-deletions" || name == "help") {
      result.flags.insert(name);
      continue;
    }
    if(index + 1 >= argc || std::string(argv[index + 1]).rfind("--", 0) == 0) {
      throw tsc::Error("Missing value for option: --" + name);
    }
    result.values[name].push_back(argv[++index]);
  }
  return result;
}

void printDiff(const tsc::Diff& diff)
{
  for(const tsc::FileEntry& file : diff.addedModified) {
    std::cout << "A/M  " << file.path << "  " << file.hash << "\n";
  }
  for(const std::string& path : diff.deletions) {
    std::cout << "DEL  " << path << "\n";
  }
}

tsc::Dependency parseDependency(const std::string& value)
{
  const std::size_t first = value.find(':');
  const std::size_t second = first == std::string::npos ? std::string::npos : value.find(':', first + 1);
  if(first == std::string::npos || second == std::string::npos) {
    throw tsc::Error("Dependency must have the form ID:MIN:MAX");
  }
  tsc::Dependency dependency;
  dependency.id = value.substr(0, first);
  dependency.minVersion = value.substr(first + 1, second - first - 1);
  dependency.maxVersion = value.substr(second + 1);
  if(dependency.id.empty()) {
    throw tsc::Error("Dependency id must not be empty");
  }
  return dependency;
}
}

int run(int argc, char** argv)
{
  try {
    for(int index = 1; index < argc; ++index) {
      tsc::validateUtf8(argv[index]);
    }
    if(argc < 2) {
      printUsage();
      return 0;
    }
    const std::string command = argv[1];
    if(command == "help" || command == "--help" || command == "-h") {
      printUsage();
      return 0;
    }
    const Arguments arguments = parseArguments(argc, argv);
    if(command == "init") {
      const tsc::Manager manager = tsc::Manager::initialize(arguments.get("library"), arguments.get("game"));
      std::cout << "Initialized " << manager.libraryRoot().u8string() << " for " << manager.gameRoot().u8string() << "\n";
    }
    else if(command == "snapshot") {
      const tsc::Snapshot snapshot = tsc::takeSnapshot(arguments.get("source"));
      tsc::saveSnapshot(snapshot, arguments.get("output"));
      std::cout << "Files: " << snapshot.files.size() << "\n";
    }
    else if(command == "diff") {
      const tsc::Diff diff = tsc::diffSnapshots(tsc::takeSnapshot(arguments.get("before")), tsc::takeSnapshot(arguments.get("after")));
      printDiff(diff);
      std::cout << "Added/modified: " << diff.addedModified.size() << ", deleted: " << diff.deletions.size() << "\n";
    }
    else if(command == "modkit-create") {
      std::vector<tsc::Dependency> dependencies;
      const auto found = arguments.values.find("dependency");
      if(found != arguments.values.end()) {
        for(const std::string& value : found->second) {
          dependencies.push_back(parseDependency(value));
        }
      }
      tsc::Manager manager = tsc::Manager::open(arguments.get("library"));
      const tsc::Modkit modkit = manager.createModkit(arguments.get("id"), arguments.get("name", arguments.get("id")),
        arguments.get("version"), tsc::parseCategory(arguments.get("category")), arguments.get("before"), arguments.get("after"),
        dependencies, arguments.flags.count("accept") != 0, arguments.flags.count("accept-deletions") != 0);
      std::cout << "Modkit " << modkit.id << " " << modkit.version << "\nHash: " << modkit.hash
                << "\nFiles: " << modkit.files.size() << ", deletions: " << modkit.deletions.size() << "\n";
    }
    else if(command == "modkit-list") {
      tsc::Manager manager = tsc::Manager::open(arguments.get("library"));
      for(const tsc::Modkit& modkit : manager.listModkits()) {
        std::cout << modkit.id << "\t" << modkit.version << "\t" << tsc::categoryName(modkit.category) << "\t" << modkit.hash << "\n";
      }
    }
    else if(command == "profile-create") {
      tsc::Manager manager = tsc::Manager::open(arguments.get("library"));
      const tsc::Profile profile = manager.createProfile(arguments.get("id"), arguments.get("name", arguments.get("id")),
        tsc::parseProfileKind(arguments.get("kind")), arguments.get("route", ""));
      std::cout << "Profile " << profile.id << " (" << tsc::profileKindName(profile.kind) << ")\n";
    }
    else if(command == "profile-add") {
      tsc::Manager manager = tsc::Manager::open(arguments.get("library"));
      const tsc::Profile profile = manager.addModkit(arguments.get("profile"), arguments.get("modkit"), arguments.get("version"));
      std::cout << "Modkits in " << profile.id << ": " << profile.modkits.size() << "\n";
    }
    else if(command == "profile-override") {
      tsc::Manager manager = tsc::Manager::open(arguments.get("library"));
      const tsc::Profile profile = manager.setOverride(arguments.get("profile"), arguments.get("path"), arguments.get("modkit"));
      std::cout << "Overrides in " << profile.id << ": " << profile.overrides.size() << "\n";
    }
    else if(command == "profile-show") {
      tsc::Manager manager = tsc::Manager::open(arguments.get("library"));
      const tsc::Profile profile = manager.loadProfile(arguments.get("profile"));
      std::cout << "Profile: " << profile.id << "\nName: " << profile.name << "\nKind: " << tsc::profileKindName(profile.kind) << "\n";
      if(!profile.routeProfileId.empty()) std::cout << "Route: " << profile.routeProfileId << "\n";
      for(const tsc::ModkitRef& ref : profile.modkits) {
        std::cout << "Modkit: " << ref.id << " " << ref.version << " " << ref.hash << "\n";
      }
      for(const tsc::FileOverride& fileOverride : profile.overrides) {
        std::cout << "Override: " << fileOverride.path << " -> " << fileOverride.modkitId << "\n";
      }
    }
    else if(command == "activate") {
      tsc::Manager manager = tsc::Manager::open(arguments.get("library"));
      auto lastProgress = std::chrono::steady_clock::now();
      const tsc::ActivationReport report = manager.activate(arguments.get("profile"), [&](const tsc::ActivationProgress& progress) {
        const auto now = std::chrono::steady_clock::now();
        if(progress.completed == 1 || progress.completed == progress.total || progress.completed % 100 == 0 ||
          now - lastProgress >= std::chrono::seconds(1)) {
          std::cout << "Progress: " << progress.completed << "/" << progress.total << " ("
                    << (progress.completed * 100 / progress.total) << "%) " << progress.path << "\n";
          lastProgress = now;
        }
      });
      std::cout << "Copied: " << report.copied << ", removed: " << report.removed
                << ", restored: " << report.restored << ", unchanged: " << report.unchanged << "\n";
    }
    else if(command == "status") {
      tsc::Manager manager = tsc::Manager::open(arguments.get("library"));
      const tsc::State state = manager.loadState();
      std::cout << "Active profile: " << (state.activeProfileId.empty() ? "(none)" : state.activeProfileId)
                << "\nManaged paths: " << state.files.size() << "\n";
    }
    else if(command == "recover") {
      tsc::Manager manager = tsc::Manager::open(arguments.get("library"));
      manager.recover();
      std::cout << "Recovery completed\n";
    }
    else {
      throw tsc::Error("Unknown command: " + command);
    }
    return 0;
  }
  catch(const std::exception& error) {
    std::cerr << "error: " << error.what() << "\n";
    return 1;
  }
}

#ifdef _WIN32
int wmain(int argc, wchar_t** argv)
{
  SetConsoleOutputCP(CP_UTF8);
  try {
    std::vector<std::string> storage;
    storage.reserve(argc);
    for(int index = 0; index < argc; ++index) {
      storage.push_back(fs::path(argv[index]).u8string());
    }
    std::vector<char*> arguments;
    arguments.reserve(argc);
    for(std::string& value : storage) {
      arguments.push_back(value.data());
    }
    return run(argc, arguments.data());
  }
  catch(const std::exception& error) {
    std::cerr << "error: " << error.what() << "\n";
    return 1;
  }
}
#else
int main(int argc, char** argv)
{
  return run(argc, argv);
}
#endif
