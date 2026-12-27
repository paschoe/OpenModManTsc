/*
  This file is part of Open Mod Manager.

  Open Mod Manager is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.
*/
#include "OmUtilPort.h"

#include "OmUtilStr.h"

#include <system_error>

namespace
{
bool decodeUtf8(const std::string& input, OmWString* output)
{
  output->clear();
  output->reserve(input.size());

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
      return false;
    }

    if(i + length > input.size())
      return false;

    for(size_t j = 1; j < length; ++j) {
      const unsigned char next = static_cast<unsigned char>(input[i + j]);
      if((next & 0xC0) != 0x80)
        return false;
      codepoint = (codepoint << 6) | (next & 0x3F);
    }

    if((length == 3 && codepoint < 0x800) || (length == 4 && codepoint < 0x10000) ||
       (codepoint >= 0xD800 && codepoint <= 0xDFFF) || codepoint > 0x10FFFF)
      return false;

    if(sizeof(wchar_t) == 2 && codepoint > 0xFFFF) {
      codepoint -= 0x10000;
      output->push_back(static_cast<wchar_t>(0xD800 + (codepoint >> 10)));
      output->push_back(static_cast<wchar_t>(0xDC00 + (codepoint & 0x3FF)));
    } else {
      output->push_back(static_cast<wchar_t>(codepoint));
    }
    i += length;
  }

  return true;
}

bool encodeUtf8(const OmWString& input, OmCString* output)
{
  output->clear();
  output->reserve(input.size());

  for(size_t i = 0; i < input.size(); ++i) {
    uint32_t codepoint = static_cast<uint32_t>(input[i]);
    if(sizeof(wchar_t) == 2 && codepoint >= 0xD800 && codepoint <= 0xDBFF) {
      if(i + 1 >= input.size())
        return false;
      const uint32_t low = static_cast<uint32_t>(input[++i]);
      if(low < 0xDC00 || low > 0xDFFF)
        return false;
      codepoint = 0x10000 + ((codepoint - 0xD800) << 10) + (low - 0xDC00);
    } else if(sizeof(wchar_t) == 2 && codepoint >= 0xDC00 && codepoint <= 0xDFFF) {
      return false;
    }

    if(codepoint <= 0x7F) {
      output->push_back(static_cast<char>(codepoint));
    } else if(codepoint <= 0x7FF) {
      output->push_back(static_cast<char>(0xC0 | (codepoint >> 6)));
      output->push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if(codepoint <= 0xFFFF) {
      output->push_back(static_cast<char>(0xE0 | (codepoint >> 12)));
      output->push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
      output->push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if(codepoint <= 0x10FFFF) {
      output->push_back(static_cast<char>(0xF0 | (codepoint >> 18)));
      output->push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
      output->push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
      output->push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else {
      return false;
    }
  }

  return true;
}
}

namespace OmPort
{
std::filesystem::path toPath(const OmWString& path)
{
  OmWString native(path);
#ifndef _WIN32
  // Legacy OMM constants and call sites use backslashes as separators.
  // Accept them at the filesystem seam without changing Windows behavior.
  for(wchar_t& value : native) {
    if(value == L'\\')
      value = L'/';
  }
#endif
  OmCString utf8;
  if(!encodeUtf8(native, &utf8))
    return {};
  return std::filesystem::u8path(utf8);
}

OmWString toString(const std::filesystem::path& path)
{
  OmWString result;
  decodeUtf8(path.u8string(), &result);
  return result;
}

int errorCode(const std::error_code& error)
{
  return error ? error.value() : 0;
}

bool isHidden(const std::filesystem::path& path)
{
#ifdef _WIN32
  OM_UNUSED(path);
  return false;
#else
  const std::string name = path.filename().string();
  return name.size() > 1 && name[0] == '.' && name != "." && name != "..";
#endif
}
}
