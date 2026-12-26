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

// LinuxBIGFileSystem.h ///////////////////////////////////////////////////////
// Linux native ArchiveFileSystem implementation for EA BIGF / BIG4 archives.
///////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef __LINUXBIGFILESYSTEM_H
#define __LINUXBIGFILESYSTEM_H

#include "Common/ArchiveFileSystem.h"

class LinuxBIGFileSystem : public ArchiveFileSystem
{
public:
	LinuxBIGFileSystem();
	virtual ~LinuxBIGFileSystem();

	virtual void init(void) override;
	virtual void update(void) override;
	virtual void reset(void) override;
	virtual void postProcessLoad(void) override;

	virtual ArchiveFile *openArchiveFile(const Char *filename) override;
	virtual void closeArchiveFile(const Char *filename) override;
	virtual void closeAllArchiveFiles(void) override;

	virtual File *openFile(const Char *filename, Int access = 0) override;
	virtual void closeAllFiles(void) override;
	virtual Bool doesFileExist(const Char *filename) const override;

	virtual Bool loadBigFilesFromDirectory(AsciiString dir, AsciiString fileMask, Bool overwrite = FALSE) override;
	Bool loadArchivesFromDirectory(AsciiString dir, AsciiString fileMask, Bool overwrite = FALSE);
	void getFileListInDirectory(
		const AsciiString &currentDirectory,
		const AsciiString &originalDirectory,
		const AsciiString &searchName,
		FilenameList &filenameList,
		Bool searchSubdirectories) const;

protected:
	static void pruneArchiveFromDirectory(ArchivedDirectoryInfo &dirInfo, const AsciiString &archiveKey);
};

ArchiveFileSystem *CreateLinuxBIGFileSystem(void);

#endif // __LINUXBIGFILESYSTEM_H
