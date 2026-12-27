/*
  Portable implementation of the existing Open Mod Manager string interface.
  The Win32 implementation remains in OmUtilStr.cpp for Windows targets.
*/
#include "OmBase.h"
#include "OmUtilPort.h"
#include "OmUtilStr.h"

#include <algorithm>
#include <cctype>
#include <cwctype>
#include <fstream>
#include <iterator>
#include <regex>

namespace
{
const wchar_t* const whitespace = L" \r\n\t\xA0";
const wchar_t* const illegalPathChars = L"/*?\"<>|\\";

bool decodeBytes(OmWString* output, const uint8_t* data, size_t size)
{
  OmCString input;
  if(size > 3 && data[0] == 0xEF && data[1] == 0xBB && data[2] == 0xBF) {
    input.assign(reinterpret_cast<const char*>(data + 3), size - 3);
  } else {
    input.assign(reinterpret_cast<const char*>(data), size);
  }

  OmWString decoded;
  if(Om_toUTF16(&decoded, input) == 0 && !input.empty())
    return false;
  output->swap(decoded);
  return true;
}

wchar_t pathSeparator()
{
#ifdef _WIN32
  return L'\\';
#else
  return L'/';
#endif
}

bool isPathSeparator(wchar_t value)
{
  return value == L'\\' || value == L'/';
}

size_t lastSeparator(const OmWString& path)
{
  return path.find_last_of(L"\\/");
}

OmWString joinPath(const OmWString& left, const OmWString& right)
{
  if(left.empty())
    return right;
  if(right.empty())
    return left;

  OmWString result(left);
  if(!isPathSeparator(result.back()) && !isPathSeparator(right.front()))
    result.push_back(pathSeparator());
  result.append(right);
#ifndef _WIN32
  // OMM has legacy constants such as "\\Backup" that are appended directly.
  // Normalize separators only in the portable implementation.
  for(wchar_t& value : result) {
    if(value == L'\\')
      value = L'/';
  }
#endif
  return result;
}
}

size_t Om_toUTF16(OmWString* pwcs, const OmCString& utf8)
{
  return Om_toUTF16(pwcs, utf8.c_str());
}

size_t Om_toUTF16(OmWString* pwcs, const char* utf8)
{
  pwcs->clear();
  if(!utf8)
    return 0;

  const OmCString input(utf8);
  for(size_t i = 0; i < input.size();) {
    const unsigned char first = static_cast<unsigned char>(input[i]);
    uint32_t codepoint = 0;
    size_t length = 0;
    if(first <= 0x7F) {
      codepoint = first;
      length = 1;
    } else if(first >= 0xC2 && first <= 0xDF) {
      codepoint = first & 0x1F;
      length = 2;
    } else if(first >= 0xE0 && first <= 0xEF) {
      codepoint = first & 0x0F;
      length = 3;
    } else if(first >= 0xF0 && first <= 0xF4) {
      codepoint = first & 0x07;
      length = 4;
    } else {
      pwcs->clear();
      return 0;
    }
    if(i + length > input.size()) {
      pwcs->clear();
      return 0;
    }
    for(size_t j = 1; j < length; ++j) {
      const unsigned char next = static_cast<unsigned char>(input[i + j]);
      if((next & 0xC0) != 0x80) {
        pwcs->clear();
        return 0;
      }
      codepoint = (codepoint << 6) | (next & 0x3F);
    }
    if((length == 3 && codepoint < 0x800) || (length == 4 && codepoint < 0x10000) ||
       (codepoint >= 0xD800 && codepoint <= 0xDFFF) || codepoint > 0x10FFFF) {
      pwcs->clear();
      return 0;
    }
    if(sizeof(wchar_t) == 2 && codepoint > 0xFFFF) {
      codepoint -= 0x10000;
      pwcs->push_back(static_cast<wchar_t>(0xD800 + (codepoint >> 10)));
      pwcs->push_back(static_cast<wchar_t>(0xDC00 + (codepoint & 0x3FF)));
    } else {
      pwcs->push_back(static_cast<wchar_t>(codepoint));
    }
    i += length;
  }
  return pwcs->size();
}

OmWString Om_toUTF16(const OmCString& utf8)
{
  return Om_toUTF16(utf8.c_str());
}

OmWString Om_toUTF16(const char* utf8)
{
  OmWString result;
  Om_toUTF16(&result, utf8);
  return result;
}

size_t Om_toUTF16(OmWString* pwcs, const uint8_t* data, size_t size)
{
  return decodeBytes(pwcs, data, size) ? pwcs->size() : 0;
}

OmWString Om_toUTF16(const uint8_t* data, size_t size)
{
  OmWString result;
  Om_toUTF16(&result, data, size);
  return result;
}

size_t Om_loadToUTF16(OmWString* pwcs, const OmWString& path)
{
  std::ifstream input(OmPort::toPath(path), std::ios::binary);
  if(!input)
    return 0;
  const OmCString data((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
  return Om_toUTF16(pwcs, reinterpret_cast<const uint8_t*>(data.data()), data.size());
}

size_t Om_toUTF8(char* utf8, size_t len, const OmWString& wstr)
{
  const OmCString result = Om_toUTF8(wstr);
  if(result.empty() && !wstr.empty())
    return 0;
  if(len <= result.size())
    return 0;
  std::copy(result.begin(), result.end(), utf8);
  utf8[result.size()] = '\0';
  return result.size() + 1;
}

OmCString Om_toUTF8(const OmWString& wstr)
{
  OmCString result;
  Om_toUTF8(&result, wstr);
  return result;
}

size_t Om_toUTF8(OmCString* utf8, const OmWString& wstr)
{
  utf8->clear();
  utf8->reserve(wstr.size());
  for(size_t i = 0; i < wstr.size(); ++i) {
    uint32_t codepoint = static_cast<uint32_t>(wstr[i]);
    if(sizeof(wchar_t) == 2 && codepoint >= 0xD800 && codepoint <= 0xDBFF) {
      if(i + 1 >= wstr.size())
        goto invalid;
      const uint32_t low = static_cast<uint32_t>(wstr[++i]);
      if(low < 0xDC00 || low > 0xDFFF)
        goto invalid;
      codepoint = 0x10000 + ((codepoint - 0xD800) << 10) + (low - 0xDC00);
    } else if(sizeof(wchar_t) == 2 && codepoint >= 0xDC00 && codepoint <= 0xDFFF) {
      goto invalid;
    }
    if(codepoint <= 0x7F) {
      utf8->push_back(static_cast<char>(codepoint));
    } else if(codepoint <= 0x7FF) {
      utf8->push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
      utf8->push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if(codepoint <= 0xFFFF) {
      utf8->push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
      utf8->push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
      utf8->push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if(codepoint <= 0x10FFFF) {
      utf8->push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
      utf8->push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
      utf8->push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
      utf8->push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else {
      goto invalid;
    }
  }
  return utf8->size();

invalid:
  utf8->clear();
  return 0;
}

size_t Om_toANSI(char* ansi, size_t len, const OmWString& wstr)
{
  return Om_toUTF8(ansi, len, wstr);
}

size_t Om_toANSI(OmCString* ansi, const OmWString& wstr)
{
  return Om_toUTF8(ansi, wstr);
}

size_t Om_fromAnsiCp(OmWString* wstr, const char* ansi)
{
  return Om_toUTF16(wstr, ansi);
}

size_t Om_toZipCDR(char* cdr, size_t len, const OmWString& wstr)
{
  const size_t result = Om_toUTF8(cdr, len, wstr);
  if(result == 0)
    return 0;
  for(size_t i = 0; cdr[i] != '\0'; ++i) {
    if(cdr[i] == '\\')
      cdr[i] = '/';
  }
  return result;
}

size_t Om_toZipCDR(OmCString* cdr, const OmWString& wstr)
{
  OmWString relative(wstr);
  if(!relative.empty() && isPathSeparator(relative.front()))
    relative.erase(relative.begin());
  const size_t result = Om_toUTF8(cdr, relative);
  std::replace(cdr->begin(), cdr->end(), '\\', '/');
  return result;
}

size_t Om_fromZipCDR(OmWString* wstr, const char* cdr)
{
  const size_t result = Om_toUTF16(wstr, cdr);
  std::replace(wstr->begin(), wstr->end(), L'/', pathSeparator());
  return result;
}

void Om_strToUpper(OmWString* str)
{
  for(wchar_t& value : *str)
    value = static_cast<wchar_t>(std::towupper(value));
}

bool Om_namesMatches(const OmWString& left, const OmWString& right)
{
  if(left.size() != right.size())
    return false;
  for(size_t i = left.size(); i-- > 0;) {
    if(std::towupper(left[i]) != std::towupper(right[i]))
      return false;
  }
  return true;
}

bool Om_namesMatches(const OmWString& left, const wchar_t* right)
{
  return Om_namesMatches(left, OmWString(right));
}

void Om_trim(OmWString* wstr)
{
  const size_t first = wstr->find_first_not_of(whitespace);
  if(first == OmWString::npos) {
    wstr->clear();
    return;
  }
  const size_t last = wstr->find_last_not_of(whitespace);
  *wstr = wstr->substr(first, last - first + 1);
}

OmWString Om_trimed(const OmWString& wstr)
{
  OmWString result(wstr);
  Om_trim(&result);
  return result;
}

bool Om_isUrl(const wchar_t* url)
{
  static const std::wregex pattern(LR"(^https?://[^/\s]+(?:/[^\s]*)?$)", std::regex::icase);
  return url && std::regex_match(url, pattern);
}

bool Om_isUrl(const OmWString& url)
{
  return Om_isUrl(url.c_str());
}

bool Om_isFileUrl(const wchar_t* url)
{
  if(!Om_isUrl(url))
    return false;
  const OmWString value(url);
  const size_t slash = value.find_last_of(L'/');
  return slash != OmWString::npos && slash + 1 < value.size() && value.find(L'.', slash) != OmWString::npos;
}

bool Om_isFileUrl(const OmWString& url)
{
  return Om_isFileUrl(url.c_str());
}

bool Om_hasIllegalUrlChar(const wchar_t* path)
{
  return path && Om_hasIllegalUrlChar(OmWString(path));
}

bool Om_hasIllegalUrlChar(const OmWString& path)
{
  return path.find_first_of(L" \"\\#<>|{}^[]`+$:@") != OmWString::npos;
}

void Om_urlEscape(OmCString* esc, const OmWString& url)
{
  static const char digits[] = "0123456789ABCDEF";
  const OmCString input = Om_toUTF8(url);
  esc->clear();
  for(unsigned char value : input) {
    if(std::isalnum(value) || value == '-' || value == '_' || value == '.' || value == '~' || value == '/' || value == ':' || value == '@') {
      esc->push_back(static_cast<char>(value));
    } else {
      esc->push_back('%');
      esc->push_back(digits[value >> 4]);
      esc->push_back(digits[value & 0x0F]);
    }
  }
}

bool Om_hasLegalSysChar(const wchar_t* name)
{
  return name && Om_hasLegalSysChar(OmWString(name));
}

bool Om_hasLegalSysChar(const OmWString& name)
{
  return !name.empty() && name.find_first_of(illegalPathChars) == OmWString::npos;
}

bool Om_hasLegalPathChar(const wchar_t* path)
{
  return path && Om_hasLegalPathChar(OmWString(path));
}

bool Om_hasLegalPathChar(const OmWString& path)
{
  return !path.empty() && path.find_first_of(L"*?\"<>|") == OmWString::npos;
}

OmWString Om_getFileExtPart(const OmWString& path)
{
  const size_t separator = lastSeparator(path);
  const size_t dot = path.find_last_of(L'.');
  return dot != OmWString::npos && (separator == OmWString::npos || dot > separator) ? path.substr(dot + 1) : OmWString();
}

OmWString Om_getFilePart(const OmWString& path)
{
  const size_t separator = lastSeparator(path);
  return separator == OmWString::npos ? path : path.substr(separator + 1);
}

OmWString Om_getDirPart(const OmWString& path)
{
  const size_t separator = lastSeparator(path);
  return separator == OmWString::npos ? OmWString() : path.substr(0, separator);
}

OmWString Om_getNamePart(const OmWString& path)
{
  const OmWString file = Om_getFilePart(path);
  const size_t dot = file.find_last_of(L'.');
  return dot == OmWString::npos ? file : file.substr(0, dot);
}

bool Om_extensionMatches(const OmWString& file, const wchar_t* ext)
{
  return Om_namesMatches(Om_getFileExtPart(file), ext);
}

OmWString Om_concatPaths(const OmWString& left, const OmWString& right)
{
  return joinPath(left, right);
}

void Om_concatPaths(OmWString& conc, const OmWString& left, const OmWString& right)
{
  conc = joinPath(left, right);
}

OmWString Om_concatPathsExt(const OmWString& left, const OmWString& right, const wchar_t* ext)
{
  return joinPath(left, right) + L"." + ext;
}

void Om_concatPathsExt(OmWString& conc, const OmWString& left, const OmWString& right, const wchar_t* ext)
{
  conc = Om_concatPathsExt(left, right, ext);
}

bool Om_isRootOfPath(const OmWString& root, const OmWString& path)
{
  OmWString relative;
  return Om_getRelativePath(&relative, root, path);
}

bool Om_getRelativePath(OmWString* rel, const OmWString& root, const OmWString& path)
{
  if(root.size() >= path.size() || path.compare(0, root.size(), root) != 0 || !isPathSeparator(path[root.size()]))
    return false;
  *rel = path.substr(root.size() + 1);
  return !rel->empty();
}

bool Om_clipSubtree(OmWString* clp, const OmWString& root, const OmWString& path)
{
  OmWString relative;
  if(!Om_getRelativePath(&relative, root, path)) {
    *clp = path;
    return false;
  }
  const size_t separator = lastSeparator(relative);
  *clp = joinPath(root, separator == OmWString::npos ? relative : relative.substr(0, separator));
  return separator != OmWString::npos;
}

OmWString Om_concatURLs(const OmWString& left, const OmWString& right)
{
  if(left.empty())
    return right;
  OmWString result(left);
  if(result.back() != L'/' && (right.empty() || right.front() != L'/'))
    result.push_back(L'/');
  result.append(right);
  return result;
}

void Om_concatURLs(OmWString& conc, const OmWString& left, const OmWString& right)
{
  conc = Om_concatURLs(left, right);
}

OmWString Om_formatSizeStr(uint64_t bytes, bool octet)
{
  const wchar_t unit = octet ? L'o' : L'B';
  wchar_t buffer[64];
  if(bytes < 1024) {
    swprintf(buffer, 64, octet ? L"%llu Octet(s)" : L"%llu Byte(s)", static_cast<unsigned long long>(bytes));
  } else if(bytes < 1024000) {
    swprintf(buffer, 64, L"%.1f Ki%lc", static_cast<double>(bytes) / 1024.0, unit);
  } else if(bytes < 1024000000) {
    swprintf(buffer, 64, L"%.1f Mi%lc", static_cast<double>(bytes) / 1024000.0, unit);
  } else {
    swprintf(buffer, 64, L"%.1f Gi%lc", static_cast<double>(bytes) / 1024000000.0, unit);
  }
  return buffer;
}

void Om_formatSizeSysStr(OmWString* dest, int64_t bytes)
{
  *dest = Om_formatSizeStr(bytes < 0 ? 0 : static_cast<uint64_t>(bytes));
}

OmWString Om_formatSizeSysStr(int64_t bytes)
{
  return Om_formatSizeStr(bytes < 0 ? 0 : static_cast<uint64_t>(bytes));
}

bool Om_strIsVersion(const OmWString& str)
{
  if(str.empty())
    return false;
  unsigned components = 0;
  unsigned digits = 0;
  for(wchar_t value : str) {
    if(value >= L'0' && value <= L'9') {
      if(++digits > 15)
        return false;
    } else if(value == L'.' || value == L'*') {
      if(digits > 0) {
        ++components;
        digits = 0;
      }
      if(value == L'*')
        ++components;
    }
    if(components > 2)
      break;
  }
  return digits > 0 || components > 0;
}

void Om_escapeMarkdown(OmWString* dst, const OmWString& src)
{
  dst->clear();
  dst->reserve(src.size() * 2);
  for(wchar_t value : src) {
    if(wcschr(L"\\`*_{}[]()#+-.!>|", value))
      dst->push_back(L'\\');
    dst->push_back(value);
  }
}

size_t Om_escapeMarkdown(wchar_t* dst, const OmWString& src)
{
  OmWString result;
  Om_escapeMarkdown(&result, src);
  std::copy(result.begin(), result.end(), dst);
  dst[result.size()] = L'\0';
  return result.size();
}

void Om_toCRLF(OmWString* crlf, const OmWString& lf)
{
  crlf->clear();
  crlf->reserve(lf.size() + 16);
  for(size_t i = 0; i < lf.size(); ++i) {
    if(lf[i] == L'\n' && (i == 0 || lf[i - 1] != L'\r'))
      crlf->push_back(L'\r');
    crlf->push_back(lf[i]);
  }
}

OmWString Om_toCRLF(const OmWString& lf)
{
  OmWString result;
  Om_toCRLF(&result, lf);
  return result;
}

void Om_toCRLF(OmCString* crlf, const OmCString& lf)
{
  crlf->clear();
  crlf->reserve(lf.size() + 16);
  for(size_t i = 0; i < lf.size(); ++i) {
    if(lf[i] == '\n' && (i == 0 || lf[i - 1] != '\r'))
      crlf->push_back('\r');
    crlf->push_back(lf[i]);
  }
}

OmCString Om_toCRLF(const OmCString& lf)
{
  OmCString result;
  Om_toCRLF(&result, lf);
  return result;
}

bool Om_hasCRLF(const OmWString& str)
{
  return str.find(L"\r\n") != OmWString::npos;
}

bool Om_hasCRLF(const OmCString& str)
{
  return str.find("\r\n") != OmCString::npos;
}

OmWString Om_concatStrings(const OmWStringArray& strings, const OmWString& separator)
{
  OmWString result;
  for(size_t i = 0; i < strings.size(); ++i) {
    if(i > 0)
      result.append(separator);
    result.append(strings[i]);
  }
  return result;
}

OmWString Om_spacesToUnderscores(const OmWString& spaces)
{
  OmWString result(spaces);
  std::replace(result.begin(), result.end(), L' ', L'_');
  return result;
}

OmWString Om_underscoresToSpaces(const OmWString& underscores)
{
  OmWString result(underscores);
  std::replace(result.begin(), result.end(), L'_', L' ');
  return result;
}

size_t Om_splitString(const OmWString& string, const OmWString& separator, OmWStringArray* strings)
{
  strings->clear();
  if(separator.empty()) {
    strings->push_back(string);
    return 1;
  }
  size_t start = 0;
  while(start <= string.size()) {
    const size_t end = string.find(separator, start);
    strings->push_back(string.substr(start, end == OmWString::npos ? end : end - start));
    if(end == OmWString::npos)
      break;
    start = end + separator.size();
  }
  return strings->size();
}
