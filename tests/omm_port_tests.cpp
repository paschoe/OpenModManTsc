#include "OmBaseApp.h"
#include "OmArchive.h"
#include "OmImage.h"
#include "OmModChan.h"
#include "OmModChanBase.h"
#include "OmModHub.h"
#include "OmModHubBase.h"
#include "OmModMan.h"
#include "OmModPack.h"
#include "OmModPset.h"
#include "OmNetPack.h"
#include "OmNetRepo.h"
#include "OmUtil/OmUtilB64.h"
#include "OmUtil/OmUtilErr.h"
#include "OmUtil/OmUtilFs.h"
#include "OmUtil/OmUtilHsh.h"
#include "OmUtil/OmUtilImg.h"
#include "OmUtil/OmUtilPkg.h"
#include "OmUtil/OmUtilStr.h"
#include "OmUtil/OmUtilZip.h"
#include "OmVersion.h"
#include "OmXmlConf.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#include <climits>
#ifndef _WIN32
#include <cerrno>
#include <sys/stat.h>
#endif

namespace
{
namespace fs = std::filesystem;

class TempDirectory
{
public:
  TempDirectory()
  {
    static unsigned counter = 0;
    const auto ticks = std::chrono::high_resolution_clock::now().time_since_epoch().count();
    path_ = fs::temp_directory_path() / ("omm-port-tests-" + std::to_string(ticks) + "-" + std::to_string(counter++));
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

void expect(bool condition, const std::string& message)
{
  if(!condition)
    throw std::runtime_error(message);
}

OmWString widePath(const fs::path& path)
{
#ifdef _WIN32
  return path.wstring();
#else
  return Om_toUTF16(path.u8string());
#endif
}

OmWString nativePath(const wchar_t* left, const wchar_t* right)
{
#ifdef _WIN32
  OmWString nativeLeft(left);
  OmWString nativeRight(right);
  for(wchar_t& value : nativeLeft) {
    if(value == L'/')
      value = L'\\';
  }
  for(wchar_t& value : nativeRight) {
    if(value == L'/')
      value = L'\\';
  }
  return Om_concatPaths(nativeLeft, nativeRight);
#else
  return Om_concatPaths(left, right);
#endif
}

std::string readFile(const fs::path& path)
{
  std::ifstream input(path, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
}

void writeFile(const fs::path& path, const std::string& content)
{
  std::ofstream output(path, std::ios::binary);
  output.write(content.data(), static_cast<std::streamsize>(content.size()));
  expect(output.good(), "OMM test fixture could not be written");
}

uint16_t readU16(const std::string& data, std::size_t offset)
{
  expect(offset + 2 <= data.size(), "OMM test fixture uint16 offset is out of bounds");
  const auto* bytes = reinterpret_cast<const unsigned char*>(data.data() + offset);
  return static_cast<uint16_t>(bytes[0] | (bytes[1] << 8));
}

uint32_t readU32(const std::string& data, std::size_t offset)
{
  expect(offset + 4 <= data.size(), "OMM test fixture uint32 offset is out of bounds");
  const auto* bytes = reinterpret_cast<const unsigned char*>(data.data() + offset);
  return static_cast<uint32_t>(bytes[0]) |
    (static_cast<uint32_t>(bytes[1]) << 8) |
    (static_cast<uint32_t>(bytes[2]) << 16) |
    (static_cast<uint32_t>(bytes[3]) << 24);
}

void writeU32(std::string& data, std::size_t offset, uint32_t value)
{
  expect(offset + 4 <= data.size(), "OMM test fixture uint32 write offset is out of bounds");
  for(unsigned index = 0; index < 4; ++index)
    data[offset + index] = static_cast<char>((value >> (index * 8)) & 0xFF);
}

void writeU16(std::string& data, std::size_t offset, uint16_t value)
{
  expect(offset + 2 <= data.size(), "OMM test fixture uint16 write offset is out of bounds");
  data[offset] = static_cast<char>(value & 0xFF);
  data[offset + 1] = static_cast<char>((value >> 8) & 0xFF);
}

std::size_t findSignature(const std::string& data, const char signature[4])
{
  const std::size_t offset = data.find(std::string(signature, 4));
  expect(offset != std::string::npos, "OMM test fixture ZIP signature is missing");
  return offset;
}

void testVersionAndPackageIdentity()
{
  const OmVersion version(L"1.2.3");
  expect(version.valid() && version.major() == 1 && version.minor() == 2 && version.revis() == 3,
    "OmVersion did not parse its public version interface");
  expect(version.asString() == L"1.2.3", "OmVersion did not preserve its version string");
  expect(version < OmVersion(L"1.10.0"), "OmVersion numeric comparison failed");
  expect(version.match(L"1.*"), "OmVersion wildcard match failed");
  expect(!version.match(L"2.*"), "OmVersion wildcard rejected the wrong major version");

  OmWString core;
  OmWString vers;
  OmWString name;
  expect(Om_parseModIdent(L"Koeblitzer_Bergland v2.1", &core, &vers, &name),
    "OMM package identity version was not detected");
  expect(core == L"Koeblitzer_Bergland" && vers == L"2.1" && name == L"Koeblitzer Bergland",
    "OMM package identity parsing changed");

  OmWString iden;
#ifdef _WIN32
  const OmWString packagePath = L"Assets\\Route_Pack v1.2.ozp";
#else
  const OmWString packagePath = L"Assets/Route_Pack v1.2.ozp";
#endif
  expect(Om_parseModFilename(packagePath, &iden, &core, &vers, &name),
    "OMM package filename version was not detected");
  expect(iden == L"Route_Pack v1.2" && core == L"Route_Pack" && vers == L"1.2",
    "OMM package filename parsing did not accept its native path separator");
}

void testStringConversionAndPaths()
{
  const std::string utf8 = std::string("K") + "\xC3\xB6" + "blitzer " + "\xF0\x9F\x9A\x82";
  const OmWString wide = Om_toUTF16(utf8);
  expect(Om_toUTF8(wide) == utf8, "OMM UTF-8/wide-string roundtrip failed");

  OmWString wideBuffer;
  expect(Om_toUTF16(&wideBuffer, utf8) == wide.size() && wideBuffer == wide,
    "OMM UTF-16 output interface disagrees with its return-value interface");
  OmCString utf8Buffer;
  expect(Om_toUTF8(&utf8Buffer, wide) == utf8.size() && utf8Buffer == utf8,
    "OMM UTF-8 output interface disagrees with its return-value interface");

#ifdef _WIN32
  const OmWString path = L"Assets\\Route\\file.bin";
  const OmWString directory = L"Assets\\Route";
  expect(Om_concatPaths(L"C:\\omm", L"Assets\\Route") == L"C:\\omm\\Assets\\Route",
    "OMM path concatenation did not use the Windows separator");
#else
  const OmWString path = L"Assets/Route/file.bin";
  const OmWString directory = L"Assets/Route";
  expect(Om_concatPaths(L"/tmp/omm", L"Assets/Route") == L"/tmp/omm/Assets/Route",
    "OMM path concatenation did not use the Linux separator");
  expect(Om_concatPaths(L"/tmp/omm", L"\\Backup") == L"/tmp/omm/Backup",
    "OMM legacy path suffix was not adapted to Linux");
#endif
  expect(Om_getFilePart(path) == L"file.bin", "OMM file-part parsing failed");
  expect(Om_getDirPart(path) == directory, "OMM directory-part parsing failed");
  expect(Om_getNamePart(path) == L"file", "OMM name-part parsing failed");

  OmWString invalid;
  invalid = L"unchanged";
  expect(Om_toUTF16(&invalid, "bad\xC3\x28") == 0 && invalid.empty(),
    "OMM UTF-8 decoder accepted an invalid sequence or retained stale output");
#if WCHAR_MAX <= 0xFFFF
  expect(Om_toUTF8(OmWString(1, static_cast<wchar_t>(0xD800))).empty(),
    "OMM UTF-8 encoder accepted an unpaired surrogate");
#endif
}

void testFilesystemInterface()
{
  TempDirectory temp;
  const OmWString root = widePath(temp.path());
  const OmWString nested = nativePath(root.c_str(), L"Assets/Route");
  expect(Om_dirCreateRecursive(nested) == 0 && Om_isDir(nested), "OMM recursive directory creation failed");

  const OmWString source = Om_concatPaths(nested, L"route.bin");
  const OmWString target = Om_concatPaths(root, L"copy.bin");
  {
    std::ofstream output(fs::path(temp.path("Assets/Route/route.bin")), std::ios::binary);
    output << "route";
  }
  expect(Om_isFile(source) && Om_pathExists(source), "OMM file detection failed");
  expect(Om_itemSize(source) == 5, "OMM file size failed");
  expect(Om_fileCopy(source, target, true) == 0 && Om_isFile(target), "OMM file copy failed");
  expect(Om_loadPlainText(target) == "route", "OMM plain-text loading failed");

  OmWStringArray files;
  Om_lsFileRecursive(&files, root, false, true);
  expect(files.size() == 2, "OMM recursive file listing failed");
  expect(Om_fileMove(target, Om_concatPaths(root, L"moved.bin")) == 0, "OMM file move failed");
  expect(Om_fileDelete(Om_concatPaths(root, L"moved.bin")) == 0, "OMM file deletion failed");
  expect(Om_dirDeleteRecursive(nativePath(root.c_str(), L"Assets")) == 0, "OMM recursive directory deletion failed");
  expect(!Om_pathExists(nativePath(root.c_str(), L"Assets")), "OMM recursive deletion left the directory behind");
#ifndef _WIN32
  const OmWString unsupported = Om_concatPaths(root, L"unsupported.bin");
  expect(Om_moveToTrash(unsupported) != 0 && Om_pathExists(unsupported) == false,
    "OMM trash fallback did not fail explicitly");
  expect(Om_checkAccess(root, OM_ACCESS_DIR_READ), "OMM POSIX access check denied read on a readable directory");
  expect(Om_checkAccess(root, OM_ACCESS_DIR_READ | OM_ACCESS_DIR_WRITE),
    "OMM POSIX access check denied read/write on a writable directory");
  expect(!Om_checkAccess(Om_concatPaths(root, L"nonexistent"), OM_ACCESS_DIR_READ),
    "OMM POSIX access check granted access to a nonexistent path");
  expect(Om_getErrorStr(0) == L"Success", "OMM success error formatting failed");
  expect(!Om_getErrorStr(ENOENT).empty() && Om_getErrorStr(ENOENT) != L"Success",
    "OMM POSIX error formatting failed");
#endif
}

void testArchiveRoundtrip()
{
  TempDirectory temp;
  const OmWString root = widePath(temp.path());
  const OmWString archivePath = Om_concatPaths(root, Om_toUTF16(std::string("route-\xC3\xA4.ozp")));
  const OmCString payload("route payload\n");
#ifdef _WIN32
  const OmWString entryPath = Om_toUTF16(std::string("Assets\\Rout\xC3\xA4\\route.bin"));
#else
  const OmWString entryPath = Om_toUTF16(std::string("Assets/Rout\xC3\xA4/route.bin"));
#endif
  OmCString zipEntry;
  Om_toZipCDR(&zipEntry, entryPath);
  expect(zipEntry == std::string("Assets/Rout\xC3\xA4/route.bin"),
    "OMM ZIP entry conversion did not produce a slash-separated UTF-8 path");
  OmWString decodedEntry;
  Om_fromZipCDR(&decodedEntry, zipEntry.c_str());
  expect(decodedEntry == entryPath, "OMM ZIP entry conversion did not restore the native path");

  OmArchive writer;
  expect(writer.entryLocate(entryPath) == -1,
    "OMM archive entry lookup succeeded before an archive was opened");
  expect(writer.write(archivePath, OM_METHOD_STORE, OM_LEVEL_NONE), "OMM archive creation failed");
  expect(writer.entryAdd(payload.data(), payload.size(), entryPath), "OMM archive memory entry creation failed");
  expect(writer.close(), "OMM archive finalization failed");

  OmArchive reader;
  expect(reader.read(archivePath), "OMM archive reading failed");
  expect(reader.entryCount() == 1, "OMM archive entry count changed");
  expect(Om_namesMatches(reader.entryPath(0), entryPath), "OMM archive UTF-8 entry path changed");
  expect(reader.entrySize(0) == payload.size(), "OMM archive entry size changed");
  expect(!reader.entryIsDir(0), "OMM archive file entry was reported as a directory");
  expect(reader.entryMethod(0) == OM_METHOD_STORE, "OMM archive compression method changed");
  expect(reader.entryLocate(entryPath) == 0, "OMM archive entry lookup failed");

  std::vector<uint8_t> extracted(payload.size());
  expect(reader.entrySave(0, extracted.data(), extracted.size()), "OMM archive memory extraction failed");
  expect(std::string(extracted.begin(), extracted.end()) == payload, "OMM archive memory content changed");
  std::vector<uint8_t> shortBuffer(payload.size() - 1, 0xA5);
  expect(!reader.entrySave(0, shortBuffer.data(), shortBuffer.size()),
    "OMM archive memory extraction accepted an undersized buffer");
  expect(std::all_of(shortBuffer.begin(), shortBuffer.end(), [](uint8_t value) { return value == 0xA5; }),
    "OMM archive memory extraction wrote to an undersized buffer");

  const OmWString destination = nativePath(root.c_str(), L"extracted/route.bin");
  expect(reader.entrySave(entryPath, destination), "OMM archive file extraction failed");
  expect(readFile(temp.path("extracted/route.bin")) == payload, "OMM archive file content changed");
#ifndef _WIN32
  struct stat attributes = {};
  expect(stat(temp.path("extracted/route.bin").c_str(), &attributes) == 0,
    "OMM archive extracted file attributes could not be read");
  expect((attributes.st_mode & S_IRUSR) != 0, "OMM archive extracted file is not readable by its owner");
#endif

  const fs::path sourcePath = temp.path("source.bin");
  {
    std::ofstream output(sourcePath, std::ios::binary);
    output << payload;
  }
#ifndef _WIN32
  expect(chmod(sourcePath.c_str(), 0640) == 0, "OMM archive fixture permissions could not be set");
#endif
#ifdef _WIN32
  const OmWString fileEntryPath = L"Assets\\FromDisk\\route.bin";
#else
  const OmWString fileEntryPath = L"Assets/FromDisk/route.bin";
#endif
  OmArchive fileWriter;
  expect(fileWriter.write(Om_concatPaths(root, L"from-disk.ozp"), OM_METHOD_STORE, OM_LEVEL_NONE),
    "OMM file-sourced archive creation failed");
  expect(fileWriter.entryAdd(widePath(sourcePath), fileEntryPath), "OMM file-sourced archive entry creation failed");
  expect(fileWriter.close(), "OMM file-sourced archive finalization failed");

  OmArchive fileReader;
  expect(fileReader.read(Om_concatPaths(root, L"from-disk.ozp")), "OMM file-sourced archive reading failed");
  const OmWString fileDestination = nativePath(root.c_str(), L"from-disk-output/route.bin");
  expect(fileReader.entrySave(fileEntryPath, fileDestination), "OMM file-sourced archive extraction failed");
  expect(readFile(temp.path("from-disk-output/route.bin")) == payload,
    "OMM file-sourced archive content changed");
#ifndef _WIN32
  expect(stat(temp.path("from-disk-output/route.bin").c_str(), &attributes) == 0,
    "OMM file-sourced extracted attributes could not be read");
  expect((attributes.st_mode & 0777) == 0640, "OMM file-sourced archive permissions changed");
#endif
  expect(fileReader.close(), "OMM file-sourced archive reader close failed");
  expect(reader.close(), "OMM archive reader close failed");
  expect(reader.entryCount() == 0, "OMM archive close retained its entry count");
  expect(reader.entryPath(0) == nullptr, "OMM archive close retained its entry mirror");
  expect(!reader.entrySave(0, extracted.data(), extracted.size()),
    "OMM archive extraction succeeded after close");
  expect(!reader.lastErrorStr().empty(), "OMM archive error formatting failed after close");
}

void testArchiveRejectsCorruption()
{
  TempDirectory temp;
  const fs::path archivePath = temp.path("corruption.ozp");
  const OmCString payload("0123456789abcdef");
  OmArchive writer;
  expect(writer.write(widePath(archivePath), OM_METHOD_STORE, OM_LEVEL_NONE),
    "OMM corruption fixture creation failed");
  expect(writer.entryAdd(payload.data(), payload.size(), L"route.bin"),
    "OMM corruption fixture entry creation failed");
  expect(writer.close(), "OMM corruption fixture finalization failed");

  const std::string valid = readFile(archivePath);
  const std::size_t local = findSignature(valid, "PK\x03\x04");
  const std::size_t central = findSignature(valid, "PK\x01\x02");
  const std::size_t payloadOffset = local + 30 + readU16(valid, local + 26) + readU16(valid, local + 28);
  expect(payloadOffset + payload.size() <= central, "OMM corruption fixture payload overlaps its central directory");
  expect((readU16(valid, local + 6) & 0x08) != 0,
    "OMM corruption fixture does not use a data descriptor");
  expect(readU32(valid, central + 16) != 0, "OMM corruption fixture has an empty CRC");

  std::string badCrc = valid;
  writeU32(badCrc, central + 16, readU32(badCrc, central + 16) ^ 1);
  const fs::path badCrcPath = temp.path("bad-crc.ozp");
  writeFile(badCrcPath, badCrc);

  OmArchive crcReader;
  expect(crcReader.read(widePath(badCrcPath)), "OMM CRC fixture could not be read");
  std::vector<uint8_t> extracted(payload.size(), 0xA5);
  expect(!crcReader.entrySave(0, extracted.data(), extracted.size()),
    "OMM memory extraction accepted a CRC mismatch");
  expect(crcReader.lastErrorStr().find(L"CRC_ERROR") != OmWString::npos,
    "OMM memory extraction did not report its CRC mismatch");
  expect(!crcReader.entrySave(0, widePath(temp.path("bad-crc-output.bin"))),
    "OMM file extraction accepted a CRC mismatch");
  expect(crcReader.lastErrorStr().find(L"CRC_ERROR") != OmWString::npos,
    "OMM file extraction did not report its CRC mismatch");
  expect(crcReader.close(), "OMM CRC fixture reader close failed");

  std::string truncated = valid;
  truncated.erase(payloadOffset + 4, payload.size() - 4);
  const fs::path truncatedPath = temp.path("truncated.ozp");
  writeFile(truncatedPath, truncated);

  OmArchive truncatedReader;
  expect(truncatedReader.read(widePath(truncatedPath)), "OMM truncated fixture could not be read");
  std::fill(extracted.begin(), extracted.end(), 0xA5);
  expect(!truncatedReader.entrySave(0, extracted.data(), extracted.size()),
    "OMM memory extraction accepted a truncated payload");
  expect(!truncatedReader.entrySave(0, widePath(temp.path("truncated-output.bin"))),
    "OMM file extraction accepted a truncated payload");
  expect(truncatedReader.close(), "OMM truncated fixture reader close failed");

  OmArchive missingDestination;
  expect(missingDestination.read(widePath(archivePath)), "OMM destination-error fixture could not be read");
  expect(fs::create_directory(temp.path("destination-directory")),
    "OMM destination-error fixture directory creation failed");
  expect(!missingDestination.entrySave(0, widePath(temp.path("destination-directory"))),
    "OMM file extraction accepted a directory as its destination");
  expect(missingDestination.close(), "OMM destination-error fixture reader close failed");

  std::string excessiveCount = valid;
  const std::size_t end = findSignature(excessiveCount, "PK\x05\x06");
  writeU16(excessiveCount, end + 8, 2);
  writeU16(excessiveCount, end + 10, 2);
  const fs::path excessiveCountPath = temp.path("excessive-count.ozp");
  writeFile(excessiveCountPath, excessiveCount);
  OmArchive countReader;
  expect(!countReader.read(widePath(excessiveCountPath)),
    "OMM archive accepted an entry count larger than its central directory");
  expect(countReader.entryCount() == 0, "OMM failed archive retained its entry count");
  expect(countReader.close(), "OMM excessive-count fixture close failed");
}

void testArchiveCompressionAvailability()
{
  TempDirectory temp;
  const OmWString root = widePath(temp.path());
  const OmWString archivePath = Om_concatPaths(root, L"compression.ozp");
  const OmCString payload("compression payload\n");
  const OmWString entryPath = nativePath(L"Assets", L"Route/compressed.bin");

  struct MethodFixture
  {
    int32_t method;
    bool available;
  };
  const MethodFixture methods[] = {
    {OM_METHOD_DEFLATE,
#ifdef HAVE_ZLIB
     true
#else
     false
#endif
    },
    {OM_METHOD_LZMA,
#ifdef HAVE_LZMA
     true
#else
     false
#endif
    },
    {OM_METHOD_LZMA2,
#ifdef HAVE_LZMA
     true
#else
     false
#endif
    },
    {OM_METHOD_ZSTD,
#ifdef HAVE_ZSTD
     true
#else
     false
#endif
    }
  };

  for(const MethodFixture& fixture : methods) {
    OmArchive writer;
    const bool opened = writer.write(archivePath, fixture.method, OM_LEVEL_FAST);
    expect(opened == fixture.available, "OMM archive compression availability was reported incorrectly");
    if(!fixture.available) {
      expect(writer.lastErrorStr().find(L"support is disabled") != OmWString::npos,
        "OMM archive disabled compression did not explain the failure");
      continue;
    }

    expect(writer.entryAdd(payload.data(), payload.size(), entryPath),
      "OMM archive compressed entry creation failed");
    expect(writer.close(), "OMM archive compressed finalization failed");

    OmArchive reader;
    expect(reader.read(archivePath), "OMM archive compressed reading failed");
    expect(reader.entryCount() == 1 && reader.entryMethod(0) == fixture.method,
      "OMM archive compressed entry method changed");
    std::vector<uint8_t> extracted(payload.size());
    expect(reader.entrySave(0, extracted.data(), extracted.size()),
      "OMM archive compressed memory extraction failed");
    expect(std::string(extracted.begin(), extracted.end()) == payload,
      "OMM archive compressed payload changed");
    expect(reader.close(), "OMM archive compressed reader close failed");
  }

  OmArchive invalid;
  expect(!invalid.write(archivePath, 12345, OM_LEVEL_FAST), "OMM archive accepted an unknown compression method");
}

OmWString utf16FromCodepoints(std::initializer_list<uint32_t> codepoints)
{
  OmWString result;
  for(const uint32_t codepoint : codepoints) {
    if(sizeof(wchar_t) == 2 && codepoint > 0xFFFF) {
      const uint32_t supplementary = codepoint - 0x10000;
      result.push_back(static_cast<wchar_t>(0xD800 + (supplementary >> 10)));
      result.push_back(static_cast<wchar_t>(0xDC00 + (supplementary & 0x3FF)));
    } else {
      result.push_back(static_cast<wchar_t>(codepoint));
    }
  }
  return result;
}

void testCanonicalHashVectors()
{
  struct WideVector
  {
    OmWString value;
    uint64_t xxh3;
    uint64_t crc64;
  };
  const WideVector vectors[] = {
    {L"Route_Pack v1.2.ozp", UINT64_C(0x22f161b8bd2d56d2), UINT64_C(0x41bbdde707dc84bd)},
    {utf16FromCodepoints({0x004B, 0x00F6, 0x0062, 0x006C, 0x0069, 0x0074, 0x007A, 0x0065, 0x0072, 0x002D, 0x0053, 0x0074, 0x0072, 0x0061, 0x00DF, 0x0065, 0x002E, 0x006F, 0x007A, 0x0070}),
      UINT64_C(0xc29d646a79a1e3a6), UINT64_C(0xb7ca4f586cebfa19)},
    {utf16FromCodepoints({0x0052, 0x006F, 0x0075, 0x0074, 0x0065, 0x002D, 0x1F682, 0x002E, 0x006F, 0x007A, 0x0070}),
      UINT64_C(0xcc30861e231440e8), UINT64_C(0x186681a6a47194ca)}
  };
  for(const WideVector& vector : vectors) {
    uint64_t xxh3 = 0;
    uint64_t crc64 = 0;
    expect(Om_getXXHash3(&xxh3, vector.value), "OMM wide XXH3 rejected a valid UTF-16 vector");
    expect(Om_getCRC64(&crc64, vector.value), "OMM wide CRC64 rejected a valid UTF-16 vector");
    expect(xxh3 == vector.xxh3, "OMM wide XXH3 does not match its frozen UTF-16LE vector");
    expect(crc64 == vector.crc64, "OMM wide CRC64 does not match its frozen UTF-16LE vector");
  }

  expect(Om_getXXHash3(L"Route.bin") == UINT64_C(0x64ae90fa27eb89d8),
    "OMM wide XXH3 changed the original filename case");
  expect(Om_getXXHash3(L"route.bin") == UINT64_C(0x64134aa633b80d7a),
    "OMM wide XXH3 unexpectedly folded filename case");
  expect(Om_getXXHash3(L"Assets\\Route.bin") == UINT64_C(0x01f9bb8f196310e6) &&
    Om_getXXHash3(L"Assets/Route.bin") == UINT64_C(0xd88a2f8fa97d5730),
    "OMM wide XXH3 unexpectedly normalized path separators");
  expect(Om_getXXHash3(Om_getFilePart(L"Assets\\Route.bin")) == Om_getXXHash3(L"Route.bin") &&
    Om_getXXHash3(Om_getFilePart(L"Assets/Route.bin")) == Om_getXXHash3(L"Route.bin"),
    "OMM filename extraction did not recognize both path separators");
  expect(Om_getXXHash3(L"Route.bin") != Om_getXXHash3(L"route.bin") &&
    Om_getXXHash3(L"Assets\\Route.bin") != Om_getXXHash3(L"Assets/Route.bin"),
    "OMM wide XXH3 erased identity-significant case or separator differences");
  expect(!Om_getXXHash3(nullptr, L"Route.bin") && !Om_getCRC64(nullptr, L"Route.bin"),
    "OMM checked wide hashes accepted a null output");
  expect(!Om_getXXHdigest(nullptr, L"Route.bin") && !Om_getMD5digest(nullptr, L"Route.bin"),
    "OMM file digests accepted a null output");

  const char raw[] = "abc";
  expect(Om_getXXHash3(raw, 3) == UINT64_C(0x78af5f94892f3950) &&
    Om_getCRC64(raw, 3) == UINT64_C(0x4431bb39b27363a7),
    "OMM raw-byte hash vectors changed");

  OmWString invalid;
  invalid.push_back(static_cast<wchar_t>(0xD800));
  uint64_t digest = 123;
  expect(!Om_getXXHash3(&digest, invalid) && digest == 123,
    "OMM wide XXH3 accepted unpaired UTF-16 or modified its output");
  expect(!Om_getCRC64(&digest, invalid) && digest == 123,
    "OMM wide CRC64 accepted unpaired UTF-16 or modified its output");
#if WCHAR_MAX > 0xFFFF
  invalid = OmWString(1, static_cast<wchar_t>(0x110000));
  expect(!Om_getXXHash3(&digest, invalid), "OMM wide XXH3 accepted an invalid Unicode codepoint");
#endif

  TempDirectory temp;
  const OmCString payload("route payload\n");
  const fs::path filePath = temp.path("payload.bin");
  writeFile(filePath, payload);
  uint64_t fileDigest = 0;
  expect(Om_getXXHdigest(&fileDigest, widePath(filePath)) && fileDigest == UINT64_C(0x95cef8eb49f2c0a4),
    "OMM file-content XXH3 changed or failed");
  OmWString checksum;
  expect(Om_getXXHsum(&checksum, widePath(filePath)) && checksum == L"95cef8eb49f2c0a4",
    "OMM file-content XXH3 checksum changed or failed");
  expect(Om_cmpXXHsum(widePath(filePath), L"95CEF8EB49F2C0A4"),
    "OMM file-content XXH3 comparison rejected uppercase hexadecimal");
  expect(!Om_cmpXXHsum(widePath(filePath), L"95cef8eb49f2c0a4 trailing"),
    "OMM file-content XXH3 comparison accepted trailing garbage");
  expect(Om_getMD5sum(widePath(filePath)) == L"a7c3de1dbcc02a64311ab6f857fc7492",
    "OMM file-content MD5 changed or failed");
  expect(Om_cmpMD5sum(widePath(filePath), L"A7C3DE1DBCC02A64311AB6F857FC7492") &&
    !Om_cmpMD5sum(widePath(filePath), L"a7c3de1dbcc02a64311ab6f857fc749g"),
    "OMM file-content MD5 comparison did not enforce exact hexadecimal input");
  expect(!Om_getXXHdigest(&fileDigest, widePath(temp.path("missing.bin"))),
    "OMM file-content hashing accepted a missing file");
}

void testStrictPersistedNumbers()
{
  uint64_t value = 123;
  expect(Om_parseUint64(&value, L"0123456789ABCDEF", 16) && value == UINT64_C(0x0123456789abcdef),
    "OMM strict hexadecimal parsing rejected a valid value");
  expect(Om_parseUint64(&value, L"18446744073709551615", 10) && value == UINT64_MAX,
    "OMM strict decimal parsing rejected uint64 maximum");
  expect(!Om_parseUint64(nullptr, L"1", 10) && !Om_parseUint64(&value, nullptr, 10) &&
    !Om_parseHash64(nullptr, L"0123456789abcdef"),
    "OMM strict numeric parsing accepted a null argument");
  expect(Om_strToUint64(L"0123456789abcdef") == UINT64_C(0x0123456789abcdef) &&
    Om_strToUint64(L"1g") == UINT64_C(0x20) && Om_strToUint64(L"1z") == UINT64_C(0x33) &&
    Om_strToUint64(L"1!2") == 1,
    "OMM legacy hexadecimal compatibility parsing changed");
  const struct { const wchar_t* text; unsigned base; } invalid[] = {
    {L"", 16}, {L" 1", 16}, {L"1 ", 16}, {L"+1", 16}, {L"-1", 16}, {L"1x", 16},
    {L"0x10", 16}, {L"18446744073709551616", 10}, {L"fffffffffffffffff", 16},
    {L"12", 8}, {L"12", 0}
  };
  for(const auto& fixture : invalid) {
    value = 123;
    expect(!Om_parseUint64(&value, fixture.text, fixture.base) && value == 123,
      "OMM strict numeric parsing accepted malformed input or modified its output");
  }
  expect(Om_parseHash64(&value, L"0123456789ABCDEF") && value == UINT64_C(0x0123456789abcdef),
    "OMM Backup hash parsing rejected 16 hexadecimal digits");
  const wchar_t* invalidHashes[] = {L"", L"123", L"0123456789abcde", L"0123456789abcdef0", L"0123456789abcdeg", L"0123456789abcdef "};
  for(const wchar_t* text : invalidHashes) {
    value = 123;
    expect(!Om_parseHash64(&value, text) && value == 123, "OMM Backup hash parsing accepted an invalid hash");
  }
  expect(Om_parseChecksum(L"95CEF8EB49F2C0A4", 16),
    "OMM repository checksum parsing rejected a valid XXH3 checksum");
  expect(!Om_parseChecksum(L"95cef8eb49f2c0a", 16) && !Om_parseChecksum(L"95cef8eb49f2c0a4", 32) &&
    !Om_parseChecksum(L"900150983cd24fb0d6963f7d28e17f7g", 32),
    "OMM repository checksum parsing accepted the wrong digest length or digits");

  OmXmlConf xml;
  expect(xml.parse(L"<Open_Mod_Manager_Preset><setup><install ident=\"Route v1\" hash=\"18446744073709551615\" bytes=\"42\" xxhsum=\"95cef8eb49f2c0a4\"/></setup></Open_Mod_Manager_Preset>", L"Open_Mod_Manager_Preset"),
    "OMM valid numeric XML fixture did not parse");
  const OmXmlNode install = xml.child(L"setup").child(L"install");
  expect(install.attrAsUint64Checked(L"hash", &value) && value == UINT64_MAX,
    "OMM checked XML decimal parsing rejected uint64 maximum");
  expect(install.attrAsUint64Checked(L"bytes", &value) && value == 42,
    "OMM checked XML decimal parsing rejected a repository size");
  expect(install.attrAsUint64Checked(L"missing", &value) == false,
    "OMM checked XML decimal parsing accepted a missing attribute");

  const wchar_t* invalidValues[] = {L"", L" 1", L"1 ", L"+1", L"-1", L"1x", L"0x10", L"18446744073709551616", L"ffffffffffffffff"};
  for(const wchar_t* invalidValue : invalidValues) {
    OmXmlConf invalidXml;
    const OmWString document = OmWString(L"<Open_Mod_Manager_Preset><setup><install hash=\"") + invalidValue + L"\"/></setup></Open_Mod_Manager_Preset>";
    expect(invalidXml.parse(document, L"Open_Mod_Manager_Preset"), "OMM invalid numeric XML fixture was not well formed");
    value = 123;
    expect(!invalidXml.child(L"setup").child(L"install").attrAsUint64Checked(L"hash", &value) && value == 123,
      "OMM checked XML decimal parsing accepted malformed, ambiguous, or out-of-range input");
  }
  expect(!install.attrAsUint64Checked(L"hash", nullptr),
    "OMM checked XML decimal parsing accepted a null output");
}

void testPathCollisionDetection()
{
  expect(!Om_pathCollisionKey(nullptr, L"Assets/Route.bin") &&
    !Om_findPathCollision(nullptr, L"Assets/Route.bin", L"assets/route.BIN"),
    "OMM path collision helpers accepted a null output");

  OmWString firstKey;
  OmWString secondKey;
  expect(Om_pathCollisionKey(&firstKey, L"Assets\\K\u00F6blitzer\\Route.bin") &&
    Om_pathCollisionKey(&secondKey, L"assets/k\u00F6BLITZER/route.BIN") && firstKey == secondKey,
    "OMM path collision keys did not fold case and separators deterministically");
  expect(Om_pathCollisionKey(&firstKey, utf16FromCodepoints({0x0041, 0x10400, 0x002E, 0x0062, 0x0069, 0x006E})) &&
    Om_pathCollisionKey(&secondKey, utf16FromCodepoints({0x0061, 0x10428, 0x002E, 0x0042, 0x0049, 0x004E})) && firstKey == secondKey,
    "OMM path collision keys did not fold an astral Unicode pair");
  expect(Om_pathCollisionKey(&firstKey, L"Assets/Route.bin") &&
    Om_pathCollisionKey(&secondKey, L"Assets/Route.bin") && firstKey == secondKey,
    "OMM path collision keys rejected an identical path");
  expect(Om_pathCollisionKey(&firstKey, L"Assets/Route.bin") &&
    Om_pathCollisionKey(&secondKey, L"Assets/Other.bin") && firstKey != secondKey,
    "OMM path collision keys merged different paths");
  expect(Om_pathCollisionKey(&firstKey, Om_toUTF16(std::string("Stra\xC3\x9F""e.bin"))) &&
    Om_pathCollisionKey(&secondKey, L"strasse.bin") && firstKey != secondKey,
    "OMM simple case folding unexpectedly became multi-character full folding");
  expect(Om_pathCollisionKey(&firstKey, Om_toUTF16(std::string("\xC3\xA4.bin"))) &&
    Om_pathCollisionKey(&secondKey, Om_toUTF16(std::string("a\xCC\x88.bin"))) && firstKey != secondKey,
    "OMM path collision keys unexpectedly applied Unicode normalization");

  OmWString invalid = OmWString(1, static_cast<wchar_t>(0xD800));
  expect(!Om_pathCollisionKey(&firstKey, invalid) && firstKey.empty(),
    "OMM path collision keys accepted invalid UTF-16 or retained stale output");

  const OmWString collisionFirst = L"Assets/Route.bin";
  const OmWString collisionSecond = L"assets/route.BIN";
  OmPathCollision collision;
  expect(Om_findPathCollision(&collision, collisionFirst, collisionSecond),
    "OMM path collision validation missed case-variant paths");
  expect(collision.first == collisionFirst && collision.second == collisionSecond,
    "OMM path collision validation did not preserve both explicit original paths");

  TempDirectory temp;
  const fs::path firstPath = temp.path("first.bin");
  const fs::path secondPath = temp.path("second.bin");
  writeFile(firstPath, "first");
  writeFile(secondPath, "second");
  expect(!Om_findPathCollision(&collision, widePath(firstPath), widePath(secondPath)),
    "OMM path collision validation rejected distinct fixture paths");
  expect(readFile(firstPath) == "first" && readFile(secondPath) == "second",
    "OMM path collision validation modified fixture files");
  expect(!Om_findPathCollision(&collision, widePath(firstPath), widePath(firstPath)),
    "OMM path collision validation rejected an identical path");
  expect(collision.first.empty() && collision.second.empty(),
    "OMM path collision validation retained stale paths after no collision");
}

void testLegacyXmlRoundtrip()
{
  TempDirectory temp;
  const fs::path xmlPath = temp.path(std::string("hub-") + "\xC3\xA4" + ".omx");
  const OmWString path = widePath(xmlPath);

  OmXmlConf output(OM_XMAGIC_HUB);
  output.addChild(L"uuid").setContent(L"{12345678-1234-1234-1234-123456789abc}");
  output.addChild(L"title").setContent(Om_toUTF16(std::string("K") + "\xC3\xB6" + "blitzer"));
  output.addChild(L"layout").setAttr(L"channels", 42);
  expect(output.save(path), "OMM XML save failed for a UTF-8 path");

  OmXmlConf input;
  expect(input.load(path, OM_XMAGIC_HUB), "OMM XML load failed for a UTF-8 path");
  expect(input.child(L"title").content() == OmWString(Om_toUTF16(std::string("K") + "\xC3\xB6" + "blitzer")),
    "OMM XML Unicode content roundtrip failed");
  expect(input.child(L"layout").attrAsInt(L"channels") == 42, "OMM XML attribute roundtrip failed");
  expect(readFile(xmlPath).find("Open_Mod_Manager_Hub") != std::string::npos,
    "OMM XML root signature changed");

  OmXmlConf wrongRoot;
  expect(!wrongRoot.load(path, OM_XMAGIC_CHN), "OMM XML accepted the wrong root signature");
}

/// \brief Test Mod Channel fixture.
///
/// Minimal OmModChanBase implementation over temporary directories,
/// providing the channel context that OmModPack and OmModPset consume.
///
class TestModChan : public OmModChanBase
{
public:
  TestModChan(const OmWString& uuid, const OmWString& target, const OmWString& backup,
    int compMethod = -1, int compLevel = 0)
    : _uuid(uuid), _target(target), _backup(backup),
      _compMethod(compMethod), _compLevel(compLevel)
  {
  }

  const OmWString& uuid() const override { return _uuid; }
  const OmWString& targetPath() const override { return _target; }
  const OmWString& backupPath() const override { return _backup; }
  int backupCompMethod() const override { return _compMethod; }
  int backupCompLevel() const override { return _compLevel; }

  size_t modpackCount() const override { return _packs.size(); }

  OmModPack* getModpack(size_t index) const override
  {
    return (index < _packs.size()) ? _packs[index] : nullptr;
  }

  OmModPack* findModpack(uint64_t hash, bool nodir = false) const override
  {
    for(OmModPack* pack : _packs) {
      if(pack->hash() == hash && (!nodir || !pack->sourceIsDir()))
        return pack;
    }
    return nullptr;
  }

  OmModPack* findModpack(const OmWString& iden, bool nodir = false) const override
  {
    for(OmModPack* pack : _packs) {
      if(pack->iden() == iden && (!nodir || !pack->sourceIsDir()))
        return pack;
    }
    return nullptr;
  }

  void findOverlaps(const OmModPack* ModPack, OmUint64Array* overlaps) const override
  {
    overlaps->clear();
    for(OmModPack* other : _packs) {
      if(other != ModPack && other->hasBackup() && ModPack->canOverlap(other))
        overlaps->push_back(other->hash());
    }
  }

  bool backupEntryExists(const OmWString& path, int32_t attr) const override
  {
    for(OmModPack* pack : _packs) {
      if(pack->hasBackup() && pack->backupHasEntry(path, attr))
        return true;
    }
    return false;
  }

  bool isDependency(const OmModPack* ModPack, bool installed = false) const override
  {
    for(OmModPack* pack : _packs) {
      if(pack == ModPack) continue;
      if(installed && !pack->hasBackup()) continue;
      if(pack->matchDepend(ModPack))
        return true;
    }
    return false;
  }

  bool hasBrokenDepend(const OmModPack* ModPack) const override
  {
    for(size_t i = 0; i < ModPack->dependCount(); ++i) {
      if(!findModpack(ModPack->getDependIden(i)))
        return true;
    }
    return false;
  }

  void escalateLog(unsigned, const OmWString&, const OmWString&) const override {}

  void addPack(OmModPack* pack) { _packs.push_back(pack); }

private:
  OmWString _uuid;
  OmWString _target;
  OmWString _backup;
  int _compMethod;
  int _compLevel;
  std::vector<OmModPack*> _packs;
};

/// \brief Test Mod Hub fixture.
class TestModHub : public OmModHubBase
{
public:
  const OmWString& home() const override { return _home; }
  void setHome(const OmWString& home) { _home = home; }

  OmModChanBase* findChannel(const OmWString& uuid) const override
  {
    for(OmModChanBase* chan : _chans) {
      if(chan->uuid() == uuid)
        return chan;
    }
    return nullptr;
  }

  void escalateLog(unsigned, const OmWString&, const OmWString&) const override {}

  void addChannel(OmModChanBase* chan) { _chans.push_back(chan); }

private:
  OmWString _home;
  std::vector<OmModChanBase*> _chans;
};

void testPackageSourceParsing()
{
  TempDirectory temp;
  const OmWString root = widePath(temp.path());

  // Build a development (directory) mod package source
  const fs::path srcDir = temp.path("Route_Pack v1.2");
  fs::create_directories(srcDir / "Assets" / "Route");
  writeFile(srcDir / "Assets" / "Route" / "route.bin", "route payload\n");
  writeFile(srcDir / "Assets" / "Route" / "data.bin", "data payload\n");
  // Description file lives beside the package directory, not inside it
  writeFile(temp.path("Route_Pack v1.2.md"), "A test route pack.\n");

  TestModChan chan(L"{test-channel-1}", Om_concatPaths(root, L"target"), Om_concatPaths(root, L"backup"));

  OmModPack pack(&chan);
  expect(pack.parseSource(widePath(srcDir)), "OMM package directory source parsing failed");
  expect(pack.hasSource(), "OMM package has no source after parsing");
  expect(pack.sourceIsDir(), "OMM package source was not detected as a directory");
  expect(pack.iden() == L"Route_Pack v1.2", "OMM package identity changed");
  expect(pack.core() == L"Route_Pack", "OMM package core name changed");
  expect(pack.version() == OmVersion(L"1.2"), "OMM package version changed");
  expect(pack.sourceEntryCount() == 4, "OMM package source entry count changed");
  expect(pack.hash() == Om_getXXHash3(L"Route_Pack v1.2"), "OMM package hash changed");

  // Description loaded from beside the directory
  expect(pack.description().find(L"test route pack") != OmWString::npos,
    "OMM package directory description was not loaded");

  // Entries use relative paths
  bool foundRoute = false;
  for(size_t i = 0; i < pack.sourceEntryCount(); ++i) {
    const OmModEntry_t& entry = pack.getSourceEntry(i);
    if(entry.path.find(L"route.bin") != OmWString::npos && !OM_HAS_BIT(entry.attr, OM_MODENTRY_DIR))
      foundRoute = true;
  }
  expect(foundRoute, "OMM package source entries missing the route.bin file");

  // Parse a saved .ozp archive source
  const OmWString ozpPath = Om_concatPaths(root, L"Route_Pack v1.2.ozp");
  expect(pack.saveAs(ozpPath, OM_METHOD_STORE, OM_LEVEL_NONE) == OM_RESULT_OK,
    "OMM package saveAs failed");

  OmModPack pack2(&chan);
  expect(pack2.parseSource(ozpPath), "OMM package archive source parsing failed");
  expect(pack2.hasSource() && !pack2.sourceIsDir(), "OMM package archive source type changed");
  expect(pack2.iden() == L"Route_Pack v1.2", "OMM package archive identity changed");
  expect(pack2.sourceEntryCount() == pack.sourceEntryCount(),
    "OMM package archive entry count differs from directory source");
}

void writePackageArchive(const fs::path& path, const OmWString& root,
  const std::vector<std::pair<OmWString, std::string>>& entries)
{
  OmArchive writer;
  expect(writer.write(widePath(path), OM_METHOD_STORE, OM_LEVEL_NONE),
    "OMM collision archive fixture creation failed");
  for(const auto& entry : entries) {
    const OmWString entryPath = Om_concatPaths(root, entry.first);
    expect(writer.entryAdd(entry.second.data(), entry.second.size(), entryPath),
      "OMM collision archive fixture entry creation failed");
  }
  expect(writer.close(), "OMM collision archive fixture finalization failed");
}

void writeBackupDefinition(const fs::path& path, const OmWString& identity,
  const std::vector<OmWString>& entries)
{
  fs::create_directories(path / "root");
  OmXmlConf xml(OM_XMAGIC_BCK);
  xml.addChild(L"ident").setContent(identity);
  xml.addChild(L"hash").setContent(Om_uint64ToStr(Om_getXXHash3(identity)));
  xml.addChild(L"backup").setContent(L"root");
  for(const OmWString& entry : entries)
    xml.addChild(L"cpy").setContent(entry);
  expect(xml.save(widePath(path / "ModBack.xml")),
    "OMM collision Backup fixture creation failed");
}

bool directoryEmpty(const fs::path& path)
{
  return fs::is_empty(path);
}

void testPackageRejectsPayloadCollisions()
{
  TempDirectory temp;
  const OmWString root = widePath(temp.path());
  TestModChan chan(L"{test-channel-collision}", Om_concatPaths(root, L"target"), Om_concatPaths(root, L"backup"));

  // Case variants can coexist as archive entries on every host filesystem.
  const fs::path archivePath = temp.path("Collision_Pack v1.0.ozp");
  writePackageArchive(archivePath, L"Collision_Pack v1.0", {
    {L"Assets/Route/route.bin", "lower\n"},
    {L"Assets/Route/ROUTE.BIN", "upper\n"}
  });

  OmModPack pack(&chan);
  expect(!pack.parseSource(widePath(archivePath)),
    "OMM package accepted case-variant archive payload paths");
  expect(!pack.hasSource() && pack.sourceEntryCount() == 0,
    "OMM package retained a rejected colliding source");
  expect(pack.lastError().find(L"route.bin") != OmWString::npos &&
    pack.lastError().find(L"ROUTE.BIN") != OmWString::npos,
    "OMM payload collision error did not identify both original paths");

#ifndef _WIN32
  const fs::path srcDir = temp.path("Directory_Pack v1.0");
  fs::create_directories(srcDir / "Assets" / "Route");
  writeFile(srcDir / "Assets" / "Route" / "route.bin", "lower\n");
  writeFile(srcDir / "Assets" / "Route" / "ROUTE.BIN", "upper\n");
  expect(!pack.parseSource(widePath(srcDir)) && !pack.hasSource(),
    "OMM package accepted case-variant directory payload paths");

  const fs::path parseEntriesDir = temp.path("Entries_Pack v1.0");
  fs::create_directories(parseEntriesDir / "Assets");
  writeFile(parseEntriesDir / "Assets" / "data.bin", "lower\n");
  writeFile(parseEntriesDir / "Assets" / "DATA.BIN", "upper\n");
  expect(!pack.parseEntries(widePath(parseEntriesDir)) && !pack.hasSource(),
    "OMM parseEntries accepted case-variant payload paths");
#endif

  // Exact paths remain valid and are not mistaken for collisions.
  const fs::path validDir = temp.path("Valid_Pack v1.0");
  fs::create_directories(validDir / "Assets");
  writeFile(validDir / "Assets" / "route.bin", "valid\n");
  OmModPack valid(&chan);
  expect(valid.parseSource(widePath(validDir)) && valid.hasSource(),
    "OMM package rejected a non-colliding payload");

#ifndef _WIN32
  const OmWString previousSourcePath = valid.sourcePath();
  const size_t previousSourceEntries = valid.sourceEntryCount();
  expect(!valid.parseEntries(widePath(parseEntriesDir)) && valid.hasSource() &&
    valid.sourcePath() == previousSourcePath &&
    valid.sourceEntryCount() == previousSourceEntries,
    "OMM rejected parseEntries replacement damaged the previous Source");
#endif

  // Persisted Backup paths receive the same validation before restore.
  const fs::path backupPath = temp.path("backup") / "Collision_Pack v1.0";
  writeBackupDefinition(backupPath, L"Collision_Pack v1.0", {
    L"Assets/Route/route.bin", L"Assets\\Route\\ROUTE.BIN"
  });
  OmModPack backup;
  expect(!backup.parseBackup(widePath(backupPath)) && !backup.hasBackup() &&
    backup.backupEntryCount() == 0,
    "OMM package accepted colliding persisted Backup paths");
  expect(backup.lastError().find(L"route.bin") != OmWString::npos &&
    backup.lastError().find(L"ROUTE.BIN") != OmWString::npos,
    "OMM Backup collision error did not identify both original paths");

  const fs::path validBackupPath = temp.path("backup") / "Valid_Pack v1.0";
  writeBackupDefinition(validBackupPath, L"Valid_Pack v1.0", {
    L"Assets/route.bin", L"Assets/route.bin"
  });
  OmModPack validBackup;
  expect(validBackup.parseBackup(widePath(validBackupPath)) && validBackup.hasBackup(),
    "OMM package rejected exact duplicate Backup paths");

  // Identity mismatch after parsing must not retain partial Source or Backup data.
  const fs::path mismatchBackupPath = temp.path("backup") / "Other_Pack v1.0";
  writeBackupDefinition(mismatchBackupPath, L"Other_Pack v1.0", {L"Assets/other.bin"});
  OmModPack mismatch;
  expect(mismatch.parseBackup(widePath(mismatchBackupPath)) && mismatch.hasBackup(),
    "OMM package rejected the identity-mismatch Backup fixture");
  expect(!mismatch.parseSource(widePath(validDir)) && !mismatch.hasSource() &&
    mismatch.sourceEntryCount() == 0 && mismatch.hasBackup(),
    "OMM package retained partial Source data after an identity mismatch");

  OmModPack reverseMismatch;
  expect(reverseMismatch.parseSource(widePath(validDir)) && reverseMismatch.hasSource(),
    "OMM package rejected the reverse identity-mismatch Source fixture");
  expect(!reverseMismatch.parseBackup(widePath(mismatchBackupPath)) && !reverseMismatch.hasBackup() &&
    reverseMismatch.backupEntryCount() == 0 && reverseMismatch.hasSource(),
    "OMM package retained partial Backup data after an identity mismatch");
}

void testPackageBackupRestoreRoundtrip()
{
  TempDirectory temp;
  const OmWString root = widePath(temp.path());

  // A reloaded directory Backup keeps an absolute payload root unchanged.
  {
    const fs::path targetDir = temp.path("absolute-root-target");
    const fs::path backupDir = temp.path("absolute-root-backup") / "Absolute_Pack v1.0";
    const fs::path payloadDir = temp.path("absolute-payload");
    fs::create_directories(targetDir / "Assets");
    fs::create_directories(backupDir);
    fs::create_directories(payloadDir / "Assets");
    writeFile(targetDir / "Assets" / "route.bin", "MODDED\n");
    writeFile(payloadDir / "Assets" / "route.bin", "ORIGINAL\n");

    OmXmlConf xml(OM_XMAGIC_BCK);
    xml.addChild(L"ident").setContent(L"Absolute_Pack v1.0");
    xml.addChild(L"hash").setContent(Om_uint64ToStr(Om_getXXHash3(L"Absolute_Pack v1.0")));
    xml.addChild(L"backup").setContent(widePath(payloadDir));
    xml.addChild(L"cpy").setContent(L"Assets/route.bin");
    expect(xml.save(widePath(backupDir / "ModBack.xml")),
      "OMM absolute Backup root fixture creation failed");

    TestModChan chan(L"{test-channel-absolute-root}", widePath(targetDir), widePath(backupDir));
    OmModPack pack(&chan);
    expect(pack.parseBackup(widePath(backupDir)), "OMM absolute Backup root parsing failed");
    expect(pack.restoreData() == OM_RESULT_OK, "OMM absolute Backup root restore failed");
    expect(readFile(targetDir / "Assets" / "route.bin") == "ORIGINAL\n",
      "OMM absolute Backup root was incorrectly made relative to its definition");
  }

  // Target installation with a pre-existing file the mod will overwrite
  const fs::path targetDir = temp.path("target");
  fs::create_directories(targetDir / "Assets" / "Route");
  writeFile(targetDir / "Assets" / "Route" / "route.bin", "ORIGINAL route content\n");
  writeFile(targetDir / "Assets" / "original_only.bin", "original only\n");

  // Mod package source: overwrites route.bin, adds new.bin
  const fs::path srcDir = temp.path("Route_Pack v1.2");
  fs::create_directories(srcDir / "Assets" / "Route");
  writeFile(srcDir / "Assets" / "Route" / "route.bin", "MODDED route content\n");
  writeFile(srcDir / "Assets" / "Route" / "new.bin", "brand new file\n");

  const OmWString backupDir = Om_concatPaths(root, L"backup");
  expect(Om_dirCreateRecursive(backupDir) == 0, "OMM test backup directory creation failed");

  // Directory-mode backup (compMethod < 0)
  {
    TestModChan chan(L"{test-channel-1}", widePath(targetDir), backupDir, -1, 0);

    OmModPack pack(&chan);
    expect(pack.parseSource(widePath(srcDir)), "OMM roundtrip package source parsing failed");
    chan.addPack(&pack);

    // Backup: captures the original route.bin, marks new.bin as to-delete
    expect(pack.makeBackup() == OM_RESULT_OK, "OMM package makeBackup failed");
    expect(pack.hasBackup(), "OMM package has no backup after makeBackup");
    expect(pack.backupEntryCount() > 0, "OMM package backup has no entries");

    // Install: applySource overwrites route.bin, adds new.bin
    expect(pack.applySource() == OM_RESULT_OK, "OMM package applySource failed");
    expect(readFile(targetDir / "Assets" / "Route" / "route.bin") == "MODDED route content\n",
      "OMM package applySource did not install the modded file");
    expect(readFile(targetDir / "Assets" / "Route" / "new.bin") == "brand new file\n",
      "OMM package applySource did not install the new file");

    // Restore: returns target to its original state
    expect(pack.restoreData() == OM_RESULT_OK, "OMM package restoreData failed");
    expect(readFile(targetDir / "Assets" / "Route" / "route.bin") == "ORIGINAL route content\n",
      "OMM package restoreData did not restore the original file");
    expect(!fs::exists(targetDir / "Assets" / "Route" / "new.bin"),
      "OMM package restoreData did not delete the added file");
    expect(readFile(targetDir / "Assets" / "original_only.bin") == "original only\n",
      "OMM package restoreData disturbed an unrelated file");
    expect(!pack.hasBackup(), "OMM package retained backup after successful restore");
  }

  // Zip-mode backup (compMethod = STORE)
  {
    // reset target
    writeFile(targetDir / "Assets" / "Route" / "route.bin", "ORIGINAL route content\n");
    fs::remove(targetDir / "Assets" / "Route" / "new.bin");

    TestModChan chan(L"{test-channel-1}", widePath(targetDir), backupDir, OM_METHOD_STORE, OM_LEVEL_NONE);

    OmModPack pack(&chan);
    expect(pack.parseSource(widePath(srcDir)), "OMM zip roundtrip package source parsing failed");
    chan.addPack(&pack);

    expect(pack.makeBackup() == OM_RESULT_OK, "OMM package zip makeBackup failed");
    expect(pack.hasBackup() && !pack.backupIsDir(), "OMM package zip backup type changed");

    expect(pack.applySource() == OM_RESULT_OK, "OMM package zip applySource failed");
    expect(readFile(targetDir / "Assets" / "Route" / "route.bin") == "MODDED route content\n",
      "OMM package zip applySource did not install the modded file");

    expect(pack.restoreData() == OM_RESULT_OK, "OMM package zip restoreData failed");
    expect(readFile(targetDir / "Assets" / "Route" / "route.bin") == "ORIGINAL route content\n",
      "OMM package zip restoreData did not restore the original file");
    expect(!fs::exists(targetDir / "Assets" / "Route" / "new.bin"),
      "OMM package zip restoreData did not delete the added file");
  }
}

void testPresetSetupLists()
{
  TempDirectory temp;
  const OmWString root = widePath(temp.path());

  TestModHub hub;
  TestModChan chan(L"{test-channel-1}", Om_concatPaths(root, L"target"), Om_concatPaths(root, L"backup"));
  hub.addChannel(&chan);

  // Two packages in the channel library
  const fs::path srcA = temp.path("Pack_A v1.0");
  const fs::path srcB = temp.path("Pack_B v2.0");
  fs::create_directories(srcA / "Assets");
  fs::create_directories(srcB / "Assets");
  writeFile(srcA / "Assets" / "a.bin", "aaa\n");
  writeFile(srcB / "Assets" / "b.bin", "bbb\n");

  OmModPack packA(&chan);
  OmModPack packB(&chan);
  expect(packA.parseSource(widePath(srcA)), "OMM preset fixture package A parsing failed");
  expect(packB.parseSource(widePath(srcB)), "OMM preset fixture package B parsing failed");
  chan.addPack(&packA);
  chan.addPack(&packB);

  // Create a preset definition file
  const fs::path psetPath = temp.path("test_preset.omx");
  {
    OmXmlConf xml(OM_XMAGIC_PST);
    xml.addChild(L"uuid").setContent(L"{test-preset-1}");
    xml.addChild(L"title").setContent(L"Test Preset");
    expect(xml.save(widePath(psetPath)), "OMM preset fixture creation failed");
  }

  OmModPset pset(&hub);
  expect(pset.open(widePath(psetPath)), "OMM preset open failed");
  expect(pset.uuid() == L"{test-preset-1}", "OMM preset uuid changed");
  expect(pset.title() == L"Test Preset", "OMM preset title changed");

  // Add setup entries
  pset.addSetupEntry(&chan, &packA);
  pset.addSetupEntry(&chan, &packB);
  expect(pset.setupCount() == 1, "OMM preset setup count changed");
  expect(pset.setupEntryCount(&chan) == 2, "OMM preset install list count changed");
  expect(pset.setupHasEntry(&chan, &packA), "OMM preset install list missing package A");
  expect(pset.setupHasEntry(&chan, &packB), "OMM preset install list missing package B");

  // Resolve entries back to packages
  expect(pset.getSetupEntry(&chan, 0) != nullptr, "OMM preset getSetupEntry returned null");
  OmPModPackArray mod_ls;
  expect(pset.getSetupEntryList(&chan, &mod_ls) == 2, "OMM preset getSetupEntryList count changed");

  // Remove an entry
  expect(pset.deleteSetupEntry(&chan, packA.iden()), "OMM preset deleteSetupEntry failed");
  expect(pset.setupEntryCount(&chan) == 1, "OMM preset install list count after delete changed");
  expect(!pset.setupHasEntry(&chan, &packA), "OMM preset install list still has package A");

  // Save and reload: entries persist
  pset.save();
  OmModPset pset2(&hub);
  expect(pset2.open(widePath(psetPath)), "OMM preset reload failed");
  expect(pset2.setupEntryCount(&chan) == 1, "OMM preset reloaded install list count changed");
  expect(pset2.setupHasEntry(&chan, &packB), "OMM preset reloaded install list missing package B");
}

void testPresetRepairDropsGhostReferences()
{
  TempDirectory temp;
  const OmWString root = widePath(temp.path());

  TestModHub hub;
  TestModChan chan(L"{test-channel-1}", Om_concatPaths(root, L"target"), Om_concatPaths(root, L"backup"));
  hub.addChannel(&chan);

  // Preset referencing a non-existent channel and a non-existent package
  const fs::path psetPath = temp.path("ghost_preset.omx");
  {
    OmXmlConf xml(OM_XMAGIC_PST);
    xml.addChild(L"uuid").setContent(L"{test-preset-1}");
    xml.addChild(L"title").setContent(L"Ghost Preset");
    OmXmlNode setupGhost = xml.addChild(L"setup");
    setupGhost.setAttr(L"uuid", L"{nonexistent-channel}");
    setupGhost.addChild(L"install").setAttr(L"ident", L"Ghost_Pack v1.0");
    OmXmlNode setupReal = xml.addChild(L"setup");
    setupReal.setAttr(L"uuid", L"{test-channel-1}");
    setupReal.addChild(L"install").setAttr(L"ident", L"Ghost_Pack v1.0");
    expect(xml.save(widePath(psetPath)), "OMM ghost preset fixture creation failed");
  }

  OmModPset pset(&hub);
  expect(pset.open(widePath(psetPath)), "OMM ghost preset open failed");

  // repair() runs on open: the ghost channel setup is dropped, and the
  // ghost package reference in the real channel setup is dropped too.
  expect(pset.setupCount() == 1, "OMM preset repair did not drop the ghost channel setup");
  expect(pset.setupEntryCount(&chan) == 0, "OMM preset repair did not drop the ghost package reference");
}

void testBackupRejectsMalformedHash()
{
  TempDirectory temp;
  const OmWString root = widePath(temp.path());

  // Build a backup directory with a malformed (non 16-hex-digit) hash
  const fs::path bckDir = temp.path("backup") / "Route_Pack v1.2";
  fs::create_directories(bckDir / "root");
  {
    OmXmlConf xml(OM_XMAGIC_BCK);
    xml.addChild(L"ident").setContent(L"Route_Pack v1.2");
    xml.addChild(L"hash").setContent(L"not-a-valid-hash");  // malformed per ADR 0004
    xml.addChild(L"backup").setContent(L"root");
    expect(xml.save(widePath(bckDir / "ModBack.xml")), "OMM malformed backup fixture creation failed");
  }

  OmModPack pack;
  expect(!pack.parseBackup(widePath(bckDir)),
    "OMM package parseBackup accepted a malformed backup hash");
  expect(!pack.hasBackup(), "OMM package retained backup after malformed hash rejection");

  // A well-formed 16-hex-digit hash is accepted
  const fs::path bckDir2 = temp.path("backup2") / "Route_Pack v1.2";
  fs::create_directories(bckDir2 / "root");
  {
    OmXmlConf xml(OM_XMAGIC_BCK);
    xml.addChild(L"ident").setContent(L"Route_Pack v1.2");
    xml.addChild(L"hash").setContent(Om_uint64ToStr(Om_getXXHash3(L"Route_Pack v1.2")));
    xml.addChild(L"backup").setContent(L"root");
    expect(xml.save(widePath(bckDir2 / "ModBack.xml")), "OMM valid backup fixture creation failed");
  }

  OmModPack pack2;
  expect(pack2.parseBackup(widePath(bckDir2)), "OMM package parseBackup rejected a valid backup hash");
  expect(pack2.hasBackup(), "OMM package has no backup after valid parse");
  expect(pack2.iden() == L"Route_Pack v1.2", "OMM package backup identity changed");
}

/// \brief Concrete OmModChan fixture.
///
/// Exercises the real OmModChan (not the TestModChan stub) against
/// temporary directories: XML open, default Library/Backup creation,
/// library scanning, synchronous install, and restore.
void openDeferredHub(OmModHub* hub, const fs::path& hubHome)
{
  const fs::path hubXmlPath = hubHome / "hub.omx";
  OmXmlConf xml(OM_XMAGIC_HUB);
  xml.addChild(L"uuid").setContent(L"{test-channel-hub}");
  xml.addChild(L"title").setContent(L"Test Channel Hub");
  expect(xml.save(widePath(hubXmlPath)), "OMM deferred Hub XML fixture creation failed");
  expect(hub->open(widePath(hubXmlPath), true), "OMM deferred Hub open failed");
}

void testConcreteChannelRoundtrip()
{
  TempDirectory temp;

  // Hub home directory (parent of the channel definition)
  const fs::path hubHome = temp.path("hub");
  fs::create_directories(hubHome);

  OmModHub hub(nullptr);
  openDeferredHub(&hub, hubHome);

  // Target installation directory with a pre-existing file
  const fs::path targetDir = temp.path("target");
  fs::create_directories(targetDir / "Assets" / "Route");
  writeFile(targetDir / "Assets" / "Route" / "route.bin", "ORIGINAL route content\n");

  // Channel definition file inside the hub home
  const fs::path chanDir = hubHome / "TestChannel";
  fs::create_directories(chanDir);
  const fs::path chanXmlPath = chanDir / "channel.omx";
  {
    OmXmlConf xml(OM_XMAGIC_CHN);
    xml.addChild(L"uuid").setContent(L"{test-channel-concrete}");
    xml.addChild(L"title").setContent(L"Test Channel");
    xml.addChild(L"install").setContent(widePath(targetDir));
    // Use directory-mode backup (level < 0) so no compression is needed
    OmXmlNode comp = xml.addChild(L"backup_comp");
    comp.setAttr(L"method", -1);
    comp.setAttr(L"level", -1);
    expect(xml.save(widePath(chanXmlPath)), "OMM channel XML fixture creation failed");
  }

  OmModChan chan(&hub);
  expect(chan.open(widePath(chanXmlPath)), "OMM concrete channel open failed");
  expect(chan.valid(), "OMM concrete channel is not valid after open");
  expect(chan.uuid() == L"{test-channel-concrete}", "OMM concrete channel UUID changed");
  expect(chan.title() == L"Test Channel", "OMM concrete channel title changed");
  expect(chan.targetPath() == widePath(targetDir), "OMM concrete channel target path changed");

  // Default Library and Backup directories should have been created
  const OmWString expectedLib = Om_concatPaths(widePath(chanDir), OM_MODCHAN_MODLIB_DIR);
  const OmWString expectedBck = Om_concatPaths(widePath(chanDir), OM_MODCHAN_BACKUP_DIR);
  expect(chan.libraryPath() == expectedLib, "OMM concrete channel default library path changed");
  expect(chan.backupPath() == expectedBck, "OMM concrete channel default backup path changed");
  expect(Om_isDir(chan.libraryPath()), "OMM concrete channel default Library directory was not created");
  expect(Om_isDir(chan.backupPath()), "OMM concrete channel default Backup directory was not created");

  // Place a directory-mode package source in the Library
  const fs::path libDir = chanDir / "Library";
  const fs::path packSrcDir = libDir / "Route_Pack v1.2";
  fs::create_directories(packSrcDir / "Assets" / "Route");
  writeFile(packSrcDir / "Assets" / "Route" / "route.bin", "MODDED route content\n");
  writeFile(packSrcDir / "Assets" / "Route" / "new.bin", "brand new file\n");

  // Enable devmode so directory sources are scanned
  chan.setLibraryDevmod(true);
  chan.reloadModLibrary();

  expect(chan.modpackCount() == 1, "OMM concrete channel library scan did not find the package");
  OmModPack* pack = chan.findModpack(L"Route_Pack v1.2");
  expect(pack != nullptr, "OMM concrete channel findModpack by identity failed");
  expect(pack->hasSource(), "OMM concrete channel package has no source after scan");
  expect(!pack->hasBackup(), "OMM concrete channel package unexpectedly has backup before install");

  // Synchronous install via execModOps
  OmPModPackArray selection;
  selection.push_back(pack);
  const OmResult installResult = chan.execModOps(selection);
  expect(installResult == OM_RESULT_OK, "OMM concrete channel execModOps install failed");

  // Verify target was modified
  expect(readFile(targetDir / "Assets" / "Route" / "route.bin") == "MODDED route content\n",
    "OMM concrete channel install did not overwrite the target file");
  expect(readFile(targetDir / "Assets" / "Route" / "new.bin") == "brand new file\n",
    "OMM concrete channel install did not create the new target file");

  // Verify backup was created
  expect(pack->hasBackup(), "OMM concrete channel package has no backup after install");
  expect(chan.hasBackupData(), "OMM concrete channel hasBackupData returned false after install");

  // Reload must retain every Backup listing category on both platforms.
  chan.reloadModLibrary();
  pack = chan.findModpack(L"Route_Pack v1.2");
  expect(pack != nullptr && pack->hasBackup() && pack->hasSource(),
    "OMM concrete channel reload did not rediscover the directory Backup and Source");
  selection.clear();
  selection.push_back(pack);

  // Synchronous restore via execModOps (same call toggles install/restore)
  const OmResult restoreResult = chan.execModOps(selection);
  expect(restoreResult == OM_RESULT_OK, "OMM concrete channel execModOps restore failed");

  // Verify target was restored
  expect(readFile(targetDir / "Assets" / "Route" / "route.bin") == "ORIGINAL route content\n",
    "OMM concrete channel restore did not recover the original file");
  expect(!fs::exists(targetDir / "Assets" / "Route" / "new.bin"),
    "OMM concrete channel restore did not remove the added file");

  chan.close();
  expect(!chan.valid(), "OMM concrete channel remained valid after close");
  expect(chan.modpackCount() == 0, "OMM concrete channel retained modpacks after close");
}

void testConcreteChannelAsyncModOps()
{
  TempDirectory temp;

  const fs::path hubHome = temp.path("hub");
  fs::create_directories(hubHome);

  OmModHub hub(nullptr);
  openDeferredHub(&hub, hubHome);

  const fs::path targetDir = temp.path("target");
  fs::create_directories(targetDir / "Assets" / "Route");
  writeFile(targetDir / "Assets" / "Route" / "route.bin", "ORIGINAL route content\n");

  const fs::path chanDir = hubHome / "TestChannel";
  fs::create_directories(chanDir);
  const fs::path chanXmlPath = chanDir / "channel.omx";
  {
    OmXmlConf xml(OM_XMAGIC_CHN);
    xml.addChild(L"uuid").setContent(L"{test-channel-async}");
    xml.addChild(L"title").setContent(L"Test Channel");
    xml.addChild(L"install").setContent(widePath(targetDir));
    OmXmlNode comp = xml.addChild(L"backup_comp");
    comp.setAttr(L"method", -1);
    comp.setAttr(L"level", -1);
    expect(xml.save(widePath(chanXmlPath)), "OMM async channel XML fixture creation failed");
  }

  OmModChan chan(&hub);
  expect(chan.open(widePath(chanXmlPath)), "OMM async channel open failed");

  // Place a directory-mode package source in the Library
  const fs::path libDir = chanDir / "Library";
  const fs::path packSrcDir = libDir / "Route_Pack v1.2";
  fs::create_directories(packSrcDir / "Assets" / "Route");
  writeFile(packSrcDir / "Assets" / "Route" / "route.bin", "MODDED route content\n");

  chan.setLibraryDevmod(true);
  chan.reloadModLibrary();

  expect(chan.modpackCount() == 1, "OMM async channel library scan did not find the package");
  OmModPack* pack = chan.findModpack(L"Route_Pack v1.2");
  expect(pack != nullptr, "OMM async channel findModpack failed");

  // Async install via queueModOps
  struct AsyncResult {
    std::mutex mutex;
    std::condition_variable cv;
    bool done = false;
    OmResult result = OM_RESULT_ERROR;
    int beginCount = 0;
    int resultCount = 0;
    bool notifyEnded = false;
  };
  AsyncResult async;

  auto beginCb = [](void* user, uint64_t) {
    auto* a = static_cast<AsyncResult*>(user);
    std::lock_guard<std::mutex> lock(a->mutex);
    a->beginCount++;
  };
  auto resultCb = [](void* user, OmResult result, uint64_t) {
    auto* a = static_cast<AsyncResult*>(user);
    {
      std::lock_guard<std::mutex> lock(a->mutex);
      a->resultCount++;
      a->result = result;
    }
  };
  auto notifyCb = [](void* user, OmNotify notify, uint64_t) {
    auto* a = static_cast<AsyncResult*>(user);
    if(notify == OM_NOTIFY_ENDED) {
      std::lock_guard<std::mutex> lock(a->mutex);
      a->notifyEnded = true;
      a->done = true;
    }
    a->cv.notify_one();
  };

  OmPModPackArray selection;
  selection.push_back(pack);
  chan.queueModOps(selection, beginCb, nullptr, resultCb, notifyCb, &async);

  // Wait for completion
  {
    std::unique_lock<std::mutex> lock(async.mutex);
    bool completed = async.cv.wait_for(lock, std::chrono::seconds(10), [&] { return async.done; });
    expect(completed, "OMM async queueModOps install did not complete within 10s");
  }

  expect(async.beginCount == 1, "OMM async queueModOps begin callback count mismatch");
  expect(async.resultCount == 1, "OMM async queueModOps result callback count mismatch");
  expect(async.result == OM_RESULT_OK, "OMM async queueModOps install returned non-OK result");
  expect(async.notifyEnded, "OMM async queueModOps did not fire OM_NOTIFY_ENDED");

  // Verify target was modified
  expect(readFile(targetDir / "Assets" / "Route" / "route.bin") == "MODDED route content\n",
    "OMM async queueModOps install did not overwrite the target file");
  expect(pack->hasBackup(), "OMM async queueModOps package has no backup after install");

  // Async restore via queueModOps
  async.done = false;
  async.notifyEnded = false;
  async.result = OM_RESULT_ERROR;
  async.beginCount = 0;
  async.resultCount = 0;

  chan.reloadModLibrary();
  pack = chan.findModpack(L"Route_Pack v1.2");
  expect(pack != nullptr && pack->hasBackup(), "OMM async channel reload lost backup");

  selection.clear();
  selection.push_back(pack);
  chan.queueModOps(selection, beginCb, nullptr, resultCb, notifyCb, &async);

  {
    std::unique_lock<std::mutex> lock(async.mutex);
    bool completed = async.cv.wait_for(lock, std::chrono::seconds(10), [&] { return async.done; });
    expect(completed, "OMM async queueModOps restore did not complete within 10s");
  }

  expect(async.result == OM_RESULT_OK, "OMM async queueModOps restore returned non-OK result");
  expect(readFile(targetDir / "Assets" / "Route" / "route.bin") == "ORIGINAL route content\n",
    "OMM async queueModOps restore did not recover the original file");

  chan.close();
}

void testConcreteChannelRejectsCollisions()
{
  TempDirectory temp;
  const fs::path hubHome = temp.path("hub");
  fs::create_directories(hubHome);
  const fs::path targetDir = temp.path("target");
  fs::create_directories(targetDir / "Assets");
  writeFile(targetDir / "Assets" / "shared.bin", "ORIGINAL\n");

  struct ChannelContext
  {
    std::unique_ptr<OmModHub> hub;
    std::unique_ptr<OmModChan> chan;
  };

  unsigned scenario = 0;
  auto openChannel = [&](const fs::path& library, const fs::path& backup) {
    const fs::path chanDir = hubHome / ("CollisionChannel" + std::to_string(scenario++));
    fs::create_directories(chanDir);
    fs::create_directories(library);
    fs::create_directories(backup);
    const fs::path chanXmlPath = chanDir / "channel.omx";
    OmXmlConf xml(OM_XMAGIC_CHN);
    xml.addChild(L"uuid").setContent(L"{test-channel-collisions}");
    xml.addChild(L"title").setContent(L"Collision Channel");
    xml.addChild(L"install").setContent(widePath(targetDir));
    xml.addChild(L"library").setContent(widePath(library));
    xml.addChild(L"backup").setContent(widePath(backup));
    OmXmlNode comp = xml.addChild(L"backup_comp");
    comp.setAttr(L"method", -1);
    comp.setAttr(L"level", -1);
    expect(xml.save(widePath(chanXmlPath)), "OMM collision channel XML fixture creation failed");

    std::unique_ptr<ChannelContext> context(new ChannelContext());
    context->hub.reset(new OmModHub(nullptr));
    openDeferredHub(context->hub.get(), hubHome);
    context->chan.reset(new OmModChan(context->hub.get()));
    expect(context->chan->open(widePath(chanXmlPath)), "OMM collision channel open failed");
    return context;
  };

  // Cross-package payload collision: reject before Backup or target mutation.
  const fs::path payloadLibrary = temp.path("payload-library");
  const fs::path payloadBackup = temp.path("payload-backup");
  fs::create_directories(payloadLibrary);
  writePackageArchive(payloadLibrary / "First_Pack v1.0.ozp", L"First_Pack v1.0", {
    {L"Assets/case.bin", "first\n"}
  });
  writePackageArchive(payloadLibrary / "Second_Pack v1.0.zip", L"Second_Pack v1.0", {
    {L"Assets/CASE.BIN", "second\n"}
  });
  std::unique_ptr<ChannelContext> payloadContext = openChannel(payloadLibrary, temp.path("payload-backup"));
  OmModChan* payloadChan = payloadContext->chan.get();
  OmModPack* first = payloadChan->findModpack(L"First_Pack v1.0");
  OmModPack* second = payloadChan->findModpack(L"Second_Pack v1.0");
  expect(first != nullptr && second != nullptr,
    "OMM Channel did not load both ZIP and OZP cross-package fixtures");
  OmPModPackArray selection = {first, second, first};
#ifdef _WIN32
  std::vector<OmResult> callbackResults;
  auto resultCb = [](void* user, OmResult result, uint64_t) {
    static_cast<std::vector<OmResult>*>(user)->push_back(result);
  };
  payloadChan->queueModOps(selection, nullptr, nullptr, resultCb, nullptr, &callbackResults);
  expect(callbackResults.size() == selection.size() &&
    std::all_of(callbackResults.begin(), callbackResults.end(),
      [](OmResult result) { return result == OM_RESULT_ERROR; }) &&
    payloadChan->modOpsQueueSize() == 0,
    "OMM Windows queueModOps did not reject a payload collision before queueing");
#endif
  expect(payloadChan->execModOps(selection) == OM_RESULT_ERROR,
    "OMM Channel executed a selection with cross-package path collisions");
  expect(!first->hasBackup() && !second->hasBackup() && directoryEmpty(payloadBackup),
    "OMM Channel created Backup data before rejecting cross-package collisions");
  expect(!fs::exists(targetDir / "Assets" / "case.bin") &&
    !fs::exists(targetDir / "Assets" / "CASE.BIN"),
    "OMM Channel created a colliding target file before rejection");
  expect(readFile(targetDir / "Assets" / "shared.bin") == "ORIGINAL\n",
    "OMM Channel disturbed an unrelated target file");
  expect(payloadChan->lastError().find(L"case.bin") != OmWString::npos &&
    payloadChan->lastError().find(L"CASE.BIN") != OmWString::npos,
    "OMM cross-package collision error did not identify both original paths");
  OmPModPackArray nullSelection = {first, nullptr, second};
  std::vector<uint64_t> callbackPackages;
  auto packageResultCb = [](void* user, OmResult result, uint64_t param) {
    expect(result == OM_RESULT_ERROR, "OMM validation callback returned the wrong result");
    static_cast<std::vector<uint64_t>*>(user)->push_back(param);
  };
  expect(payloadChan->execModOps(nullSelection, nullptr, nullptr, packageResultCb, &callbackPackages) == OM_RESULT_ERROR,
    "OMM Channel accepted a null Package selection");
  expect(callbackPackages.size() == 2 &&
    callbackPackages[0] == reinterpret_cast<uint64_t>(first) &&
    callbackPackages[1] == reinterpret_cast<uint64_t>(second),
    "OMM validation callback received a null or unexpected Package pointer");
  payloadContext.reset();

  // Filename collisions are preflighted without copying either source.
  const fs::path nameLibrary = temp.path("name-library");
  const fs::path nameIncoming = temp.path("name-incoming");
  const fs::path firstNameSource = nameIncoming / "first" / "package.ozp";
  const fs::path secondNameSource = nameIncoming / "second" / "package.ozp";
  fs::create_directories(firstNameSource.parent_path());
  fs::create_directories(secondNameSource.parent_path());
  std::unique_ptr<ChannelContext> nameContext = openChannel(nameLibrary, temp.path("name-backup"));
  OmModChan* nameChan = nameContext->chan.get();
  writePackageArchive(firstNameSource, L"Case_Pack v1.0", {
    {L"Assets/case.bin", "first\n"}
  });
  writePackageArchive(secondNameSource, L"case_pack V1.0", {
    {L"Assets/other.bin", "second\n"}
  });
  // Supply distinct original destination spellings without requiring a
  // case-sensitive host filesystem to store case-variant filenames.
  const OmWStringArray nameFiles = {
    Om_concatPaths(widePath(firstNameSource.parent_path()), L"Case_Pack v1.0.ozp"),
    Om_concatPaths(widePath(secondNameSource.parent_path()), L"case_pack V1.0.ozp")
  };
  expect(nameChan->addToLibrary(nameFiles) == OM_RESULT_ERROR && directoryEmpty(nameLibrary),
    "OMM Channel copied files before rejecting filename collisions");
  expect(nameChan->lastError().find(L"Case_Pack v1.0.ozp") != OmWString::npos &&
    nameChan->lastError().find(L"case_pack V1.0.ozp") != OmWString::npos,
    "OMM filename collision error did not identify both original names");
  nameContext.reset();

  // Import preflights every source and destination before creating output.
  // Sources whose parsed names differ only by letter case produce distinct
  // destination spellings that share one portable collision key.
  const fs::path importLibrary = temp.path("import-library");
  const fs::path importSources = temp.path("import-sources");
  OmWString firstImportPath;
  OmWString secondImportPath;
#ifdef _WIN32
  // NTFS cannot store case-variant siblings: import one physical directory
  // through two case-variant path spellings. Lookup is case-insensitive,
  // while the parsed identity keeps the spelling passed by the caller.
  const fs::path validSource = importSources / "Valid Pack v1.0";
  fs::create_directories(validSource / "Assets");
  writeFile(validSource / "Assets" / "valid.bin", "valid\n");
  firstImportPath = widePath(validSource);
  secondImportPath = widePath(importSources / "VALID PACK v1.0");
#else
  const fs::path validSource = importSources / "Valid Pack v1.0";
  const fs::path secondValidSource = importSources / "VALID PACK v1.0";
  fs::create_directories(validSource / "Assets");
  fs::create_directories(secondValidSource / "Assets");
  writeFile(validSource / "Assets" / "valid.bin", "valid\n");
  writeFile(secondValidSource / "Assets" / "other.bin", "other\n");
  firstImportPath = widePath(validSource);
  secondImportPath = widePath(secondValidSource);
#endif
  std::unique_ptr<ChannelContext> importContext = openChannel(importLibrary, temp.path("import-backup"));
  OmModChan* importChan = importContext->chan.get();

  OmModPack firstImport(importChan);
  OmModPack secondImport(importChan);
  expect(firstImport.parseSource(firstImportPath) &&
    secondImport.parseSource(secondImportPath),
    "OMM import destination fixture sources did not parse");
  expect(firstImport.name() == L"Valid Pack" && secondImport.name() == L"VALID PACK" &&
    firstImport.version() == secondImport.version(),
    "OMM import destination fixture identities changed");
  OmWString firstDestinationKey;
  OmWString secondDestinationKey;
  const OmWString firstDestination = Om_concatPaths(importChan->libraryPath(),
    Om_spacesToUnderscores(firstImport.name()) + L"_v" + firstImport.version().asString() + L".ozp");
  const OmWString secondDestination = Om_concatPaths(importChan->libraryPath(),
    Om_spacesToUnderscores(secondImport.name()) + L"_v" + secondImport.version().asString() + L".ozp");
  expect(firstDestination != secondDestination &&
    Om_pathCollisionKey(&firstDestinationKey, Om_getFilePart(firstDestination)) &&
    Om_pathCollisionKey(&secondDestinationKey, Om_getFilePart(secondDestination)) &&
    firstDestinationKey == secondDestinationKey,
    "OMM import destination fixture does not exercise a filename collision");

  const OmWStringArray importPaths = {firstImportPath, secondImportPath};
  expect(importChan->importToLibrary(importPaths) == OM_RESULT_ERROR && directoryEmpty(importLibrary),
    "OMM Channel created an import before rejecting destination-name collisions");
  // The rejection must come from the destination preflight, not from a
  // later saveAs failure: the error identifies both colliding spellings.
  expect(importChan->lastError().find(L"Valid_Pack_v1.0.ozp") != OmWString::npos &&
    importChan->lastError().find(L"VALID_PACK_v1.0.ozp") != OmWString::npos,
    "OMM import destination collision was not rejected at preflight");
  importContext.reset();

  // A colliding payload in any source also prevents the whole import batch.
  // Archive entries can hold case variants on every host filesystem, and the
  // rejection happens while parsing the source, before any saveAs attempt.
  const fs::path payloadImportLibrary = temp.path("payload-import-library");
  const fs::path payloadImportSources = temp.path("payload-import-sources");
  const fs::path payloadValidSource = payloadImportSources / "Valid_Pack v1.0";
  const fs::path collidingSource = payloadImportSources / "Collision_Pack v1.0.ozp";
  fs::create_directories(payloadValidSource / "Assets");
  writeFile(payloadValidSource / "Assets" / "valid.bin", "valid\n");
  writePackageArchive(collidingSource, L"Collision_Pack v1.0", {
    {L"Assets/case.bin", "lower\n"},
    {L"Assets/CASE.BIN", "upper\n"}
  });
  std::unique_ptr<ChannelContext> payloadImportContext = openChannel(payloadImportLibrary, temp.path("payload-import-backup"));
  OmModChan* payloadImportChan = payloadImportContext->chan.get();
  const OmWStringArray payloadImportPaths = {widePath(payloadValidSource), widePath(collidingSource)};
  expect(payloadImportChan->importToLibrary(payloadImportPaths) == OM_RESULT_ERROR && directoryEmpty(payloadImportLibrary),
    "OMM Channel created a partial import before rejecting a colliding source");
  expect(payloadImportChan->lastError().find(L"case.bin") != OmWString::npos &&
    payloadImportChan->lastError().find(L"CASE.BIN") != OmWString::npos,
    "OMM import payload collision was not rejected while parsing the source");
  payloadImportContext.reset();

  // Exact original paths in two Packages remain an intended OMM overlap.
  const fs::path overlapLibrary = temp.path("overlap-library");
  const fs::path overlapBackup = temp.path("overlap-backup");
  fs::create_directories(overlapLibrary);
  writePackageArchive(overlapLibrary / "First_Pack v1.0.ozp", L"First_Pack v1.0", {
    {L"Assets/shared.bin", "first\n"}
  });
  writePackageArchive(overlapLibrary / "Second_Pack v1.0.zip", L"Second_Pack v1.0", {
    {L"Assets/shared.bin", "second\n"}
  });
  std::unique_ptr<ChannelContext> overlapContext = openChannel(overlapLibrary, overlapBackup);
  OmModChan* overlapChan = overlapContext->chan.get();
  first = overlapChan->findModpack(L"First_Pack v1.0");
  second = overlapChan->findModpack(L"Second_Pack v1.0");
  expect(first != nullptr && second != nullptr,
    "OMM Channel did not load the exact-overlap fixture");
  selection = {first, second};
  expect(overlapChan->execModOps(selection) == OM_RESULT_OK,
    "OMM Channel rejected an exact-path overlap");
  expect(first->hasBackup() && second->hasBackup(),
    "OMM exact-path overlap did not preserve sequential Backup behavior");
  expect(readFile(targetDir / "Assets" / "shared.bin") == "second\n",
    "OMM exact-path overlap did not retain sequential install behavior");
  overlapContext.reset();
}

#ifndef _WIN32
void testConcreteChannelUnsupportedOps()
{
  TempDirectory temp;
  const OmWString root = widePath(temp.path());

  const fs::path hubHome = temp.path("hub");
  fs::create_directories(hubHome);

  TestModHub hub;
  hub.setHome(widePath(hubHome));

  const fs::path targetDir = temp.path("target");
  fs::create_directories(targetDir);

  const fs::path chanDir = hubHome / "TestChannel";
  fs::create_directories(chanDir);
  const fs::path chanXmlPath = chanDir / "channel.omx";
  {
    OmXmlConf xml(OM_XMAGIC_CHN);
    xml.addChild(L"uuid").setContent(L"{test-channel-unsupported}");
    xml.addChild(L"title").setContent(L"Test Channel");
    xml.addChild(L"install").setContent(widePath(targetDir));
    expect(xml.save(widePath(chanXmlPath)), "OMM unsupported-ops channel XML fixture creation failed");
  }

  OmModChan chan(&hub);
  expect(chan.open(widePath(chanXmlPath)), "OMM unsupported-ops channel open failed");

  // Network stubs must report empty/false, not crash
  expect(chan.netpackCount() == 0, "OMM POSIX netpackCount did not return 0");
  expect(chan.repositoryCount() == 0, "OMM POSIX repositoryCount did not return 0");
  expect(!chan.refreshNetLibrary(), "OMM POSIX refreshNetLibrary did not return false");
  expect(chan.getNetpack(0) == nullptr, "OMM POSIX getNetpack did not return nullptr");
  expect(!chan.lockedNetLibrary(), "OMM POSIX lockedNetLibrary did not return false");

  chan.close();
}
#endif // _WIN32

/// \brief Directory monitor fixture — tests the native backend on each platform.
///
/// Windows uses ReadDirectoryChangesW (src/OmDirNotify.cpp), POSIX uses
/// inotify (src/OmDirNotifyPosix.cpp). Both must deliver OM_NOTIFY_CREATED,
/// OM_NOTIFY_ALTERED, and OM_NOTIFY_DELETED with the full item path.
void testDirectoryMonitor()
{
  TempDirectory temp;
  const fs::path watchDir = temp.path("monitor-watch");
  fs::create_directories(watchDir);

  struct MonitorEvent
  {
    OmNotify notify;
    OmWString path;
  };
  std::vector<MonitorEvent> events;
  std::mutex events_mutex;

  auto notifyCb = [](void* user, OmNotify notify, uint64_t param) {
    auto* ctx = static_cast<std::pair<std::vector<MonitorEvent>*, std::mutex*>*>(user);
    std::lock_guard<std::mutex> lock(*ctx->second);
    ctx->first->push_back({notify, reinterpret_cast<const wchar_t*>(param)});
  };

  std::pair<std::vector<MonitorEvent>*, std::mutex*> cbCtx{&events, &events_mutex};

  OmDirNotify monitor;
  monitor.setCallback(notifyCb, &cbCtx);
  monitor.startMonitor(widePath(watchDir));
  expect(monitor.isMonitoring(), "OMM directory monitor did not start");

  // Helper: wait until at least one event matching the predicate arrives
  auto waitFor = [&](std::function<bool(const MonitorEvent&)> pred, int timeoutMs) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while(std::chrono::steady_clock::now() < deadline) {
      {
        std::lock_guard<std::mutex> lock(events_mutex);
        for(const MonitorEvent& ev : events) {
          if(pred(ev))
            return true;
        }
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return false;
  };

  const fs::path createdFile = watchDir / "created.ozp";
  const OmWString createdPath = widePath(createdFile);

  // --- OM_NOTIFY_CREATED ---
  writeFile(createdFile, "created payload\n");
  expect(waitFor([&](const MonitorEvent& ev) {
    return ev.notify == OM_NOTIFY_CREATED && ev.path == createdPath;
  }, 5000), "OMM directory monitor did not report file creation");

  // --- OM_NOTIFY_ALTERED ---
  {
    std::lock_guard<std::mutex> lock(events_mutex);
    events.clear();
  }
  writeFile(createdFile, "modified payload\n");
  expect(waitFor([&](const MonitorEvent& ev) {
    return ev.notify == OM_NOTIFY_ALTERED && ev.path == createdPath;
  }, 5000), "OMM directory monitor did not report file modification");

  // --- OM_NOTIFY_DELETED ---
  {
    std::lock_guard<std::mutex> lock(events_mutex);
    events.clear();
  }
  fs::remove(createdFile);
  expect(waitFor([&](const MonitorEvent& ev) {
    return ev.notify == OM_NOTIFY_DELETED && ev.path == createdPath;
  }, 5000), "OMM directory monitor did not report file deletion");

  // --- Subdirectory creation fires CREATED for the directory itself ---
  {
    std::lock_guard<std::mutex> lock(events_mutex);
    events.clear();
  }
  const fs::path subDir = watchDir / "subdir";
  fs::create_directories(subDir);
  const OmWString subDirPath = widePath(subDir);
  expect(waitFor([&](const MonitorEvent& ev) {
    return ev.notify == OM_NOTIFY_CREATED && ev.path == subDirPath;
  }, 5000), "OMM directory monitor did not report subdirectory creation");

  // --- File created inside subdirectory maps to the subdirectory (subitem) ---
  {
    std::lock_guard<std::mutex> lock(events_mutex);
    events.clear();
  }
  writeFile(subDir / "nested.bin", "nested\n");
  // Win32 __get_item_name treats subtree items as modification of the direct
  // child. POSIX backend replicates this: the notification path is the
  // subdirectory, not the nested file.
  expect(waitFor([&](const MonitorEvent& ev) {
    return ev.notify == OM_NOTIFY_ALTERED && ev.path == subDirPath;
  }, 5000), "OMM directory monitor did not map subitem event to direct child");

  // --- stopMonitor stops delivery ---
  monitor.stopMonitor();
  expect(!monitor.isMonitoring(), "OMM directory monitor still running after stop");

  {
    std::lock_guard<std::mutex> lock(events_mutex);
    events.clear();
  }
  writeFile(watchDir / "after-stop.bin", "after stop\n");
  std::this_thread::sleep_for(std::chrono::milliseconds(300));
  {
    std::lock_guard<std::mutex> lock(events_mutex);
    expect(events.empty(), "OMM directory monitor delivered events after stopMonitor");
  }
}

#ifndef _WIN32
/// \brief Concrete OmModHub fixture — POSIX only.
///
/// Exercises the real OmModHub (not a stub) against temporary directories:
/// XML open, channel discovery from subdirectories, createChannel,
/// preset creation/management, and channel selection.
void testConcreteHubRoundtrip()
{
  TempDirectory temp;
  const OmWString root = widePath(temp.path());

  // Create hub home directory with a hub definition file
  const fs::path hubHome = temp.path("hub");
  fs::create_directories(hubHome);

  const fs::path hubXmlPath = hubHome / "hub.omx";
  {
    OmXmlConf xml(OM_XMAGIC_HUB);
    xml.addChild(L"uuid").setContent(L"{test-hub-1}");
    xml.addChild(L"title").setContent(L"Test Hub");
    expect(xml.save(widePath(hubXmlPath)), "OMM hub XML fixture creation failed");
  }

  // Create a target directory for channels
  const fs::path targetDir = temp.path("target");
  fs::create_directories(targetDir);

  // Pre-create a channel subdirectory with a channel definition
  // (simulates an existing channel that the Hub should discover on load)
  const fs::path existingChanDir = hubHome / "Existing_Channel";
  fs::create_directories(existingChanDir);
  {
    OmXmlConf xml(OM_XMAGIC_CHN);
    xml.addChild(L"uuid").setContent(L"{existing-channel-1}");
    OmXmlNode titleNode = xml.addChild(L"title");
    titleNode.setContent(L"Existing Channel");
    titleNode.setAttr(L"index", 0);
    xml.addChild(L"install").setContent(widePath(targetDir));
    OmXmlNode comp = xml.addChild(L"backup_comp");
    comp.setAttr(L"method", -1);
    comp.setAttr(L"level", -1);
    expect(xml.save(widePath(existingChanDir / "channel.omx")),
      "OMM existing channel XML fixture creation failed");
  }

  // Open the Hub — should discover the existing channel
  OmModHub hub(nullptr); //< nullptr ModMan on POSIX
  expect(hub.open(widePath(hubXmlPath)), "OMM concrete hub open failed");
  expect(hub.valid(), "OMM concrete hub is not valid after open");
  expect(hub.uuid() == L"{test-hub-1}", "OMM concrete hub UUID changed");
  expect(hub.title() == L"Test Hub", "OMM concrete hub title changed");
  expect(hub.home() == widePath(hubHome), "OMM concrete hub home path changed");

  // The existing channel should have been discovered
  expect(hub.channelCount() == 1, "OMM concrete hub did not discover the existing channel");
  OmModChan* chan = hub.findChannel(L"{existing-channel-1}");
  expect(chan != nullptr, "OMM concrete hub findChannel failed for existing channel");
  expect(chan->title() == L"Existing Channel", "OMM concrete hub discovered channel title changed");

  // Create a new channel via the Hub
  expect(hub.createChannel(L"New Channel", widePath(targetDir), L"", L""),
    "OMM concrete hub createChannel failed");
  expect(hub.channelCount() == 2, "OMM concrete hub channel count did not increase after createChannel");

  // Find the new channel by title (findChannel searches by UUID)
  bool foundNew = false;
  for(size_t i = 0; i < hub.channelCount(); ++i) {
    if(hub.getChannel(i)->title() == L"New Channel") {
      foundNew = true;
      break;
    }
  }
  expect(foundNew, "OMM concrete hub did not find the newly created channel");

  // Verify the new channel's home directory and default subdirs were created
  const fs::path newChanDir = hubHome / "New_Channel";
  expect(fs::is_directory(newChanDir), "OMM concrete hub did not create the new channel home directory");
  expect(fs::is_directory(newChanDir / "Library"), "OMM concrete hub did not create the new channel Library");
  expect(fs::is_directory(newChanDir / "Backup"), "OMM concrete hub did not create the new channel Backup");
  expect(fs::is_regular_file(newChanDir / "channel.omx"), "OMM concrete hub did not create the new channel definition file");

  // Test channel selection
  expect(hub.selectChannel(0), "OMM concrete hub selectChannel(0) failed");
  expect(hub.activeChannel() != nullptr, "OMM concrete hub activeChannel returned nullptr after select");
  expect(hub.activeChannelIndex() == 0, "OMM concrete hub activeChannelIndex changed after select");

  // Test preset creation
  OmModPset* pset = hub.createPreset(L"Test Preset");
  expect(pset != nullptr, "OMM concrete hub createPreset failed");
  expect(hub.presetCount() == 1, "OMM concrete hub preset count did not increase after createPreset");
  expect(fs::is_directory(hubHome / ".Presets"), "OMM concrete hub did not create the .Presets directory");

  // Test preset deletion
  expect(hub.deletePreset(0) == OM_RESULT_OK, "OMM concrete hub deletePreset failed");
  expect(hub.presetCount() == 0, "OMM concrete hub preset count did not decrease after deletePreset");

  // Test layout options roundtrip
  hub.setLayoutChannelsShow(false);
  expect(!hub.layoutChannelsShow(), "OMM concrete hub layoutChannelsShow did not update");
  hub.setLayoutChannelsSpan(142);
  expect(hub.layoutChannelsSpan() == 142, "OMM concrete hub layoutChannelsSpan did not update");

  // Test title update
  hub.setTitle(L"Renamed Hub");
  expect(hub.title() == L"Renamed Hub", "OMM concrete hub setTitle did not update");

  // Test async preset execution (queuePresets) — now supported on POSIX
  // Create a preset, queue it, and wait for the result callback
  OmModPset* asyncPset = hub.createPreset(L"Async Test");
  expect(asyncPset != nullptr, "OMM concrete hub createPreset for async test failed");

  bool gotResult = false;
  OmResult gotResultCode = OM_RESULT_ERROR;
  std::mutex resultMutex;
  std::condition_variable resultCv;

  struct AsyncCtx {
    bool* gotResult;
    OmResult* resultCode;
    std::mutex* mutex;
    std::condition_variable* cv;
  };

  AsyncCtx asyncCtx{&gotResult, &gotResultCode, &resultMutex, &resultCv};

  auto asyncResultCb = [](void* user, OmResult result, uint64_t) {
    auto* ctx = static_cast<AsyncCtx*>(user);
    {
      std::lock_guard<std::mutex> lock(*ctx->mutex);
      *ctx->gotResult = true;
      *ctx->resultCode = result;
    }
    ctx->cv->notify_one();
  };

  hub.queuePresets(asyncPset, nullptr, nullptr, asyncResultCb, &asyncCtx);

  // Wait for the async operation to complete (with timeout)
  {
    std::unique_lock<std::mutex> lock(resultMutex);
    bool completed = resultCv.wait_for(lock, std::chrono::seconds(5), [&] { return gotResult; });
    expect(completed, "OMM concrete hub queuePresets did not complete within 5s");
    expect(gotResultCode == OM_RESULT_OK, "OMM concrete hub queuePresets returned non-OK result");
  }

  // The result callback fires from inside _psexec_run_fn before the worker
  // calls ModPset->unlock() and _psexec_end_fn. Wait for the worker to fully
  // finish (lockedPresets becomes false in _psexec_end_fn) before deleting.
  {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while(hub.lockedPresets() && std::chrono::steady_clock::now() < deadline)
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    expect(!hub.lockedPresets(), "OMM concrete hub presets still locked after queuePresets completed");
  }

  hub.deletePreset(hub.presetCount() - 1);

  hub.close();
  expect(!hub.valid(), "OMM concrete hub remained valid after close");
  expect(hub.channelCount() == 0, "OMM concrete hub retained channels after close");
}

void testConcreteModManRoundtrip()
{
  TempDirectory temp;
  const fs::path fakeHome = temp.path("home");
  fs::create_directories(fakeHome);

  // Point HOME at our temp directory so init() uses it
  const char* oldHome = getenv("HOME");
  const std::string oldHomeStr = oldHome ? oldHome : "";
  setenv("HOME", fakeHome.string().c_str(), 1);
  // Also clear XDG_CONFIG_HOME to ensure HOME is used
  const char* oldXdg = getenv("XDG_CONFIG_HOME");
  const std::string oldXdgStr = oldXdg ? oldXdg : "";
  unsetenv("XDG_CONFIG_HOME");

  OmModMan man;
  expect(man.init(""), "OMM concrete ModMan init failed");

  // Verify config.xml and log.txt were created under $HOME/.config/openmodmanager
  const fs::path configDir = fakeHome / ".config" / "openmodmanager";
  expect(fs::is_directory(configDir), "OMM concrete ModMan did not create config directory");
  expect(fs::is_regular_file(configDir / "config.xml"), "OMM concrete ModMan did not create config.xml");
  expect(fs::is_regular_file(configDir / "log.txt"), "OMM concrete ModMan did not create log.txt");

  // Restore environment
  if(!oldHomeStr.empty()) setenv("HOME", oldHomeStr.c_str(), 1);
  if(!oldXdgStr.empty()) setenv("XDG_CONFIG_HOME", oldXdgStr.c_str(), 1);

  // Test icons size roundtrip
  man.setIconsSize(48);

  // Test no-markdown option
  man.setNoMarkdown(true);
  expect(man.noMarkdown(), "OMM concrete ModMan noMarkdown did not update");
  man.setNoMarkdown(false);
  expect(!man.noMarkdown(), "OMM concrete ModMan noMarkdown did not clear");

  // Test link-confirm option
  man.setLinkConfirm(true);
  expect(man.linkConfirm(), "OMM concrete ModMan linkConfirm did not update");
  man.setLinkConfirm(false);
  expect(!man.linkConfirm(), "OMM concrete ModMan linkConfirm did not clear");

  // Test recent file list — must use real files since getRecentFileList filters non-existent paths
  const fs::path recentFile1 = temp.path("recent1.omhub");
  const fs::path recentFile2 = temp.path("recent2.omhub");
  { std::ofstream f(recentFile1); f << "test"; }
  { std::ofstream f(recentFile2); f << "test"; }

  OmWStringArray recent;
  man.getRecentFileList(recent);
  const size_t initialRecent = recent.size();

  man.addRecentFile(widePath(recentFile1));
  man.getRecentFileList(recent);
  expect(recent.size() == initialRecent + 1, "OMM concrete ModMan addRecentFile did not increase count");

  man.removeRecentFile(widePath(recentFile1));
  man.getRecentFileList(recent);
  expect(recent.size() == initialRecent, "OMM concrete ModMan removeRecentFile did not decrease count");

  man.addRecentFile(widePath(recentFile1));
  man.addRecentFile(widePath(recentFile2));
  man.clearRecentFileList();
  man.getRecentFileList(recent);
  expect(recent.size() == 0, "OMM concrete ModMan clearRecentFileList did not clear");

  // Test startup hubs list
  bool autoload = false;
  OmWStringArray startHubs;
  man.getStartHubs(&autoload, startHubs);

  man.addStartHub(L"/tmp/startup1.omhub");
  man.addStartHub(L"/tmp/startup2.omhub");
  man.getStartHubs(&autoload, startHubs);
  expect(startHubs.size() == 2, "OMM concrete ModMan addStartHub did not increase count");

  man.removeStartHub(L"/tmp/startup1.omhub");
  man.getStartHubs(&autoload, startHubs);
  expect(startHubs.size() == 1, "OMM concrete ModMan removeStartHub did not decrease count");

  // Test saveWindowRect / loadWindowRect with portable RECT
  RECT saveRect;
  saveRect.left = 10; saveRect.top = 20; saveRect.right = 1024; saveRect.bottom = 768;
  man.saveWindowRect(saveRect);

  RECT loadRect;
  loadRect.left = 0; loadRect.top = 0; loadRect.right = 0; loadRect.bottom = 0;
  man.loadWindowRect(loadRect);
  expect(loadRect.left == 10 && loadRect.top == 20 && loadRect.right == 1024 && loadRect.bottom == 768,
    "OMM concrete ModMan window rect roundtrip failed");

  // Test default location
  OmWString defLoc;
  man.loadDefaultLocation(defLoc);
  man.saveDefaultLocation(L"/tmp/default_loc");
  OmWString defLoc2;
  man.loadDefaultLocation(defLoc2);
  expect(defLoc2 == L"/tmp/default_loc", "OMM concrete ModMan default location roundtrip failed");

  // Test log capture via callback
  bool gotLog = false;
  auto logCb = [](void* user, OmNotify, uint64_t) {
    *static_cast<bool*>(user) = true;
  };
  man.addLogNotify(logCb, &gotLog);
  man.log(OM_LOG_OK, L"TestOrigin", L"TestDetail");
  expect(gotLog, "OMM concrete ModMan log notify callback was not invoked");
  man.removeLogNotify(logCb);

  // Test createHub / openHub / closeHub / selectHub / activeHub
  const fs::path hubParent = temp.path("hubs");
  fs::create_directories(hubParent);

  expect(man.createHub(widePath(hubParent), L"TestHub", true) == OM_RESULT_OK,
    "OMM concrete ModMan createHub failed");
  expect(man.hubCount() == 1, "OMM concrete ModMan hubCount did not increase after createHub");
  expect(man.activeHub() != nullptr, "OMM concrete ModMan activeHub is nullptr after createHub with open=true");

  // Create a second hub
  expect(man.createHub(widePath(hubParent), L"TestHub2", true) == OM_RESULT_OK,
    "OMM concrete ModMan createHub (second) failed");
  expect(man.hubCount() == 2, "OMM concrete ModMan hubCount did not increase after second createHub");

  // Test selectHub
  man.selectHub(0);
  expect(man.activeHubIndex() == 0, "OMM concrete ModMan selectHub(0) failed");
  man.selectHub(1);
  expect(man.activeHubIndex() == 1, "OMM concrete ModMan selectHub(1) failed");

  // Test closeHub — close non-active hub first, then active hub
  man.closeHub(0);
  expect(man.hubCount() == 1, "OMM concrete ModMan closeHub did not decrease count");

  man.quit();
}
#endif // _WIN32

#ifndef OM_IMAGE_STUB
void testImageCodecRoundtrip()
{
  TempDirectory temp;

  const unsigned W = 64;
  const unsigned H = 48;
  std::vector<uint8_t> src(W * H * 4);

  // Generate a gradient test pattern
  for(unsigned y = 0; y < H; ++y) {
    for(unsigned x = 0; x < W; ++x) {
      const size_t i = (y * W + x) * 4;
      src[i + 0] = static_cast<uint8_t>(x * 255 / W);
      src[i + 1] = static_cast<uint8_t>(y * 255 / H);
      src[i + 2] = static_cast<uint8_t>((x + y) * 255 / (W + H));
      src[i + 3] = 0xFF;
    }
  }

  // --- BMP roundtrip ---
  {
    const OmWString path = Om_toUTF16(temp.path("test.bmp").string());
    expect(Om_imgSaveBmp(path, src.data(), W, H, 4), "BMP save failed");

    OmImage img;
    expect(img.load(path), "BMP load via OmImage failed");
    expect(img.valid(), "BMP image invalid after load");
    expect(img.width() == W && img.height() == H, "BMP dimensions mismatch");

    OmImage thumb;
    expect(thumb.loadThumbnail(path, 32, OM_SIZE_FILL), "BMP thumbnail load failed");
    expect(thumb.valid() && thumb.width() == 32 && thumb.height() == 32,
      "BMP thumbnail dimensions mismatch");
  }

  // --- JPEG roundtrip ---
  {
    const OmWString path = Om_toUTF16(temp.path("test.jpg").string());
    expect(Om_imgSaveJpg(path, src.data(), W, H, 4, 90), "JPEG save failed");

    OmImage img;
    expect(img.load(path), "JPEG load via OmImage failed");
    expect(img.valid(), "JPEG image invalid after load");
    expect(img.width() == W && img.height() == H, "JPEG dimensions mismatch");

    // Load from memory buffer
    std::ifstream file(temp.path("test.jpg"), std::ios::binary);
    const size_t fsize = static_cast<size_t>(fs::file_size(temp.path("test.jpg")));
    std::vector<uint8_t> fdata(fsize);
    file.read(reinterpret_cast<char*>(fdata.data()), fsize);

    OmImage mem_img;
    expect(mem_img.load(fdata.data(), fsize), "JPEG load from memory failed");
    expect(mem_img.valid() && mem_img.width() == W, "JPEG memory load dimensions mismatch");

    OmImage thumb;
    expect(thumb.loadThumbnail(fdata.data(), fsize, 32, OM_SIZE_FILL),
      "JPEG thumbnail from memory failed");
    expect(thumb.valid() && thumb.width() == 32, "JPEG thumbnail dimensions mismatch");
  }

  // --- PNG roundtrip (lossless) ---
  {
    const OmWString path = Om_toUTF16(temp.path("test.png").string());
    expect(Om_imgSavePng(path, src.data(), W, H, 4, 6), "PNG save failed");

    OmImage img;
    expect(img.load(path), "PNG load via OmImage failed");
    expect(img.valid(), "PNG image invalid after load");
    expect(img.width() == W && img.height() == H, "PNG dimensions mismatch");
    expect(img.data() && memcmp(img.data(), src.data(), W * H * 4) == 0,
      "PNG lossless pixel roundtrip mismatch");
  }

  // --- GIF roundtrip ---
  {
    const OmWString path = Om_toUTF16(temp.path("test.gif").string());
    expect(Om_imgSaveGif(path, src.data(), W, H, 4), "GIF save failed");

    OmImage img;
    expect(img.load(path), "GIF load via OmImage failed");
    expect(img.valid(), "GIF image invalid after load");
    expect(img.width() == W && img.height() == H, "GIF dimensions mismatch");
  }

  // --- Error paths ---
  {
    OmImage img;
    expect(!img.load(Om_toUTF16(temp.path("nonexistent.png").string())),
      "Load nonexistent file should fail");
    expect(!img.valid(), "Image should be invalid after failed load");

    uint8_t garbage[16] = {0xDE, 0xAD, 0xBE, 0xEF};
    expect(!img.load(garbage, sizeof(garbage)), "Load garbage data should fail");
  }

  // --- Image type detection ---
  {
    uint8_t header[8];

    std::ifstream png_file(temp.path("test.png"), std::ios::binary);
    png_file.read(reinterpret_cast<char*>(header), 8);
    expect(Om_imgGetType(header) == OM_IMAGE_PNG, "PNG type detection failed");

    std::ifstream jpg_file(temp.path("test.jpg"), std::ios::binary);
    jpg_file.read(reinterpret_cast<char*>(header), 8);
    expect(Om_imgGetType(header) == OM_IMAGE_JPG, "JPEG type detection failed");

    std::ifstream gif_file(temp.path("test.gif"), std::ios::binary);
    gif_file.read(reinterpret_cast<char*>(header), 8);
    expect(Om_imgGetType(header) == OM_IMAGE_GIF, "GIF type detection failed");

    std::ifstream bmp_file(temp.path("test.bmp"), std::ios::binary);
    bmp_file.read(reinterpret_cast<char*>(header), 8);
    expect(Om_imgGetType(header) == OM_IMAGE_BMP, "BMP type detection failed");
  }

  // --- Copy semantics ---
  {
    OmImage img;
    img.load(Om_toUTF16(temp.path("test.png").string()));

    OmImage copy(img);
    expect(copy.valid() && copy.width() == img.width(), "Image copy constructor failed");
    expect(copy == img, "Image equality after copy failed");

    OmImage assigned;
    assigned = img;
    expect(assigned.valid() && assigned == img, "Image assignment operator failed");
  }
}
#endif // OM_IMAGE_STUB

#ifndef OM_IMAGE_STUB
void testRepositoryRoundtrip()
{
  TempDirectory temp;

  // --- Repository init/save/load roundtrip ---
  {
    OmNetRepo repo(nullptr);
    repo.init(L"Test Repository");
    expect(repo.setCoordinates(L"https://example.com/repo", L"definition"),
      "Repository setCoordinates failed");

    const OmWString path = Om_toUTF16(temp.path("repo.omx").string());
    expect(repo.save(path) == OM_RESULT_OK, "Repository save failed");

    OmNetRepo loaded(nullptr);
    expect(loaded.load(path) == OM_RESULT_OK, "Repository load failed");
    expect(loaded.title() == L"Test Repository", "Repository title mismatch after load");
    expect(!loaded.uuid().empty(), "Repository UUID empty after load");
    // base/name are runtime coordinates, not persisted in the XML definition
  }

  // --- Repository parse from XML string ---
  {
    const OmWString xml = L"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      L"<Open_Mod_Manager_Repository>\n"
      L"  <uuid>{test-repo-1}</uuid>\n"
      L"  <title>Parsed Repo</title>\n"
      L"  <downpath>files/</downpath>\n"
      L"  <references count=\"2\">\n"
      L"    <mod ident=\"Route_Pack v1.0\" file=\"route_pack_v1.0.ozp\" bytes=\"12345\" xxhsum=\"0123456789abcdef\" category=\"Route\">\n"
      L"      <dependencies><ident>Core_Mod v2.0</ident></dependencies>\n"
      L"    </mod>\n"
      L"    <mod ident=\"Scenery_Pack v3.2\" file=\"scenery_pack_v3.2.ozp\" bytes=\"67890\" md5sum=\"fedcba9876543210\"/>\n"
      L"  </references>\n"
      L"</Open_Mod_Manager_Repository>";

    OmNetRepo repo(nullptr);
    expect(repo.parse(xml), "Repository parse from XML string failed");
    expect(repo.title() == L"Parsed Repo", "Repository parsed title mismatch");
    expect(repo.uuid() == L"{test-repo-1}", "Repository parsed UUID mismatch");
    expect(repo.referenceCount() == 2, "Repository reference count mismatch");
    expect(repo.hasReference(L"Route_Pack v1.0"), "Repository hasReference failed");
    expect(!repo.hasReference(L"Nonexistent_Mod"), "Repository hasReference false positive");
    expect(repo.indexOfReference(L"Scenery_Pack v3.2") == 1, "Repository indexOfReference mismatch");
  }

  // --- Repository reference dependencies ---
  {
    const OmWString xml = L"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      L"<Open_Mod_Manager_Repository>\n"
      L"  <uuid>{test-repo-2}</uuid>\n"
      L"  <title>Dep Repo</title>\n"
      L"  <downpath>files/</downpath>\n"
      L"  <references count=\"2\">\n"
      L"    <mod ident=\"Route_Pack v1.0\" file=\"route.ozp\" bytes=\"100\" xxhsum=\"0123456789abcdef\">\n"
      L"      <dependencies>\n"
      L"        <ident>Core_Mod v2.0</ident>\n"
      L"        <ident>Track_Mod v1.5</ident>\n"
      L"      </dependencies>\n"
      L"    </mod>\n"
      L"    <mod ident=\"Core_Mod v2.0\" file=\"core.ozp\" bytes=\"200\" xxhsum=\"fedcba9876543210\"/>\n"
      L"  </references>\n"
      L"</Open_Mod_Manager_Repository>";

    OmNetRepo repo(nullptr);
    expect(repo.parse(xml), "Repository parse for dependencies failed");
    expect(repo.getReferenceDependCount(0) == 2, "Repository dependency count mismatch");

    OmWStringArray depends;
    repo.getReferenceDepends(0, &depends);
    expect(depends.size() == 2, "Repository getReferenceDepends size mismatch");
    expect(depends[0] == L"Core_Mod v2.0", "Repository dependency[0] mismatch");
    expect(depends[1] == L"Track_Mod v1.5", "Repository dependency[1] mismatch");

    expect(repo.findDependReference(L"Core_Mod v2.*") == 1,
      "Repository findDependReference failed");
  }

  // --- Repository description roundtrip (deflate + DataURI) ---
  {
    const OmWString xml = L"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      L"<Open_Mod_Manager_Repository>\n"
      L"  <uuid>{test-repo-3}</uuid>\n"
      L"  <title>Desc Repo</title>\n"
      L"  <downpath>files/</downpath>\n"
      L"  <references count=\"1\">\n"
      L"    <mod ident=\"Test_Mod v1.0\" file=\"test.ozp\" bytes=\"100\" xxhsum=\"0123456789abcdef\"/>\n"
      L"  </references>\n"
      L"</Open_Mod_Manager_Repository>";

    OmNetRepo repo(nullptr);
    expect(repo.parse(xml), "Repository parse for description failed");

    const OmWString description = L"This is a test mod description with some detail.";
    repo.setReferenceDescription(0, description);
    expect(repo.referenceHasDescription(0), "Repository referenceHasDescription failed");

    const OmWString retrieved = repo.getReferenceDescription(0);
    expect(retrieved == description, "Repository description roundtrip mismatch");

    repo.setReferenceDescription(0, L"");
    expect(!repo.referenceHasDescription(0), "Repository description clear failed");
  }

  // --- Repository custom URL ---
  {
    const OmWString xml = L"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      L"<Open_Mod_Manager_Repository>\n"
      L"  <uuid>{test-repo-4}</uuid>\n"
      L"  <title>Url Repo</title>\n"
      L"  <downpath>files/</downpath>\n"
      L"  <references count=\"1\">\n"
      L"    <mod ident=\"Test_Mod v1.0\" file=\"test.ozp\" bytes=\"100\" xxhsum=\"0123456789abcdef\"/>\n"
      L"  </references>\n"
      L"</Open_Mod_Manager_Repository>";

    OmNetRepo repo(nullptr);
    expect(repo.parse(xml), "Repository parse for URL failed");
    expect(!repo.referenceHasUrl(0), "Repository referenceHasUrl false positive");

    repo.setReferenceUrl(0, L"https://example.com/custom/mod.ozp");
    expect(repo.referenceHasUrl(0), "Repository referenceHasUrl failed after set");
    expect(repo.getReferenceUrl(0) == L"https://example.com/custom/mod.ozp",
      "Repository getReferenceUrl mismatch");

    repo.setReferenceUrl(0, L"");
    expect(!repo.referenceHasUrl(0), "Repository URL clear failed");
  }

  // --- Legacy <remotes> schema migration ---
  {
    const OmWString xml = L"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      L"<Open_Mod_Manager_Repository>\n"
      L"  <uuid>{test-repo-5}</uuid>\n"
      L"  <title>Legacy Repo</title>\n"
      L"  <downpath>files/</downpath>\n"
      L"  <remotes count=\"1\">\n"
      L"    <remote ident=\"Legacy_Mod v1.0\" file=\"legacy.ozp\" bytes=\"100\" xxhsum=\"0123456789abcdef\">\n"
      L"      <picture>data:image/jpeg;base64,/9j/4AAQSkZJRg==</picture>\n"
      L"    </remote>\n"
      L"  </remotes>\n"
      L"</Open_Mod_Manager_Repository>";

    OmNetRepo repo(nullptr);
    expect(repo.parse(xml), "Repository legacy schema parse failed");
    expect(repo.referenceCount() == 1, "Repository legacy reference count mismatch");
    expect(repo.hasReference(L"Legacy_Mod v1.0"), "Repository legacy hasReference failed");
    expect(repo.referenceHasThumbnail(0), "Repository legacy picture->thumbnail migration failed");
  }

  // --- NetPack parseReference ---
  {
    const OmWString xml = L"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      L"<Open_Mod_Manager_Repository>\n"
      L"  <uuid>{test-repo-6}</uuid>\n"
      L"  <title>NetPack Repo</title>\n"
      L"  <downpath>files/</downpath>\n"
      L"  <references count=\"1\">\n"
      L"    <mod ident=\"Route_Pack v1.2\" file=\"route_pack_v1.2.ozp\" bytes=\"54321\" xxhsum=\"abcdef0123456789\" category=\"Route\">\n"
      L"      <dependencies><ident>Core_Mod v2.0</ident></dependencies>\n"
      L"      <url>https://example.com/custom/route.ozp</url>\n"
      L"    </mod>\n"
      L"  </references>\n"
      L"</Open_Mod_Manager_Repository>";

    OmNetRepo repo(nullptr);
    repo.setCoordinates(L"https://example.com/repo", L"definition");
    expect(repo.parse(xml), "Repository parse for NetPack failed");

    OmNetPack netpack(nullptr);
    expect(netpack.parseReference(&repo, 0), "NetPack parseReference failed");
    expect(netpack.iden() == L"Route_Pack v1.2", "NetPack iden mismatch");
    expect(netpack.core() == L"Route_Pack", "NetPack core mismatch");
    expect(netpack.fileName() == L"route_pack_v1.2.ozp", "NetPack fileName mismatch");
    expect(netpack.fileSize() == 54321, "NetPack fileSize mismatch");
    expect(netpack.fileChecksum() == L"abcdef0123456789", "NetPack checksum mismatch");
    expect(!netpack.checksumIsMd5(), "NetPack checksumIsMd5 should be false for xxhsum");
    expect(netpack.category() == L"Route", "NetPack category mismatch");
    expect(netpack.dependCount() == 1, "NetPack dependCount mismatch");
    expect(netpack.getDependIden(0) == L"Core_Mod v2.0", "NetPack dependency mismatch");
    expect(netpack.customUrl() == L"https://example.com/custom/route.ozp",
      "NetPack customUrl mismatch");
    expect(netpack.hasDepend(L"Core_Mod v2.0"), "NetPack hasDepend failed");
    expect(!netpack.hasDepend(L"Other_Mod"), "NetPack hasDepend false positive");
  }

  // --- NetPack parseReference with MD5 checksum ---
  {
    const OmWString xml = L"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      L"<Open_Mod_Manager_Repository>\n"
      L"  <uuid>{test-repo-7}</uuid>\n"
      L"  <title>MD5 Repo</title>\n"
      L"  <downpath>files/</downpath>\n"
      L"  <references count=\"1\">\n"
      L"    <mod ident=\"Old_Mod v0.9\" file=\"old_mod.ozp\" bytes=\"999\" md5sum=\"fedcba9876543210\"/>\n"
      L"  </references>\n"
      L"</Open_Mod_Manager_Repository>";

    OmNetRepo repo(nullptr);
    repo.setCoordinates(L"https://example.com/repo", L"definition");
    expect(repo.parse(xml), "Repository parse for MD5 failed");

    OmNetPack netpack(nullptr);
    expect(netpack.parseReference(&repo, 0), "NetPack parseReference (MD5) failed");
    expect(netpack.checksumIsMd5(), "NetPack checksumIsMd5 should be true for md5sum");
    expect(netpack.fileChecksum() == L"fedcba9876543210", "NetPack MD5 checksum mismatch");
  }

  // --- NetPack parseReference rejects missing attributes ---
  {
    const OmWString xml = L"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
      L"<Open_Mod_Manager_Repository>\n"
      L"  <uuid>{test-repo-8}</uuid>\n"
      L"  <title>Bad Repo</title>\n"
      L"  <downpath>files/</downpath>\n"
      L"  <references count=\"1\">\n"
      L"    <mod ident=\"Bad_Mod\" file=\"bad.ozp\"/>\n"
      L"  </references>\n"
      L"</Open_Mod_Manager_Repository>";

    OmNetRepo repo(nullptr);
    expect(repo.parse(xml), "Repository parse for bad reference failed");

    OmNetPack netpack(nullptr);
    expect(!netpack.parseReference(&repo, 0),
      "NetPack parseReference should reject missing bytes/checksum");
  }

  // --- OmConnect stub (networking disabled in this build) ---
#ifndef OM_ENABLE_NET
  {
    OmConnect conn;
    expect(!conn.isPerforming(), "OmConnect stub isPerforming should be false");

    OmCString response;
    expect(conn.requestHttpGet(L"https://example.com/test", &response) == OM_RESULT_ERROR,
      "OmConnect stub requestHttpGet should fail without OM_ENABLE_NET");

    expect(!conn.requestHttpGet(L"https://example.com/test", L"/tmp/test.dl", false),
      "OmConnect stub file download should fail without OM_ENABLE_NET");
  }
#endif // OM_ENABLE_NET

  // --- OmUtilZip deflate/inflate roundtrip ---
  {
    const char* text = "Repository description compression test data.";
    const size_t text_len = strlen(text) + 1;

    size_t def_size = 0;
    uint8_t* def_data = Om_zDeflate(&def_size, reinterpret_cast<const uint8_t*>(text), text_len, 6);
    expect(def_data != nullptr, "Om_zDeflate failed");

    uint8_t* inf_data = Om_zInflate(def_data, def_size, text_len);
    expect(inf_data != nullptr, "Om_zInflate failed");
    expect(memcmp(inf_data, text, text_len) == 0, "OmUtilZip roundtrip mismatch");

    Om_free(def_data);
    Om_free(inf_data);
  }
}
#endif // OM_IMAGE_STUB

}

int main()
{
  const std::vector<std::pair<std::string, std::function<void()>>> tests = {
    {"OMM version and package identity", testVersionAndPackageIdentity},
    {"OMM string conversion and paths", testStringConversionAndPaths},
    {"OMM filesystem interface", testFilesystemInterface},
    {"OMM archive roundtrip", testArchiveRoundtrip},
    {"OMM archive corruption rejection", testArchiveRejectsCorruption},
    {"OMM archive compression availability", testArchiveCompressionAvailability},
    {"OMM canonical hash vectors", testCanonicalHashVectors},
    {"OMM strict persisted numbers", testStrictPersistedNumbers},
    {"OMM path collision detection", testPathCollisionDetection},
    {"OMM legacy XML roundtrip", testLegacyXmlRoundtrip},
    {"OMM package source parsing", testPackageSourceParsing},
    {"OMM package rejects payload collisions", testPackageRejectsPayloadCollisions},
    {"OMM package backup/restore roundtrip", testPackageBackupRestoreRoundtrip},
    {"OMM preset setup lists", testPresetSetupLists},
    {"OMM preset repair drops ghost references", testPresetRepairDropsGhostReferences},
    {"OMM backup rejects malformed hash", testBackupRejectsMalformedHash},
#ifndef OM_IMAGE_STUB
    {"OMM image codec roundtrip", testImageCodecRoundtrip},
    {"OMM repository roundtrip", testRepositoryRoundtrip},
#endif
    {"OMM concrete channel roundtrip", testConcreteChannelRoundtrip},
    {"OMM concrete channel async mod-ops", testConcreteChannelAsyncModOps},
    {"OMM concrete channel rejects collisions", testConcreteChannelRejectsCollisions},
    {"OMM directory monitor", testDirectoryMonitor},
#ifndef _WIN32
    {"OMM concrete channel unsupported ops", testConcreteChannelUnsupportedOps},
    {"OMM concrete hub roundtrip", testConcreteHubRoundtrip},
    {"OMM concrete ModMan roundtrip", testConcreteModManRoundtrip}
#endif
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
