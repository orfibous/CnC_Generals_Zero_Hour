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

// LinuxBIGFile.cpp ///////////////////////////////////////////////////////////
// Linux native ArchiveFile implementation for EA BIGF / BIG4 archives.
///////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"
#include "Common/GameMemory.h"
#include "Common/LocalFileSystem.h"
#include "Common/RAMFile.h"
#include "Common/StreamingArchiveFile.h"
#include "LinuxDevice/Common/LinuxBIGFile.h"

#include <cctype>
#include <cstring>

LinuxBIGFile::LinuxBIGFile()
	: ArchiveFile()
	, m_searchPriority(0)
{
}

LinuxBIGFile::~LinuxBIGFile()
{
	close();
}

std::string LinuxBIGFile::normalizeEntryKey(const Char *path)
{
	if (path == NULL || path[0] == '\0')
	{
		return std::string();
	}

	std::string out;
	out.reserve(std::strlen(path));

	bool prevSlash = false;
	for (const char *p = path; *p != '\0'; ++p)
	{
		char c = (*p == '\\') ? '/' : static_cast<char>(std::tolower(static_cast<unsigned char>(*p)));
		if (c == '/')
		{
			if (!prevSlash && !out.empty())
			{
				out.push_back('/');
				prevSlash = true;
			}
		}
		else
		{
			out.push_back(c);
			prevSlash = false;
		}
	}

	// Strip leading "./" prefixes if supplied by caller.
	while (out.size() >= 2 && out[0] == '.' && out[1] == '/')
	{
		out.erase(0, 2);
	}

	while (!out.empty() && out.back() == '/')
	{
		out.pop_back();
	}

	return out;
}

void LinuxBIGFile::setName(const AsciiString &name)
{
	m_name = name;
}

void LinuxBIGFile::setPath(const AsciiString &path)
{
	m_path = path;
}

void LinuxBIGFile::addEntry(const AsciiString &dirPath, const ArchivedFileInfo *fileInfo)
{
	if (fileInfo == NULL)
	{
		return;
	}

	ArchiveFile::addFile(dirPath, fileInfo);

	std::string fullPath;
	if (dirPath.isNotEmpty())
	{
		fullPath = dirPath.str();
		if (!fullPath.empty() && fullPath.back() != '/' && fullPath.back() != '\\')
		{
			fullPath.push_back('/');
		}
	}
	fullPath += fileInfo->m_filename.str();

	std::string key = normalizeEntryKey(fullPath.c_str());
	if (!key.empty())
	{
		m_entryMap[key] = *fileInfo;
	}
}

const ArchivedFileInfo *LinuxBIGFile::findArchivedFileInfo(const AsciiString &filename) const
{
	std::string key = normalizeEntryKey(filename.str());
	if (!key.empty())
	{
		auto it = m_entryMap.find(key);
		if (it != m_entryMap.end())
		{
			return &it->second;
		}
	}

	return getArchivedFileInfo(filename);
}

File *LinuxBIGFile::openFile(const Char *filename, Int access)
{
	if (filename == NULL || filename[0] == '\0' || m_file == NULL)
	{
		return NULL;
	}

	const ArchivedFileInfo *fileInfo = findArchivedFileInfo(AsciiString(filename));
	if (fileInfo == NULL)
	{
		return NULL;
	}

	RAMFile *ramFile = NULL;
	if (BitTest(access, File::STREAMING))
	{
		ramFile = newInstance(StreamingArchiveFile);
	}
	else
	{
		ramFile = newInstance(RAMFile);
	}

	if (ramFile->openFromArchive(
		    m_file,
		    fileInfo->m_filename,
		    static_cast<Int>(fileInfo->m_offset),
		    static_cast<Int>(fileInfo->m_size)) == FALSE)
	{
		ramFile->close();
		ramFile->deleteInstance();
		return NULL;
	}

	ramFile->deleteOnClose();

	if (!BitTest(access, File::WRITE))
	{
		return ramFile;
	}

	// Write access requested: copy archive entry out to local disk.
	File *localFile = (TheLocalFileSystem != NULL) ? TheLocalFileSystem->openFile(filename, access) : NULL;
	if (localFile != NULL)
	{
		ramFile->copyDataToFile(localFile);
	}

	ramFile->close();
	return localFile;
}

void LinuxBIGFile::closeAllFiles(void)
{
}

AsciiString LinuxBIGFile::getName(void)
{
	return m_name;
}

AsciiString LinuxBIGFile::getPath(void)
{
	return m_path;
}

void LinuxBIGFile::setSearchPriority(Int new_priority)
{
	m_searchPriority = new_priority;
}

void LinuxBIGFile::close(void)
{
	if (m_file != NULL)
	{
		m_file->close();
		m_file = NULL;
	}
	m_entryMap.clear();
	m_rootDirectory.clear();
}

Bool LinuxBIGFile::getFileInfo(const AsciiString &filename, FileInfo *fileInfo) const
{
	if (fileInfo == NULL)
	{
		return FALSE;
	}

	const ArchivedFileInfo *tempFileInfo = findArchivedFileInfo(filename);
	if (tempFileInfo == NULL)
	{
		return FALSE;
	}

	std::memset(fileInfo, 0, sizeof(*fileInfo));
	if (TheLocalFileSystem != NULL && m_file != NULL)
	{
		TheLocalFileSystem->getFileInfo(AsciiString(m_file->getName()), fileInfo);
	}

	fileInfo->sizeHigh = 0;
	fileInfo->sizeLow = static_cast<Int>(tempFileInfo->m_size);
	return TRUE;
}
