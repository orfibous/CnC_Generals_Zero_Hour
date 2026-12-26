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

// LinuxBIGFileSystem.cpp /////////////////////////////////////////////////////
// Linux native ArchiveFileSystem implementation for EA BIGF / BIG4 archives.
///////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"
#include "Common/ArchiveFile.h"
#include "Common/ArchiveFileSystem.h"
#include "Common/AudioAffect.h"
#include "Common/file.h"
#include "Common/GameAudio.h"
#include "Common/GameMemory.h"
#include "Common/LocalFileSystem.h"
#include "Common/Registry.h"
#include "LinuxDevice/Common/LinuxBIGFile.h"
#include "LinuxDevice/Common/LinuxBIGFileSystem.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <strings.h>

namespace
{

constexpr uint32_t kMaxArchiveEntryCount = 1000000U;
constexpr std::size_t kMaxArchiveEntryPathBytes = 4096U;

inline uint32_t readBigEndianU32(const uint8_t bytes[4])
{
	return (static_cast<uint32_t>(bytes[0]) << 24) |
	       (static_cast<uint32_t>(bytes[1]) << 16) |
	       (static_cast<uint32_t>(bytes[2]) << 8) |
	       static_cast<uint32_t>(bytes[3]);
}

inline uint32_t readLittleEndianU32(const uint8_t bytes[4])
{
	return static_cast<uint32_t>(bytes[0]) |
	       (static_cast<uint32_t>(bytes[1]) << 8) |
	       (static_cast<uint32_t>(bytes[2]) << 16) |
	       (static_cast<uint32_t>(bytes[3]) << 24);
}

std::string extractBasename(const Char *path)
{
	if (path == NULL)
	{
		return std::string();
	}

	const char *lastSlash = std::strrchr(path, '/');
	const char *lastBackslash = std::strrchr(path, '\\');
	const char *sep = lastSlash;
	if (lastBackslash != NULL && (sep == NULL || lastBackslash > sep))
	{
		sep = lastBackslash;
	}
	return (sep != NULL) ? std::string(sep + 1) : std::string(path);
}

std::string normalizePathForCompare(const Char *path)
{
	if (path == NULL)
	{
		return std::string();
	}
	std::string out(path);
	for (char &c : out)
	{
		if (c == '\\')
		{
			c = '/';
		}
	}
	return out;
}

} // anonymous namespace

ArchiveFileSystem *CreateLinuxBIGFileSystem(void)
{
	return NEW LinuxBIGFileSystem;
}

LinuxBIGFileSystem::LinuxBIGFileSystem()
	: ArchiveFileSystem()
{
}

LinuxBIGFileSystem::~LinuxBIGFileSystem()
{
	closeAllArchiveFiles();
}

void LinuxBIGFileSystem::init(void)
{
	DEBUG_ASSERTCRASH(TheLocalFileSystem != NULL,
		("TheLocalFileSystem must be initialized before TheArchiveFileSystem."));
	if (TheLocalFileSystem == NULL)
	{
		return;
	}

	loadBigFilesFromDirectory("", "*.big");

	// Load original Generals assets if InstallPath is configured in the registry.
	AsciiString installPath;
	if (GetStringFromGeneralsRegistry("", "InstallPath", installPath) && installPath.isNotEmpty())
	{
		loadBigFilesFromDirectory(installPath, "*.big");
	}
}

void LinuxBIGFileSystem::update(void)
{
}

void LinuxBIGFileSystem::reset(void)
{
}

void LinuxBIGFileSystem::postProcessLoad(void)
{
}

ArchiveFile *LinuxBIGFileSystem::openArchiveFile(const Char *filename)
{
	if (filename == NULL || filename[0] == '\0' || TheLocalFileSystem == NULL)
	{
		return NULL;
	}

	File *fp = TheLocalFileSystem->openFile(filename, File::READ | File::BINARY);
	if (fp == NULL)
	{
		DEBUG_LOG(("LinuxBIGFileSystem::openArchiveFile - could not open BIG file %s\n", filename));
		return NULL;
	}

	const Int actualFileSizeInt = fp->size();
	if (actualFileSizeInt < 16)
	{
		DEBUG_LOG(("LinuxBIGFileSystem::openArchiveFile - file %s too small for BIG header (%d bytes)\n",
			filename, actualFileSizeInt));
		fp->close();
		return NULL;
	}
	const uint64_t actualFileSize = static_cast<uint64_t>(actualFileSizeInt);

	uint8_t header[16];
	if (fp->read(header, 16) != 16)
	{
		fp->close();
		return NULL;
	}

	const bool isBigF = (std::memcmp(header, "BIGF", 4) == 0);
	const bool isBig4 = (std::memcmp(header, "BIG4", 4) == 0);
	if (!isBigF && !isBig4)
	{
		DEBUG_LOG(("LinuxBIGFileSystem::openArchiveFile - invalid BIG magic in %s\n", filename));
		fp->close();
		return NULL;
	}

	const uint32_t declaredArchiveSize = readLittleEndianU32(header + 4);
	const uint32_t numLittleFiles = readBigEndianU32(header + 8);
	(void)declaredArchiveSize;

	if (numLittleFiles > kMaxArchiveEntryCount)
	{
		DEBUG_LOG(("LinuxBIGFileSystem::openArchiveFile - unreasonable entry count %u in %s\n",
			numLittleFiles, filename));
		fp->close();
		return NULL;
	}

	LinuxBIGFile *archiveFile = NEW LinuxBIGFile;
	std::string baseName = extractBasename(filename);
	archiveFile->setName(AsciiString(baseName.c_str()));
	archiveFile->setPath(AsciiString(filename));

	AsciiString archiveFileName(filename);
	archiveFileName.toLower();

	// TOC begins at offset 0x10 (already positioned right after the 16-byte header).
	if (fp->seek(0x10, File::START) != 0x10)
	{
		delete archiveFile;
		fp->close();
		return NULL;
	}

	std::string pathBuf;
	pathBuf.reserve(256);

	for (uint32_t i = 0; i < numLittleFiles; ++i)
	{
		uint8_t entryHeader[8];
		if (fp->read(entryHeader, 8) != 8)
		{
			delete archiveFile;
			fp->close();
			return NULL;
		}

		const uint32_t fileOffset = readBigEndianU32(entryHeader);
		const uint32_t fileSize = readBigEndianU32(entryHeader + 4);

		if (static_cast<uint64_t>(fileOffset) + static_cast<uint64_t>(fileSize) > actualFileSize)
		{
			DEBUG_LOG(("LinuxBIGFileSystem::openArchiveFile - entry %u out of bounds in %s (offset=%u size=%u total=%llu)\n",
				i, filename, fileOffset, fileSize, static_cast<unsigned long long>(actualFileSize)));
			delete archiveFile;
			fp->close();
			return NULL;
		}

		pathBuf.clear();
		bool gotNull = false;
		for (std::size_t k = 0; k < kMaxArchiveEntryPathBytes; ++k)
		{
			char ch = 0;
			if (fp->read(&ch, 1) != 1)
			{
				break;
			}
			if (ch == '\0')
			{
				gotNull = true;
				break;
			}
			pathBuf.push_back(ch);
		}

		if (!gotNull || pathBuf.empty())
		{
			delete archiveFile;
			fp->close();
			return NULL;
		}

		std::size_t sepPos = pathBuf.find_last_of("\\/");
		std::string dirPart;
		std::string filePart;
		if (sepPos != std::string::npos)
		{
			dirPart = pathBuf.substr(0, sepPos + 1);
			filePart = pathBuf.substr(sepPos + 1);
		}
		else
		{
			filePart = pathBuf;
		}

		ArchivedFileInfo fileInfo;
		fileInfo.m_archiveFilename = archiveFileName;
		fileInfo.m_offset = static_cast<UnsignedInt>(fileOffset);
		fileInfo.m_size = static_cast<UnsignedInt>(fileSize);
		fileInfo.m_filename = filePart.c_str();
		fileInfo.m_filename.toLower();

		AsciiString dirAscii(dirPart.c_str());
		archiveFile->addEntry(dirAscii, &fileInfo);
	}

	archiveFile->attachFile(fp);
	return archiveFile;
}

void LinuxBIGFileSystem::pruneArchiveFromDirectory(ArchivedDirectoryInfo &dirInfo, const AsciiString &archiveKey)
{
	for (auto it = dirInfo.m_files.begin(); it != dirInfo.m_files.end();)
	{
		if (it->second == archiveKey)
		{
			it = dirInfo.m_files.erase(it);
		}
		else
		{
			++it;
		}
	}

	for (auto it = dirInfo.m_directories.begin(); it != dirInfo.m_directories.end();)
	{
		pruneArchiveFromDirectory(it->second, archiveKey);
		if (it->second.m_files.empty() && it->second.m_directories.empty())
		{
			it = dirInfo.m_directories.erase(it);
		}
		else
		{
			++it;
		}
	}
}

void LinuxBIGFileSystem::closeArchiveFile(const Char *filename)
{
	if (filename == NULL || filename[0] == '\0')
	{
		return;
	}

	ArchiveFileMap::iterator it = m_archiveFileMap.find(AsciiString(filename));
	if (it == m_archiveFileMap.end())
	{
		const std::string targetNorm = normalizePathForCompare(filename);
		const std::string targetBase = extractBasename(filename);
		for (auto scan = m_archiveFileMap.begin(); scan != m_archiveFileMap.end(); ++scan)
		{
			const std::string keyNorm = normalizePathForCompare(scan->first.str());
			const std::string keyBase = extractBasename(scan->first.str());
			if (strcasecmp(keyNorm.c_str(), targetNorm.c_str()) == 0 ||
			    strcasecmp(keyBase.c_str(), targetBase.c_str()) == 0)
			{
				it = scan;
				break;
			}
		}
	}

	if (it == m_archiveFileMap.end())
	{
		return;
	}

	const std::string baseName = extractBasename(it->first.str());
	if (strcasecmp(baseName.c_str(), MUSIC_BIG) == 0 && TheAudio != NULL)
	{
		TheAudio->stopAudio(AudioAffect_Music);
	}

	pruneArchiveFromDirectory(m_rootDirectory, it->first);

	delete it->second;
	m_archiveFileMap.erase(it);
}

void LinuxBIGFileSystem::closeAllArchiveFiles(void)
{
	for (auto &pair : m_archiveFileMap)
	{
		delete pair.second;
	}
	m_archiveFileMap.clear();
	m_rootDirectory.clear();
}

void LinuxBIGFileSystem::closeAllFiles(void)
{
	for (auto &pair : m_archiveFileMap)
	{
		if (pair.second != NULL)
		{
			pair.second->closeAllFiles();
		}
	}
}

File *LinuxBIGFileSystem::openFile(const Char *filename, Int access)
{
	if (filename == NULL || filename[0] == '\0')
	{
		return NULL;
	}

	File *file = ArchiveFileSystem::openFile(filename, access);
	if (file != NULL)
	{
		return file;
	}

	// Fallback for entries whose path contains dotted directory names or extensionless filenames.
	for (auto &pair : m_archiveFileMap)
	{
		if (pair.second != NULL)
		{
			file = pair.second->openFile(filename, access);
			if (file != NULL)
			{
				return file;
			}
		}
	}

	return NULL;
}

Bool LinuxBIGFileSystem::doesFileExist(const Char *filename) const
{
	if (filename == NULL || filename[0] == '\0')
	{
		return FALSE;
	}

	if (ArchiveFileSystem::doesFileExist(filename))
	{
		return TRUE;
	}

	AsciiString query(filename);
	for (const auto &pair : m_archiveFileMap)
	{
		const LinuxBIGFile *bigFile = dynamic_cast<const LinuxBIGFile *>(pair.second);
		if (bigFile != NULL && bigFile->findArchivedFileInfo(query) != NULL)
		{
			return TRUE;
		}
	}

	return FALSE;
}

Bool LinuxBIGFileSystem::loadBigFilesFromDirectory(AsciiString dir, AsciiString fileMask, Bool overwrite)
{
	if (TheLocalFileSystem == NULL)
	{
		return FALSE;
	}

	FilenameList filenameList;
	TheLocalFileSystem->getFileListInDirectory(dir, AsciiString(""), fileMask, filenameList, TRUE);

	Bool actuallyAdded = FALSE;
	for (FilenameListIter it = filenameList.begin(); it != filenameList.end(); ++it)
	{
		ArchiveFile *archiveFile = openArchiveFile((*it).str());
		if (archiveFile != NULL)
		{
			auto existing = m_archiveFileMap.find(*it);
			if (existing != m_archiveFileMap.end())
			{
				pruneArchiveFromDirectory(m_rootDirectory, existing->first);
				delete existing->second;
				m_archiveFileMap.erase(existing);
			}

			loadIntoDirectoryTree(archiveFile, *it, overwrite);
			m_archiveFileMap[*it] = archiveFile;
			actuallyAdded = TRUE;
		}
	}

	return actuallyAdded;
}

Bool LinuxBIGFileSystem::loadArchivesFromDirectory(AsciiString dir, AsciiString fileMask, Bool overwrite)
{
	return loadBigFilesFromDirectory(dir, fileMask, overwrite);
}

void LinuxBIGFileSystem::getFileListInDirectory(
	const AsciiString &currentDirectory,
	const AsciiString &originalDirectory,
	const AsciiString &searchName,
	FilenameList &filenameList,
	Bool searchSubdirectories) const
{
	AsciiString dir = originalDirectory;
	if (dir.isNotEmpty())
	{
		while (dir.endsWith("/"))
		{
			dir.removeLastChar();
		}
		if (dir.isNotEmpty() && !dir.endsWith("\\"))
		{
			dir.concat('\\');
		}
	}
	ArchiveFileSystem::getFileListInDirectory(currentDirectory, dir, searchName, filenameList, searchSubdirectories);
}
