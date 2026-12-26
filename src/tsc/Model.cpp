#include "tsc/Model.h"

#include "tsc/UnicodeCaseFold.h"

#include <algorithm>
#include <cctype>
#include <sstream>

namespace tsc
{
namespace
{
std::string lowerAscii(std::string value)
{
  std::transform(value.begin(), value.end(), value.begin(), [](unsigned char character) {
    if(character >= 'A' && character <= 'Z') {
      return static_cast<char>(character + ('a' - 'A'));
    }
    return static_cast<char>(character);
  });
  return value;
}

std::vector<char32_t> decodeUtf8(const std::string& value)
{
  std::vector<char32_t> result;
  for(std::size_t index = 0; index < value.size();) {
    const unsigned char first = static_cast<unsigned char>(value[index]);
    char32_t codepoint = 0;
    std::size_t length = 0;
    if(first <= 0x7f) {
      codepoint = first;
      length = 1;
    }
    else if(first >= 0xc2 && first <= 0xdf) {
      codepoint = first & 0x1f;
      length = 2;
    }
    else if(first >= 0xe0 && first <= 0xef) {
      codepoint = first & 0x0f;
      length = 3;
    }
    else if(first >= 0xf0 && first <= 0xf4) {
      codepoint = first & 0x07;
      length = 4;
    }
    else {
      throw Error("Invalid UTF-8 encoding");
    }
    if(index + length > value.size()) {
      throw Error("Invalid UTF-8 encoding");
    }
    for(std::size_t offset = 1; offset < length; ++offset) {
      const unsigned char next = static_cast<unsigned char>(value[index + offset]);
      if((next & 0xc0) != 0x80) {
        throw Error("Invalid UTF-8 encoding");
      }
      codepoint = (codepoint << 6) | (next & 0x3f);
    }
    if((length == 2 && codepoint < 0x80) || (length == 3 && codepoint < 0x800) ||
      (length == 4 && codepoint < 0x10000) || (codepoint >= 0xd800 && codepoint <= 0xdfff) ||
      codepoint > 0x10ffff) {
      throw Error("Invalid UTF-8 encoding");
    }
    result.push_back(codepoint);
    index += length;
  }
  return result;
}

void appendUtf8(std::string& target, char32_t codepoint)
{
  if(codepoint <= 0x7f) {
    target.push_back(static_cast<char>(codepoint));
  }
  else if(codepoint <= 0x7ff) {
    target.push_back(static_cast<char>(0xc0 | (codepoint >> 6)));
    target.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
  }
  else if(codepoint <= 0xffff && (codepoint < 0xd800 || codepoint > 0xdfff)) {
    target.push_back(static_cast<char>(0xe0 | (codepoint >> 12)));
    target.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
    target.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
  }
  else if(codepoint >= 0x10000 && codepoint <= 0x10ffff) {
    target.push_back(static_cast<char>(0xf0 | (codepoint >> 18)));
    target.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3f)));
    target.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
    target.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
  }
  else {
    throw Error("Invalid Unicode codepoint");
  }
}

std::string foldCase(const std::string& value)
{
  std::string result;
  result.reserve(value.size());
  for(const char32_t codepoint : decodeUtf8(value)) {
    appendUtf8(result, detail::simpleCaseFold(codepoint));
  }
  return result;
}

bool isReservedWindowsName(const std::string& component)
{
  std::string base = lowerAscii(component);
  const std::size_t dot = base.find('.');
  if(dot != std::string::npos) {
    base = base.substr(0, dot);
  }
  if(base == "con" || base == "prn" || base == "aux" || base == "nul") {
    return true;
  }
  return base.size() == 4 &&
    (base.compare(0, 3, "com") == 0 || base.compare(0, 3, "lpt") == 0) &&
    base[3] >= '1' && base[3] <= '9';
}

std::vector<std::string> versionParts(const std::string& version)
{
  std::vector<std::string> parts;
  std::stringstream stream(version);
  std::string part;
  while(std::getline(stream, part, '.')) {
    parts.push_back(part);
  }
  if(parts.empty()) {
    parts.push_back("0");
  }
  return parts;
}
}

void validateUtf8(const std::string& value)
{
  decodeUtf8(value);
}

std::string normalizePath(const fs::path& path)
{
  std::string value = path.generic_u8string();
  std::replace(value.begin(), value.end(), '\\', '/');
  if(value.empty() || value.front() == '/' || (value.size() >= 2 && std::isalpha(static_cast<unsigned char>(value[0])) && value[1] == ':')) {
    throw Error("A relative file path is required: " + value);
  }
  for(const char32_t codepoint : decodeUtf8(value)) {
    if(codepoint < 0x20 || (codepoint >= 0x7f && codepoint <= 0x9f) || codepoint == ':' ||
      codepoint == '<' || codepoint == '>' || codepoint == '"' || codepoint == '|' ||
      codepoint == '?' || codepoint == '*') {
      throw Error("Relative paths contain control or reserved characters: " + value);
    }
  }
  const fs::path unnormalized = fs::u8path(value);
  for(const auto& component : unnormalized) {
    const std::string part = component.generic_u8string();
    if(part == "..") {
      throw Error("Parent path components are not allowed: " + path.u8string());
    }
    if(part != "." && !part.empty() && (part.back() == ' ' || part.back() == '.')) {
      throw Error("Trailing spaces and dots are not allowed in path components: " + path.u8string());
    }
    if(isReservedWindowsName(part)) {
      throw Error("Reserved Windows device names are not allowed: " + path.u8string());
    }
  }
  fs::path normalized = unnormalized.lexically_normal();
  value = normalized.generic_u8string();
  if(value.empty() || value == "." || value.front() == '/') {
    throw Error("Invalid relative file path: " + path.u8string());
  }
  for(const auto& component : normalized) {
    const std::string part = component.generic_u8string();
    if(part == "..") {
      throw Error("Parent path components are not allowed: " + path.u8string());
    }
  }
  return value;
}

std::string pathKey(const std::string& normalizedPath)
{
  return foldCase(normalizePath(fs::u8path(normalizedPath)));
}

Category parseCategory(const std::string& value)
{
  const std::string normalized = lowerAscii(value);
  if(normalized == "assets" || normalized == "asset") {
    return Category::Assets;
  }
  if(normalized == "route") {
    return Category::Route;
  }
  if(normalized == "rollingstock" || normalized == "rolling-stock" || normalized == "rolling_stock") {
    return Category::RollingStock;
  }
  if(normalized == "scenario") {
    return Category::Scenario;
  }
  throw Error("Unknown modkit category: " + value);
}

ProfileKind parseProfileKind(const std::string& value)
{
  const std::string normalized = lowerAscii(value);
  if(normalized == "route") {
    return ProfileKind::Route;
  }
  if(normalized == "scenario") {
    return ProfileKind::Scenario;
  }
  throw Error("Unknown profile kind: " + value);
}

std::string categoryName(Category category)
{
  switch(category) {
    case Category::Assets: return "assets";
    case Category::Route: return "route";
    case Category::RollingStock: return "rollingstock";
    case Category::Scenario: return "scenario";
  }
  throw Error("Invalid modkit category");
}

std::string profileKindName(ProfileKind kind)
{
  switch(kind) {
    case ProfileKind::Route: return "route";
    case ProfileKind::Scenario: return "scenario";
  }
  throw Error("Invalid profile kind");
}

int compareVersions(const std::string& left, const std::string& right)
{
  const std::vector<std::string> leftParts = versionParts(left);
  const std::vector<std::string> rightParts = versionParts(right);
  const std::size_t count = std::max(leftParts.size(), rightParts.size());
  for(std::size_t index = 0; index < count; ++index) {
    const std::string leftPart = index < leftParts.size() ? leftParts[index] : "0";
    const std::string rightPart = index < rightParts.size() ? rightParts[index] : "0";
    const bool leftNumeric = !leftPart.empty() && std::all_of(leftPart.begin(), leftPart.end(), [](unsigned char value) { return std::isdigit(value); });
    const bool rightNumeric = !rightPart.empty() && std::all_of(rightPart.begin(), rightPart.end(), [](unsigned char value) { return std::isdigit(value); });
    if(leftNumeric && rightNumeric) {
      unsigned long long leftNumber = 0;
      unsigned long long rightNumber = 0;
      try {
        leftNumber = std::stoull(leftPart);
        rightNumber = std::stoull(rightPart);
      }
      catch(const std::exception&) {
        throw Error("Numeric version segment is out of range");
      }
      if(leftNumber < rightNumber) return -1;
      if(leftNumber > rightNumber) return 1;
    }
    else {
      if(leftPart < rightPart) return -1;
      if(leftPart > rightPart) return 1;
    }
  }
  return 0;
}
}
