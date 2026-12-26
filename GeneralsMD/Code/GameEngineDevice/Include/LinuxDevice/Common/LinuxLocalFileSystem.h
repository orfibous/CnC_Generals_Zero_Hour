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

// LinuxLocalFileSystem.h /////////////////////////////////////////////////////
// Linux native LocalFileSystem with backslash normalization and cached
// case-insensitive path resolution.
///////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __LINUXLOCALFILESYSTEM_H
#define __LINUXLOCALFILESYSTEM_H

#include "Common/LocalFileSystem.h"

#include <ctime>
#include <mutex>
#include <string>
#include <unordered_map>

class LinuxLocalFileSystem : public LocalFileSystem
{
public:
	LinuxLocalFileSystem();
	virtual ~LinuxLocalFileSystem();

	virtual void init() override;
	virtual void reset() override;
	virtual void update() override;

	virtual File *openFile(const Char *filename, Int access = 0) override;
	virtual Bool doesFileExist(const Char *filename) const override;

	virtual void getFileListInDirectory(
		const AsciiString &currentDirectory,
		const AsciiString &originalDirectory,
		const AsciiString &searchName,
		FilenameList &filenameList,
		Bool searchSubdirectories) const override;

	virtual Bool getFileInfo(const AsciiString &filename, FileInfo *fileInfo) const override;
	virtual Bool createDirectory(AsciiString directory) override;

	/// Normalize separators and resolve a path case-insensitively on disk.
	/// Existing components are matched against on-disk casing; non-existent
	/// trailing components retain their requested casing.
	std::string resolvePath(const Char *path, Bool *outExists = NULL) const;

	/// Invalidate cached directory entries for a specific directory, or the
	/// entire cache when directory is NULL or empty.
	void invalidateCache(const Char *directory = NULL);

protected:
	struct DirCacheEntry
	{
		std::unordered_map<std::string, std::string> entries;
		struct timespec mtime;
		Bool hasMtime;

		DirCacheEntry() : mtime{0, 0}, hasMtime(FALSE) {}
	};

	const DirCacheEntry *getOrLoadDirCacheLocked(const std::string &dirPath, Bool forceRefresh) const;
	std::string lookupComponentLocked(const std::string &dirPath, const std::string &component, Bool &found) const;

	mutable std::mutex m_cacheMutex;
	mutable std::unordered_map<std::string, DirCacheEntry> m_dirCache;
};

LocalFileSystem *CreateLinuxLocalFileSystem(void);

#endif // __LINUXLOCALFILESYSTEM_H
