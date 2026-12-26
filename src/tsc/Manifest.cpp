#include "tsc/Manifest.h"

#include "tsc/Hashing.h"
#include "tsc/Util.h"

#include "pugixml/pugixml.hpp"

#include <set>

namespace tsc
{
namespace
{
pugi::xml_document loadDocument(const fs::path& path)
{
  pugi::xml_document document;
  const pugi::xml_parse_result result = document.load_file(path.c_str());
  if(!result) {
    throw Error("Cannot parse XML " + path.u8string() + ": " + result.description());
  }
  return document;
}

void saveDocument(pugi::xml_document& document, const fs::path& path)
{
  if(!path.parent_path().empty()) {
    fs::create_directories(path.parent_path());
  }
  const fs::path temporary = temporaryPath(path);
  if(!document.save_file(temporary.c_str(), "  ")) {
    removeIfExists(temporary);
    throw Error("Cannot write XML: " + path.u8string());
  }
  try {
    replaceFile(temporary, path);
  }
  catch(...) {
    removeIfExists(temporary);
    throw;
  }
}

pugi::xml_node rootNode(const pugi::xml_document& document, const std::string& name)
{
  const pugi::xml_node root = document.child(name.c_str());
  if(!root || std::string(root.attribute("format").as_string()) != "1") {
    throw Error("Unsupported or missing XML root: " + name);
  }
  return root;
}

std::string requiredAttribute(const pugi::xml_node& node, const std::string& name)
{
  const pugi::xml_attribute attribute = node.attribute(name.c_str());
  if(!attribute || std::string(attribute.as_string()).empty()) {
    throw Error("Missing XML attribute " + name + " in " + node.name());
  }
  return attribute.as_string();
}

std::string normalized(const pugi::xml_node& node, const std::string& attribute)
{
  return normalizePath(fs::u8path(requiredAttribute(node, attribute)));
}

void validateModkit(const Modkit& modkit)
{
  if(modkit.id.empty() || modkit.version.empty()) {
    throw Error("Modkit id and version must not be empty");
  }
  std::set<std::string> paths;
  for(const FileEntry& file : modkit.files) {
    if(!validHash(file.hash)) {
      throw Error("Invalid file hash in modkit " + modkit.id);
    }
    if(!paths.insert(pathKey(file.path)).second) {
      throw Error("Duplicate modkit file path: " + file.path);
    }
  }
  for(const std::string& path : modkit.deletions) {
    if(!paths.insert(pathKey(path)).second) {
      throw Error("Duplicate modkit path: " + path);
    }
  }
}
}

void saveSnapshot(const Snapshot& snapshot, const fs::path& path)
{
  pugi::xml_document document;
  pugi::xml_node root = document.append_child("snapshot");
  root.append_attribute("format") = 1;
  for(const auto& item : snapshot.files) {
    pugi::xml_node node = root.append_child("file");
    node.append_attribute("path") = item.second.path.c_str();
    node.append_attribute("hash") = item.second.hash.c_str();
    node.append_attribute("size") = static_cast<unsigned long long>(item.second.size);
  }
  saveDocument(document, path);
}

Snapshot loadSnapshot(const fs::path& path)
{
  const pugi::xml_document document = loadDocument(path);
  const pugi::xml_node root = rootNode(document, "snapshot");
  Snapshot snapshot;
  for(const pugi::xml_node node : root.children("file")) {
    FileEntry file;
    file.path = normalized(node, "path");
    file.hash = requiredAttribute(node, "hash");
    file.size = node.attribute("size").as_ullong();
    if(!validHash(file.hash) || !snapshot.files.emplace(pathKey(file.path), file).second) {
      throw Error("Invalid or duplicate file in snapshot: " + file.path);
    }
  }
  return snapshot;
}

void saveModkit(const Modkit& modkit, const fs::path& path)
{
  validateModkit(modkit);
  Modkit hashed = modkit;
  hashed.hash = computeModkitHash(hashed);
  pugi::xml_document document;
  pugi::xml_node root = document.append_child("modkit");
  root.append_attribute("format") = 1;
  root.append_attribute("id") = hashed.id.c_str();
  root.append_attribute("name") = hashed.name.c_str();
  root.append_attribute("version") = hashed.version.c_str();
  root.append_attribute("category") = categoryName(hashed.category).c_str();
  root.append_attribute("hash") = hashed.hash.c_str();
  for(const Dependency& dependency : hashed.dependencies) {
    pugi::xml_node node = root.append_child("dependency");
    node.append_attribute("id") = dependency.id.c_str();
    node.append_attribute("min") = dependency.minVersion.c_str();
    node.append_attribute("max") = dependency.maxVersion.c_str();
  }
  for(const FileEntry& file : hashed.files) {
    pugi::xml_node node = root.append_child("file");
    node.append_attribute("path") = file.path.c_str();
    node.append_attribute("hash") = file.hash.c_str();
    node.append_attribute("size") = static_cast<unsigned long long>(file.size);
  }
  for(const std::string& deletion : hashed.deletions) {
    pugi::xml_node node = root.append_child("deletion");
    node.append_attribute("path") = deletion.c_str();
  }
  saveDocument(document, path);
}

Modkit loadModkit(const fs::path& path)
{
  const pugi::xml_document document = loadDocument(path);
  const pugi::xml_node root = rootNode(document, "modkit");
  Modkit modkit;
  modkit.id = requiredAttribute(root, "id");
  modkit.name = root.attribute("name").as_string();
  modkit.version = requiredAttribute(root, "version");
  modkit.category = parseCategory(requiredAttribute(root, "category"));
  modkit.hash = requiredAttribute(root, "hash");
  for(const pugi::xml_node node : root.children("dependency")) {
    modkit.dependencies.push_back({requiredAttribute(node, "id"), node.attribute("min").as_string(), node.attribute("max").as_string()});
  }
  for(const pugi::xml_node node : root.children("file")) {
    modkit.files.push_back({normalized(node, "path"), requiredAttribute(node, "hash"), node.attribute("size").as_ullong()});
  }
  for(const pugi::xml_node node : root.children("deletion")) {
    modkit.deletions.push_back(normalized(node, "path"));
  }
  validateModkit(modkit);
  verifyModkitHash(modkit);
  return modkit;
}

void saveProfile(const Profile& profile, const fs::path& path)
{
  if(profile.id.empty()) {
    throw Error("Profile id must not be empty");
  }
  pugi::xml_document document;
  pugi::xml_node root = document.append_child("profile");
  root.append_attribute("format") = 1;
  root.append_attribute("id") = profile.id.c_str();
  root.append_attribute("name") = profile.name.c_str();
  root.append_attribute("kind") = profileKindName(profile.kind).c_str();
  if(!profile.routeProfileId.empty()) {
    root.append_attribute("route") = profile.routeProfileId.c_str();
  }
  for(const ModkitRef& ref : profile.modkits) {
    pugi::xml_node node = root.append_child("modkit");
    node.append_attribute("id") = ref.id.c_str();
    node.append_attribute("version") = ref.version.c_str();
    node.append_attribute("hash") = ref.hash.c_str();
  }
  for(const FileOverride& fileOverride : profile.overrides) {
    pugi::xml_node node = root.append_child("override");
    node.append_attribute("path") = fileOverride.path.c_str();
    node.append_attribute("modkit") = fileOverride.modkitId.c_str();
  }
  saveDocument(document, path);
}

Profile loadProfile(const fs::path& path)
{
  const pugi::xml_document document = loadDocument(path);
  const pugi::xml_node root = rootNode(document, "profile");
  Profile profile;
  profile.id = requiredAttribute(root, "id");
  profile.name = root.attribute("name").as_string();
  profile.kind = parseProfileKind(requiredAttribute(root, "kind"));
  profile.routeProfileId = root.attribute("route").as_string();
  for(const pugi::xml_node node : root.children("modkit")) {
    profile.modkits.push_back({requiredAttribute(node, "id"), requiredAttribute(node, "version"), requiredAttribute(node, "hash")});
  }
  for(const pugi::xml_node node : root.children("override")) {
    profile.overrides.push_back({normalized(node, "path"), requiredAttribute(node, "modkit")});
  }
  return profile;
}

void saveState(const State& state, const fs::path& path)
{
  pugi::xml_document document;
  pugi::xml_node root = document.append_child("state");
  root.append_attribute("format") = 1;
  root.append_attribute("profile") = state.activeProfileId.c_str();
  for(const auto& item : state.files) {
    pugi::xml_node node = root.append_child("file");
    node.append_attribute("path") = item.second.path.c_str();
    node.append_attribute("hash") = item.second.hash.c_str();
    node.append_attribute("source") = item.second.sourceModkit.c_str();
    node.append_attribute("original") = item.second.originalHash.c_str();
    node.append_attribute("hadOriginal") = item.second.hadOriginal;
  }
  saveDocument(document, path);
}

State loadState(const fs::path& path)
{
  if(!fs::exists(path)) {
    return {};
  }
  const pugi::xml_document document = loadDocument(path);
  const pugi::xml_node root = rootNode(document, "state");
  State state;
  state.activeProfileId = root.attribute("profile").as_string();
  for(const pugi::xml_node node : root.children("file")) {
    StateFile file;
    file.path = normalized(node, "path");
    file.hash = node.attribute("hash").as_string();
    file.sourceModkit = node.attribute("source").as_string();
    file.originalHash = node.attribute("original").as_string();
    file.hadOriginal = node.attribute("hadOriginal").as_bool();
    if((!file.hash.empty() && !validHash(file.hash)) || (file.hadOriginal && !validHash(file.originalHash))) {
      throw Error("Invalid hash in state file: " + file.path);
    }
    if(!state.files.emplace(pathKey(file.path), file).second) {
      throw Error("Duplicate path in state file: " + file.path);
    }
  }
  return state;
}

void saveInstallation(const fs::path& gameRoot, const fs::path& path)
{
  pugi::xml_document document;
  pugi::xml_node root = document.append_child("installation");
  root.append_attribute("format") = 1;
  const std::string gameRootUtf8 = gameRoot.u8string();
  root.append_attribute("gameRoot") = gameRootUtf8.c_str();
  saveDocument(document, path);
}

fs::path loadInstallation(const fs::path& path)
{
  const pugi::xml_document document = loadDocument(path);
  const pugi::xml_node root = rootNode(document, "installation");
  return fs::u8path(requiredAttribute(root, "gameRoot"));
}

void saveLegacyJournal(const Journal& journal, const fs::path& path)
{
  pugi::xml_document document;
  pugi::xml_node root = document.append_child("journal");
  root.append_attribute("format") = 1;
  root.append_attribute("hadState") = journal.hadState;
  for(const JournalOperation& operation : journal.operations) {
    pugi::xml_node node = root.append_child("operation");
    node.append_attribute("path") = operation.path.c_str();
    node.append_attribute("type") = static_cast<int>(operation.type);
    node.append_attribute("beforeExists") = operation.beforeExists;
    node.append_attribute("beforeHash") = operation.beforeHash.c_str();
    node.append_attribute("afterExists") = operation.afterExists;
    node.append_attribute("afterHash") = operation.afterHash.c_str();
    node.append_attribute("status") = static_cast<int>(operation.status);
  }
  saveDocument(document, path);
}

Journal loadLegacyJournal(const fs::path& path)
{
  const pugi::xml_document document = loadDocument(path);
  const pugi::xml_node root = rootNode(document, "journal");
  Journal journal;
  journal.hadState = root.attribute("hadState").as_bool();
  for(const pugi::xml_node node : root.children("operation")) {
    JournalOperation operation;
    operation.path = normalized(node, "path");
    const int type = node.attribute("type").as_int(-1);
    if(type < static_cast<int>(OperationType::Copy) || type > static_cast<int>(OperationType::Restore)) {
      throw Error("Invalid journal operation type");
    }
    operation.type = static_cast<OperationType>(type);
    operation.beforeExists = node.attribute("beforeExists").as_bool();
    operation.beforeHash = node.attribute("beforeHash").as_string();
    operation.afterExists = node.attribute("afterExists").as_bool();
    operation.afterHash = node.attribute("afterHash").as_string();
    const int status = node.attribute("status").as_int(-1);
    if(status < static_cast<int>(OperationStatus::Prepared) || status > static_cast<int>(OperationStatus::RolledBack)) {
      throw Error("Invalid journal operation status");
    }
    operation.status = static_cast<OperationStatus>(status);
    if((operation.beforeExists && !validHash(operation.beforeHash)) || (operation.afterExists && !validHash(operation.afterHash))) {
      throw Error("Invalid hash in journal for: " + operation.path);
    }
    journal.operations.push_back(operation);
  }
  return journal;
}
}
