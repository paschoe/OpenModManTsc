/*
  This file is part of Open Mod Manager.

  Open Mod Manager is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.
*/
#ifndef OMUTILPORT_H
#define OMUTILPORT_H

#include "OmBase.h"

#include <filesystem>

namespace OmPort
{
std::filesystem::path toPath(const OmWString& path);
OmWString toString(const std::filesystem::path& path);

int errorCode(const std::error_code& error);
bool isHidden(const std::filesystem::path& path);
}

#endif // OMUTILPORT_H
