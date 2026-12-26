#include "tsc/Journal.h"

#include "tsc/Hashing.h"
#include "tsc/Util.h"

#include <algorithm>
#include <charconv>
#include <limits>
#include <sstream>

namespace tsc
{
namespace
{
[[noreturn]] void corruptJournal(const fs::path& path)
{
  throw Error("Truncated or corrupt journal; manual recovery required: " + path.u8string());
}

bool readHeader(std::istream& input, const fs::path& path)
{
  std::string line;
  if(!std::getline(input, line) || input.eof()) {
    corruptJournal(path);
  }
  if(line == "OMTSCJ1 0") {
    return false;
  }
  if(line == "OMTSCJ1 1") {
    return true;
  }
  corruptJournal(path);
}

bool readRecordLine(std::istream& input, std::string& line, const fs::path& path)
{
  if(!std::getline(input, line)) {
    if(input.eof()) {
      return false;
    }
    corruptJournal(path);
  }
  if(input.eof() || line.size() > 2 * 1024 * 1024) {
    corruptJournal(path);
  }
  return true;
}

std::size_t parseNumber(const std::string& token, const fs::path& path)
{
  unsigned long long value = 0;
  const char* begin = token.data();
  const char* end = begin + token.size();
  const auto result = std::from_chars(begin, end, value);
  if(token.empty() || result.ec != std::errc() || result.ptr != end ||
    value > std::numeric_limits<std::size_t>::max()) {
    corruptJournal(path);
  }
  return static_cast<std::size_t>(value);
}

int hexValue(char value, const fs::path& path)
{
  if(value >= '0' && value <= '9') {
    return value - '0';
  }
  if(value >= 'a' && value <= 'f') {
    return value - 'a' + 10;
  }
  if(value >= 'A' && value <= 'F') {
    return value - 'A' + 10;
  }
  corruptJournal(path);
}

std::string decodeHex(const std::string& value, const fs::path& path)
{
  if(value.empty() || value.size() % 2 != 0) {
    corruptJournal(path);
  }
  std::string result;
  result.reserve(value.size() / 2);
  for(std::size_t index = 0; index < value.size(); index += 2) {
    const int high = hexValue(value[index], path);
    const int low = hexValue(value[index + 1], path);
    result.push_back(static_cast<char>((high << 4) | low));
  }
  return result;
}

std::string encodeHex(const std::string& value)
{
  static constexpr char digits[] = "0123456789ABCDEF";
  std::string result;
  result.reserve(value.size() * 2);
  for(const unsigned char character : value) {
    result.push_back(digits[character >> 4]);
    result.push_back(digits[character & 0x0f]);
  }
  return result;
}

std::string writerHash(bool exists, const std::string& hash)
{
  if(exists) {
    if(!validHash(hash)) {
      throw Error("Invalid hash in journal operation");
    }
    return hash;
  }
  if(!hash.empty()) {
    throw Error("Unexpected hash for a non-existent journal path");
  }
  return "-";
}

std::string readerHash(bool exists, const std::string& token, const fs::path& path)
{
  if(!exists) {
    if(token != "-") {
      corruptJournal(path);
    }
    return "";
  }
  if(!validHash(token)) {
    corruptJournal(path);
  }
  return token;
}
}

JournalWriter::JournalWriter(const fs::path& path, JournalOpenMode mode, bool hadState)
  : path_(path)
{
  if(mode == JournalOpenMode::Create) {
    if(!path.parent_path().empty()) {
      fs::create_directories(path.parent_path());
    }
    const fs::path temporary = temporaryPath(path);
    try {
      {
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        output << "OMTSCJ1 " << (hadState ? 1 : 0) << '\n';
        output.close();
        if(!output) {
          throw Error("Cannot write journal header: " + path.u8string());
        }
      }
      replaceFile(temporary, path);
    }
    catch(...) {
      removeIfExists(temporary);
      throw;
    }
  }
  else {
    std::ifstream input(path, std::ios::binary);
    if(!input) {
      throw Error("Cannot open journal: " + path.u8string());
    }
    readHeader(input, path);
  }
  stream_.open(path, std::ios::binary | std::ios::app);
  if(!stream_) {
    throw Error("Cannot open journal for append: " + path.u8string());
  }
}

void JournalWriter::writeOperation(std::size_t index, const JournalOperation& operation)
{
  if(operation.status != OperationStatus::Prepared) {
    throw Error("A new journal operation must be prepared");
  }
  if(operation.type < OperationType::Copy || operation.type > OperationType::Restore) {
    throw Error("Invalid journal operation type");
  }
  const std::string path = normalizePath(fs::u8path(operation.path));
  stream_ << "O " << index << ' ' << static_cast<int>(operation.type) << ' '
          << (operation.beforeExists ? 1 : 0) << ' ' << writerHash(operation.beforeExists, operation.beforeHash) << ' '
          << (operation.afterExists ? 1 : 0) << ' ' << writerHash(operation.afterExists, operation.afterHash) << ' '
          << encodeHex(path) << '\n';
}

void JournalWriter::writeStatus(std::size_t index, OperationStatus status)
{
  if(status != OperationStatus::Applied && status != OperationStatus::RolledBack) {
    throw Error("Invalid journal status append");
  }
  stream_ << "S " << index << ' ' << static_cast<int>(status) << '\n';
}

void JournalWriter::flush()
{
  stream_.flush();
  if(!stream_) {
    throw Error("Cannot append journal: " + path_.u8string());
  }
}

void JournalWriter::appendOperation(std::size_t index, const JournalOperation& operation)
{
  writeOperation(index, operation);
  flush();
}

void JournalWriter::appendOperationAndApplied(std::size_t index, const JournalOperation& operation, std::size_t appliedIndex)
{
  if(index == 0 || appliedIndex != index - 1) {
    throw Error("Journal operation and status indices are not consecutive");
  }
  writeOperation(index, operation);
  writeStatus(appliedIndex, OperationStatus::Applied);
  flush();
}

void JournalWriter::appendStatus(std::size_t index, OperationStatus status)
{
  writeStatus(index, status);
  flush();
}

Journal loadJournal(const fs::path& path)
{
  std::ifstream input(path, std::ios::binary);
  if(!input) {
    throw Error("Cannot open journal: " + path.u8string());
  }
  Journal journal;
  journal.hadState = readHeader(input, path);
  std::string line;
  while(readRecordLine(input, line, path)) {
    std::istringstream stream(line);
    std::string kind;
    stream >> kind;
    if(kind == "O") {
      std::string indexToken;
      std::string typeToken;
      std::string beforeToken;
      std::string beforeHashToken;
      std::string afterToken;
      std::string afterHashToken;
      std::string pathToken;
      std::string extra;
      if(!(stream >> indexToken >> typeToken >> beforeToken >> beforeHashToken >> afterToken >> afterHashToken >> pathToken) || (stream >> extra)) {
        corruptJournal(path);
      }
      const std::size_t index = parseNumber(indexToken, path);
      if(index != journal.operations.size()) {
        corruptJournal(path);
      }
      const std::size_t type = parseNumber(typeToken, path);
      const std::size_t before = parseNumber(beforeToken, path);
      const std::size_t after = parseNumber(afterToken, path);
      if(type > static_cast<std::size_t>(OperationType::Restore) || before > 1 || after > 1) {
        corruptJournal(path);
      }
      JournalOperation operation;
      operation.type = static_cast<OperationType>(type);
      operation.beforeExists = before != 0;
      operation.afterExists = after != 0;
      operation.beforeHash = readerHash(operation.beforeExists, beforeHashToken, path);
      operation.afterHash = readerHash(operation.afterExists, afterHashToken, path);
      try {
        operation.path = normalizePath(fs::u8path(decodeHex(pathToken, path)));
      }
      catch(const Error&) {
        corruptJournal(path);
      }
      journal.operations.push_back(operation);
    }
    else if(kind == "S") {
      std::string indexToken;
      std::string statusToken;
      std::string extra;
      if(!(stream >> indexToken >> statusToken) || (stream >> extra)) {
        corruptJournal(path);
      }
      const std::size_t index = parseNumber(indexToken, path);
      const std::size_t status = parseNumber(statusToken, path);
      if(index >= journal.operations.size() ||
        (status != static_cast<std::size_t>(OperationStatus::Applied) && status != static_cast<std::size_t>(OperationStatus::RolledBack))) {
        corruptJournal(path);
      }
      JournalOperation& operation = journal.operations[index];
      const OperationStatus newStatus = static_cast<OperationStatus>(status);
      if((newStatus == OperationStatus::Applied && operation.status != OperationStatus::Prepared) ||
        (newStatus == OperationStatus::RolledBack && operation.status == OperationStatus::RolledBack)) {
        corruptJournal(path);
      }
      operation.status = newStatus;
    }
    else {
      corruptJournal(path);
    }
  }
  return journal;
}
}
