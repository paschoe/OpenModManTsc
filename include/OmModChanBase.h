/*
  This file is part of Open Mod Manager.

  Open Mod Manager is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  Open Mod Manager is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with Open Mod Manager.  If not, see <http://www.gnu.org/licenses/>.
*/
#ifndef OMMODCHANBASE_H
#define OMMODCHANBASE_H

#include "OmBase.h"

class OmModPack;

/// \brief Mod Channel context interface.
///
/// Abstract interface describing the Mod Channel services that OmModPack
/// and OmModPset consume. OmModChan implements this interface so domain
/// classes can be compiled and tested on platforms where the full
/// OmModChan (threading, networking, directory monitor) is not yet ported.
///
class OmModChanBase
{
  public:

    virtual ~OmModChanBase() {}

    /// \brief Get Mod Channel UUID.
    virtual const OmWString& uuid() const = 0;

    /// \brief Get Target path.
    virtual const OmWString& targetPath() const = 0;

    /// \brief Get Mod Channel backup path.
    virtual const OmWString& backupPath() const = 0;

    /// \brief Get backup compression method.
    virtual int backupCompMethod() const = 0;

    /// \brief Get backup compression level.
    virtual int backupCompLevel() const = 0;

    /// \brief Library Mod Count
    virtual size_t modpackCount() const = 0;

    /// \brief Get Mod Pack at specified index.
    virtual OmModPack* getModpack(size_t index) const = 0;

    /// \brief Find Mod in Library by Hash value.
    virtual OmModPack* findModpack(uint64_t hash, bool nodir = false) const = 0;

    /// \brief Find Mod in Library by Identity string.
    virtual OmModPack* findModpack(const OmWString& iden, bool nodir = false) const = 0;

    /// \brief Find overlapped Mods (hash values).
    virtual void findOverlaps(const OmModPack* ModPack, OmUint64Array* overlaps) const = 0;

    /// \brief Check whether backup entry exists in any installed Mod.
    virtual bool backupEntryExists(const OmWString& path, int32_t attr) const = 0;

    /// \brief Check whether Mod is a dependency.
    virtual bool isDependency(const OmModPack* ModPack, bool installed = false) const = 0;

    /// \brief Check for broken dependency.
    virtual bool hasBrokenDepend(const OmModPack* ModPack) const = 0;

    /// \brief Escalate log.
    virtual void escalateLog(unsigned level, const OmWString& origin, const OmWString& detail) const = 0;
};

#endif // OMMODCHANBASE_H
