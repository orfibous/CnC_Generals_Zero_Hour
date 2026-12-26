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

// LinuxLocalFileSystem.cpp ///////////////////////////////////////////////////
// Linux native LocalFileSystem with backslash normalization and cached
// case-insensitive path resolution.
///////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"
#include "Common/AsciiString.h"
#include "Common/GameMemory.h"
#include "LinuxDevice/Common/LinuxLocalFile.h"
#include "LinuxDevice/Common/LinuxLocalFileSystem.h"

#include <cctype>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <dirent.h>
#include <set>
#include <string>
#include <sys/stat.h>
#include <sys/types.h>
#include <utility>
#include <vector>

namespace
{

constexpr uint64_t kWindowsEpochOffsetSeconds = 11644473600ULL;
constexpr uint64_t kFileTimeTicksPerSecond = 10000000ULL;

std::string toLowerAscii(const std::string &input)
{
	std::string out;
	out.reserve(input.size());
	for (char c : input)
	{
		out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
	}
	return out;
}

std::string normalizeSeparators(const Char *rawPath)
{
	if (rawPath == NULL || rawPath[0] == '\0')
	{
		return std::string();
	}

	std::string out;
	out.reserve(std::strlen(rawPath));

	bool prevSlash = false;
	for (const char *p = rawPath; *p != '\0'; ++p)
	{
		char c = (*p == '\\') ? '/' : *p;
		if (c == '/')
		{
			if (!prevSlash)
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

	while (out.size() > 1 && out.back() == '/')
	{
		out.pop_back();
	}

	return out;
}

std::string parentDirectoryOf(const std::string &normalizedPath)
{
	std::size_t pos = normalizedPath.find_last_of('/');
	if (pos == std::string::npos)
	{
		return ".";
	}
	if (pos == 0)
	{
		return "/";
	}
	return normalizedPath.substr(0, pos);
}

std::string joinPath(const std::string &base, const std::string &component)
{
	if (base.empty() || base == ".")
	{
		return component;
	}
	if (base == "/")
	{
		return "/" + component;
	}
	return base + "/" + component;
}

bool timespecEqual(const struct timespec &a, const struct timespec &b)
{
	return a.tv_sec == b.tv_sec && a.tv_nsec == b.tv_nsec;
}

bool wildcardMatchNoCase(const char *pattern, const char *text)
{
	if (pattern == NULL || pattern[0] == '\0' || text == NULL)
	{
		return false;
	}

	// Match Windows FindFirstFile semantics where "*.*" matches all files including extensionless ones.
	if (std::strcmp(pattern, "*.*") == 0)
	{
		return true;
	}

	const char *p = pattern;
	const char *t = text;
	const char *starPattern = NULL;
	const char *starText = NULL;

	while (*t != '\0')
	{
		if (*p == '*')
		{
			starPattern = p++;
			starText = t;
		}
		else if (*p == '?' ||
		         std::tolower(static_cast<unsigned char>(*p)) ==
		             std::tolower(static_cast<unsigned char>(*t)))
		{
			++p;
			++t;
		}
		else if (starPattern != NULL)
		{
			p = starPattern + 1;
			t = ++starText;
		}
		else
		{
			return false;
		}
	}

	while (*p == '*')
	{
		++p;
	}

	return *p == '\0';
}

void scanDirectoryRecursive(
	const std::string &diskDir,
	const std::string &outputPrefix,
	const char *pattern,
	FilenameList &filenameList,
	Bool searchSubdirectories,
	std::set<std::pair<dev_t, ino_t> > &visitedDirs)
{
	struct stat dirStat;
	if (::stat(diskDir.c_str(), &dirStat) != 0 || !S_ISDIR(dirStat.st_mode))
	{
		return;
	}

	std::pair<dev_t, ino_t> dirId(dirStat.st_dev, dirStat.st_ino);
	if (!visitedDirs.insert(dirId).second)
	{
		return;
	}

	DIR *dp = ::opendir(diskDir.c_str());
	if (dp == NULL)
	{
		return;
	}

	std::vector<std::string> subdirs;
	struct dirent *de = NULL;
	while ((de = ::readdir(dp)) != NULL)
	{
		const char *name = de->d_name;
		if (std::strcmp(name, ".") == 0 || std::strcmp(name, "..") == 0)
		{
			continue;
		}

		std::string fullDiskPath = joinPath(diskDir, name);
		bool isDir = false;
#ifdef _DIRENT_HAVE_D_TYPE
		if (de->d_type == DT_DIR)
		{
			isDir = true;
		}
		else if (de->d_type == DT_REG)
		{
			isDir = false;
		}
		else
#endif
		{
			struct stat entryStat;
			if (::stat(fullDiskPath.c_str(), &entryStat) != 0)
			{
				continue;
			}
			isDir = S_ISDIR(entryStat.st_mode);
		}

		if (isDir)
		{
			if (searchSubdirectories)
			{
				subdirs.emplace_back(name);
			}
		}
		else
		{
			if (wildcardMatchNoCase(pattern, name))
			{
				std::string outPath = outputPrefix + name;
				AsciiString asciiName(outPath.c_str());
				if (filenameList.find(asciiName) == filenameList.end())
				{
					filenameList.insert(asciiName);
				}
			}
		}
	}

	::closedir(dp);

	if (searchSubdirectories)
	{
		for (const std::string &sub : subdirs)
		{
			std::string nextDisk = joinPath(diskDir, sub);
			std::string nextPrefix = outputPrefix + sub + "/";
			scanDirectoryRecursive(nextDisk, nextPrefix, pattern, filenameList, searchSubdirectories, visitedDirs);
		}
	}
}

} // anonymous namespace

LocalFileSystem *CreateLinuxLocalFileSystem(void)
{
	return NEW LinuxLocalFileSystem;
}

LinuxLocalFileSystem::LinuxLocalFileSystem()
	: LocalFileSystem()
{
}

LinuxLocalFileSystem::~LinuxLocalFileSystem()
{
}

void LinuxLocalFileSystem::init()
{
	invalidateCache(NULL);
}

void LinuxLocalFileSystem::reset()
{
	invalidateCache(NULL);
}

void LinuxLocalFileSystem::update()
{
}

void LinuxLocalFileSystem::invalidateCache(const Char *directory)
{
	std::lock_guard<std::mutex> lock(m_cacheMutex);
	if (directory == NULL || directory[0] == '\0')
	{
		m_dirCache.clear();
		return;
	}

	std::string key = normalizeSeparators(directory);
	if (key.empty())
	{
		key = ".";
	}
	m_dirCache.erase(key);
}

const LinuxLocalFileSystem::DirCacheEntry *LinuxLocalFileSystem::getOrLoadDirCacheLocked(
	const std::string &dirPath,
	Bool forceRefresh) const
{
	const std::string key = dirPath.empty() ? std::string(".") : dirPath;

	struct stat st;
	if (::stat(key.c_str(), &st) != 0 || !S_ISDIR(st.st_mode))
	{
		m_dirCache.erase(key);
		return NULL;
	}

	auto it = m_dirCache.find(key);
	if (!forceRefresh && it != m_dirCache.end() && it->second.hasMtime &&
	    timespecEqual(it->second.mtime, st.st_mtim))
	{
		return &it->second;
	}

	DIR *dp = ::opendir(key.c_str());
	if (dp == NULL)
	{
		m_dirCache.erase(key);
		return NULL;
	}

	DirCacheEntry entry;
	entry.mtime = st.st_mtim;
	entry.hasMtime = TRUE;

	struct dirent *de = NULL;
	while ((de = ::readdir(dp)) != NULL)
	{
		const char *name = de->d_name;
		if (std::strcmp(name, ".") == 0 || std::strcmp(name, "..") == 0)
		{
			continue;
		}
		std::string actualName(name);
		std::string lowerName = toLowerAscii(actualName);
		auto existing = entry.entries.find(lowerName);
		if (existing == entry.entries.end() || actualName < existing->second)
		{
			entry.entries[lowerName] = actualName;
		}
	}

	::closedir(dp);

	auto inserted = m_dirCache.insert_or_assign(key, std::move(entry));
	return &inserted.first->second;
}

std::string LinuxLocalFileSystem::lookupComponentLocked(
	const std::string &dirPath,
	const std::string &component,
	Bool &found) const
{
	found = FALSE;
	const DirCacheEntry *cache = getOrLoadDirCacheLocked(dirPath, FALSE);
	if (cache == NULL)
	{
		return component;
	}

	const std::string lower = toLowerAscii(component);
	auto it = cache->entries.find(lower);
	if (it != cache->entries.end())
	{
		found = TRUE;
		return it->second;
	}

	return component;
}

std::string LinuxLocalFileSystem::resolvePath(const Char *path, Bool *outExists) const
{
	if (outExists != NULL)
	{
		*outExists = FALSE;
	}

	std::string normalized = normalizeSeparators(path);
	if (normalized.empty())
	{
		return std::string();
	}

	struct stat st;
	if (::stat(normalized.c_str(), &st) == 0)
	{
		if (outExists != NULL)
		{
			*outExists = TRUE;
		}
		return normalized;
	}

	const bool isAbsolute = (normalized[0] == '/');
	std::string current = isAbsolute ? "/" : "";
	bool prefixExists = true;

	std::size_t pos = isAbsolute ? 1 : 0;
	while (pos < normalized.size())
	{
		std::size_t slash = normalized.find('/', pos);
		std::string component = (slash == std::string::npos)
			? normalized.substr(pos)
			: normalized.substr(pos, slash - pos);
		pos = (slash == std::string::npos) ? normalized.size() : (slash + 1);

		if (component.empty() || component == ".")
		{
			continue;
		}

		if (component == "..")
		{
			current = joinPath(current, component);
			continue;
		}

		if (!prefixExists)
		{
			current = joinPath(current, component);
			continue;
		}

		std::string exactCandidate = joinPath(current, component);
		if (::stat(exactCandidate.c_str(), &st) == 0)
		{
			current = exactCandidate;
			continue;
		}

		Bool matched = FALSE;
		std::string matchedName;
		{
			std::lock_guard<std::mutex> lock(m_cacheMutex);
			matchedName = lookupComponentLocked(current.empty() ? std::string(".") : current, component, matched);
		}

		if (matched)
		{
			current = joinPath(current, matchedName);
		}
		else
		{
			prefixExists = false;
			current = exactCandidate;
		}
	}

	if (current.empty())
	{
		current = isAbsolute ? "/" : ".";
	}

	if (prefixExists && ::stat(current.c_str(), &st) == 0)
	{
		if (outExists != NULL)
		{
			*outExists = TRUE;
		}
	}

	return current;
}

File *LinuxLocalFileSystem::openFile(const Char *filename, Int access)
{
	if (filename == NULL || filename[0] == '\0')
	{
		return NULL;
	}

	const Bool isWriteAccess = BitTest(access, File::WRITE) || BitTest(access, File::CREATE);
	if (isWriteAccess)
	{
		std::string normalized = normalizeSeparators(filename);
		std::string parentDir = parentDirectoryOf(normalized);
		if (!parentDir.empty() && parentDir != "." && parentDir != "/")
		{
			createDirectory(AsciiString(parentDir.c_str()));
		}
	}

	Bool exists = FALSE;
	std::string resolved = resolvePath(filename, &exists);
	if (resolved.empty())
	{
		return NULL;
	}

	LinuxLocalFile *file = newInstance(LinuxLocalFile);
	if (file->open(resolved.c_str(), access) == FALSE)
	{
		file->close();
		file->deleteInstance();
		return NULL;
	}

	file->deleteOnClose();

	if (isWriteAccess || BitTest(access, File::TRUNCATE) || BitTest(access, File::APPEND))
	{
		std::string parentDir = parentDirectoryOf(resolved);
		invalidateCache(parentDir.c_str());
	}

	return file;
}

Bool LinuxLocalFileSystem::doesFileExist(const Char *filename) const
{
	if (filename == NULL || filename[0] == '\0')
	{
		return FALSE;
	}

	Bool exists = FALSE;
	resolvePath(filename, &exists);
	return exists;
}

void LinuxLocalFileSystem::getFileListInDirectory(
	const AsciiString &currentDirectory,
	const AsciiString &originalDirectory,
	const AsciiString &searchName,
	FilenameList &filenameList,
	Bool searchSubdirectories) const
{
	if (searchName.isEmpty())
	{
		return;
	}

	std::string orig = normalizeSeparators(originalDirectory.str());
	std::string curr = normalizeSeparators(currentDirectory.str());

	std::string combined;
	if (orig.empty())
	{
		combined = curr;
	}
	else if (curr.empty())
	{
		combined = orig;
	}
	else
	{
		while (!curr.empty() && curr.front() == '/')
		{
			curr.erase(curr.begin());
		}
		combined = joinPath(orig, curr);
	}

	std::string diskDir;
	std::string outputPrefix;
	if (combined.empty() || combined == ".")
	{
		diskDir = ".";
		outputPrefix.clear();
	}
	else
	{
		Bool exists = FALSE;
		diskDir = resolvePath(combined.c_str(), &exists);
		if (!exists)
		{
			return;
		}
		outputPrefix = (diskDir == "/") ? "/" : (diskDir + "/");
	}

	std::set<std::pair<dev_t, ino_t> > visitedDirs;
	scanDirectoryRecursive(diskDir, outputPrefix, searchName.str(), filenameList, searchSubdirectories, visitedDirs);
}

Bool LinuxLocalFileSystem::getFileInfo(const AsciiString &filename, FileInfo *fileInfo) const
{
	if (fileInfo == NULL || filename.isEmpty())
	{
		return FALSE;
	}

	Bool exists = FALSE;
	std::string resolved = resolvePath(filename.str(), &exists);
	if (!exists || resolved.empty())
	{
		return FALSE;
	}

	struct stat st;
	if (::stat(resolved.c_str(), &st) != 0)
	{
		return FALSE;
	}

	const uint64_t fileSize = (st.st_size >= 0) ? static_cast<uint64_t>(st.st_size) : 0ULL;
	fileInfo->sizeHigh = static_cast<Int>((fileSize >> 32) & 0xFFFFFFFFULL);
	fileInfo->sizeLow = static_cast<Int>(fileSize & 0xFFFFFFFFULL);

	const int64_t sec = static_cast<int64_t>(st.st_mtim.tv_sec);
	const uint64_t epochSec = (sec >= 0) ? (static_cast<uint64_t>(sec) + kWindowsEpochOffsetSeconds) : kWindowsEpochOffsetSeconds;
	const uint64_t fileTime = epochSec * kFileTimeTicksPerSecond +
	                          static_cast<uint64_t>(st.st_mtim.tv_nsec) / 100ULL;
	fileInfo->timestampHigh = static_cast<Int>((fileTime >> 32) & 0xFFFFFFFFULL);
	fileInfo->timestampLow = static_cast<Int>(fileTime & 0xFFFFFFFFULL);

	return TRUE;
}

Bool LinuxLocalFileSystem::createDirectory(AsciiString directory)
{
	std::string normalized = normalizeSeparators(directory.str());
	if (normalized.empty())
	{
		return FALSE;
	}

	const bool isAbsolute = (normalized[0] == '/');
	std::string current = isAbsolute ? "/" : "";

	std::size_t pos = isAbsolute ? 1 : 0;
	while (pos < normalized.size())
	{
		std::size_t slash = normalized.find('/', pos);
		std::string component = (slash == std::string::npos)
			? normalized.substr(pos)
			: normalized.substr(pos, slash - pos);
		pos = (slash == std::string::npos) ? normalized.size() : (slash + 1);

		if (component.empty() || component == ".")
		{
			continue;
		}

		if (component == "..")
		{
			current = joinPath(current, component);
			continue;
		}

		std::string parentDir = current.empty() ? std::string(".") : current;
		std::string candidate = joinPath(current, component);

		struct stat st;
		if (::stat(candidate.c_str(), &st) == 0)
		{
			if (!S_ISDIR(st.st_mode))
			{
				return FALSE;
			}
			current = candidate;
			continue;
		}

		// Reuse existing case-insensitive directory component if present.
		Bool matched = FALSE;
		std::string matchedName;
		{
			std::lock_guard<std::mutex> lock(m_cacheMutex);
			matchedName = lookupComponentLocked(parentDir, component, matched);
		}
		if (matched)
		{
			std::string resolvedCandidate = joinPath(current, matchedName);
			if (::stat(resolvedCandidate.c_str(), &st) == 0 && S_ISDIR(st.st_mode))
			{
				current = resolvedCandidate;
				continue;
			}
		}

		if (::mkdir(candidate.c_str(), 0755) != 0)
		{
			if (errno != EEXIST || ::stat(candidate.c_str(), &st) != 0 || !S_ISDIR(st.st_mode))
			{
				return FALSE;
			}
		}

		invalidateCache(parentDir.c_str());
		invalidateCache(candidate.c_str());
		current = candidate;
	}

	return TRUE;
}
