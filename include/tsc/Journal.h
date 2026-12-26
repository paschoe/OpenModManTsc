#ifndef OM_TSC_JOURNAL_H
#define OM_TSC_JOURNAL_H

#include "tsc/Model.h"

#include <fstream>

namespace tsc
{
enum class JournalOpenMode
{
  Create,
  Append
};

class JournalWriter
{
public:
  JournalWriter(const fs::path& path, JournalOpenMode mode, bool hadState = false);
  JournalWriter(const JournalWriter&) = delete;
  JournalWriter& operator=(const JournalWriter&) = delete;

  void appendOperation(std::size_t index, const JournalOperation& operation);
  void appendOperationAndApplied(std::size_t index, const JournalOperation& operation, std::size_t appliedIndex);
  void appendStatus(std::size_t index, OperationStatus status);

private:
  void writeOperation(std::size_t index, const JournalOperation& operation);
  void writeStatus(std::size_t index, OperationStatus status);
  void flush();

  fs::path path_;
  std::ofstream stream_;
};

Journal loadJournal(const fs::path& path);
}

#endif
