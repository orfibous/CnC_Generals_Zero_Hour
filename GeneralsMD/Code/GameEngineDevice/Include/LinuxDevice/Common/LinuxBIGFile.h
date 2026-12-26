/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// LinuxBIGFile.h /////////////////////////////////////////////////////////////
// Linux native ArchiveFile implementation for EA BIGF / BIG4 archives.
///////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __LINUXBIGFILE_H
#define __LINUXBIGFILE_H

#include "Common/ArchiveFile.h"
#include "Common/AsciiString.h"

#include <string>
#include <unordered_map>

class LinuxBIGFile : public ArchiveFile
{
public:
	LinuxBIGFile();
	virtual ~LinuxBIGFile();

	virtual Bool getFileInfo(const AsciiString &filename, FileInfo *fileInfo) const override;
	virtual File *openFile(const Char *filename, Int access = 0) override;
	virtual void closeAllFiles(void) override;
	virtual AsciiString getName(void) override;
	virtual AsciiString getPath(void) override;
	virtual void setSearchPriority(Int new_priority) override;
	virtual void close(void) override;

	void setName(const AsciiString &name);
	void setPath(const AsciiString &path);
	Int getSearchPriority(void) const { return m_searchPriority; }

	/// Add an archive entry to both the fast normalized lookup map and the base
	/// ArchiveFile directory tree.
	void addEntry(const AsciiString &dirPath, const ArchivedFileInfo *fileInfo);

	/// Case-insensitive, slash/backslash-normalized lookup of an archived entry.
	const ArchivedFileInfo *findArchivedFileInfo(const AsciiString &filename) const;

protected:
	static std::string normalizeEntryKey(const Char *path);

	AsciiString m_name;
	AsciiString m_path;
	Int m_searchPriority;
	std::unordered_map<std::string, ArchivedFileInfo> m_entryMap;
};

#endif // __LINUXBIGFILE_H
