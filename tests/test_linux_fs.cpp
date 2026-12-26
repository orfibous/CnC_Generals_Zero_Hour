// Standalone unit tests for LinuxLocalFileSystem, LinuxBIGFileSystem,
// LinuxCDManager, and LinuxOSDisplay.

#include "PreRTS.h"
#include "Common/ArchiveFile.h"
#include "Common/ArchiveFileSystem.h"
#include "Common/CDManager.h"
#include "Common/FileSystem.h"
#include "Common/LocalFileSystem.h"
#include "Common/NameKeyGenerator.h"
#include "Common/OSDisplay.h"
#include "Common/file.h"
#include "LinuxDevice/Common/LinuxBIGFile.h"
#include "LinuxDevice/Common/LinuxBIGFileSystem.h"
#include "LinuxDevice/Common/LinuxCDManager.h"
#include "LinuxDevice/Common/LinuxLocalFile.h"
#include "LinuxDevice/Common/LinuxLocalFileSystem.h"
#include "LinuxDevice/Common/LinuxOSDisplay.h"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>
#include <vector>

// Required memory manager hooks for standalone tests.
void userMemoryManagerGetDmaParms(Int *count, const PoolInitRec **parms)
{
	static const PoolInitRec pools[] = {
		{"test16", 16, 64, 32},
		{"test64", 64, 64, 32},
		{"test256", 256, 64, 32},
		{"test1024", 1024, 32, 16},
	};
	*count = 4;
	*parms = pools;
}

void userMemoryManagerInitPools() {}

void userMemoryAdjustPoolSize(const char *, Int &initial, Int &overflow)
{
	if (initial <= 0)
	{
		initial = 16;
	}
	if (overflow <= 0)
	{
		overflow = 16;
	}
}

namespace
{

class ScopedTempDir
{
public:
	explicit ScopedTempDir(const char *prefix)
	{
		std::string tmpl = std::string("/tmp/") + prefix + "-XXXXXX";
		std::vector<char> buf(tmpl.begin(), tmpl.end());
		buf.push_back('\0');
		char *created = ::mkdtemp(buf.data());
		assert(created != NULL);
		m_path = created;
	}

	~ScopedTempDir()
	{
		if (!m_path.empty())
		{
			std::error_code ec;
			std::filesystem::remove_all(m_path, ec);
		}
	}

	const std::string &path() const { return m_path; }

private:
	std::string m_path;
};

class ScopedCwd
{
public:
	explicit ScopedCwd(const std::string &target)
	{
		std::error_code ec;
		m_previous = std::filesystem::current_path(ec);
		assert(!ec);
		std::filesystem::current_path(target, ec);
		assert(!ec);
	}

	~ScopedCwd()
	{
		if (!m_previous.empty())
		{
			std::error_code ec;
			std::filesystem::current_path(m_previous, ec);
		}
	}

private:
	std::filesystem::path m_previous;
};

struct BigArchiveEntry
{
	std::string path;
	std::vector<uint8_t> data;
};

void appendBE32(std::vector<uint8_t> &buf, uint32_t v)
{
	buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
	buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
	buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
	buf.push_back(static_cast<uint8_t>(v & 0xFFu));
}

void appendLE32(std::vector<uint8_t> &buf, uint32_t v)
{
	buf.push_back(static_cast<uint8_t>(v & 0xFFu));
	buf.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
	buf.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
	buf.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
}

void writeBigArchive(
	const std::string &outputPath,
	const char magic[4],
	const std::vector<BigArchiveEntry> &entries)
{
	uint32_t tocSize = 16u;
	for (const auto &entry : entries)
	{
		tocSize += 8u + static_cast<uint32_t>(entry.path.size()) + 1u;
	}

	uint32_t totalSize = tocSize;
	for (const auto &entry : entries)
	{
		totalSize += static_cast<uint32_t>(entry.data.size());
	}

	std::vector<uint8_t> bytes;
	bytes.reserve(totalSize);

	// 16-byte BIG header
	bytes.insert(bytes.end(), magic, magic + 4);
	appendLE32(bytes, totalSize);
	appendBE32(bytes, static_cast<uint32_t>(entries.size()));
	appendBE32(bytes, tocSize);

	// TOC entries
	uint32_t cursor = tocSize;
	for (const auto &entry : entries)
	{
		appendBE32(bytes, cursor);
		appendBE32(bytes, static_cast<uint32_t>(entry.data.size()));
		bytes.insert(bytes.end(), entry.path.begin(), entry.path.end());
		bytes.push_back(0);
		cursor += static_cast<uint32_t>(entry.data.size());
	}
	assert(bytes.size() == tocSize);

	// Payloads
	for (const auto &entry : entries)
	{
		bytes.insert(bytes.end(), entry.data.begin(), entry.data.end());
	}
	assert(bytes.size() == totalSize);

	std::ofstream out(outputPath, std::ios::binary | std::ios::trunc);
	assert(out.is_open());
	out.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
	assert(out.good());
}

bool listContainsNoCase(const FilenameList &list, const char *needle)
{
	std::string normNeedle(needle);
	for (char &c : normNeedle)
	{
		if (c == '\\')
		{
			c = '/';
		}
	}

	for (FilenameList::const_iterator it = list.begin(); it != list.end(); ++it)
	{
		std::string item((*it).str());
		for (char &c : item)
		{
			if (c == '\\')
			{
				c = '/';
			}
		}
		if (strcasecmp(item.c_str(), normNeedle.c_str()) == 0)
		{
			return true;
		}
	}
	return false;
}

void testLocalFileSystem()
{
	ScopedTempDir temp("zh-localfs");
	LinuxLocalFileSystem *fs = static_cast<LinuxLocalFileSystem *>(CreateLinuxLocalFileSystem());
	assert(fs != NULL);
	fs->init();

	// 1. Nested createDirectory with mixed slashes and case-insensitive reuse
	const std::string dir1 = temp.path() + "/data\\SubDir";
	assert(fs->createDirectory(AsciiString(dir1.c_str())));
	assert(fs->doesFileExist((temp.path() + "/DATA/subdir").c_str()));

	const std::string dir2 = temp.path() + "/DATA/subdir/Deep";
	assert(fs->createDirectory(AsciiString(dir2.c_str())));
	assert(std::filesystem::is_directory(temp.path() + "/data/SubDir/Deep"));

	// Opening a directory as a file must fail cleanly.
	assert(fs->openFile((temp.path() + "/data/SubDir").c_str(), File::READ | File::BINARY) == NULL);

	// 2. Write + read round-trip and cache invalidation
	const std::string missingBefore = temp.path() + "/DATA\\SubDir\\TEST.txt";
	assert(!fs->doesFileExist(missingBefore.c_str())); // populates dir cache

	const std::string actualFile = temp.path() + "/data/SubDir/test.txt";
	const char payload[] = "Hello Zero Hour on Linux!\nLine2\n";
	const Int payloadLen = static_cast<Int>(std::strlen(payload));

	File *writer = fs->openFile(actualFile.c_str(), File::WRITE | File::CREATE | File::BINARY);
	assert(writer != NULL);
	assert(writer->write(payload, payloadLen) == payloadLen);
	writer->close();

	// Immediately visible via case-insensitive backslash path (cache invalidated on write).
	assert(fs->doesFileExist(missingBefore.c_str()));

	// File::ONLYNEW must reject overwriting an existing file.
	assert(fs->openFile(missingBefore.c_str(), File::WRITE | File::CREATE | File::ONLYNEW) == NULL);

	// Read back via mixed-case backslash path.
	File *reader = fs->openFile(missingBefore.c_str(), File::READ | File::BINARY);
	assert(reader != NULL);
	assert(reader->size() == payloadLen);
	std::vector<char> readBuf(static_cast<std::size_t>(payloadLen), '\0');
	assert(reader->read(readBuf.data(), payloadLen) == payloadLen);
	assert(std::memcmp(readBuf.data(), payload, static_cast<std::size_t>(payloadLen)) == 0);
	assert(reader->seek(6, File::START) == 6);
	char slice[9] = {};
	assert(reader->read(slice, 9) == 9);
	assert(std::memcmp(slice, "Zero Hour", 9) == 0);
	reader->close();

	// readEntireAndClose test
	File *entire = fs->openFile(missingBefore.c_str(), File::READ | File::BINARY);
	assert(entire != NULL);
	char *entireBuf = entire->readEntireAndClose();
	assert(entireBuf != NULL);
	assert(std::memcmp(entireBuf, payload, static_cast<std::size_t>(payloadLen)) == 0);
	delete[] entireBuf;

	// 3. getFileInfo
	FileInfo info{};
	assert(fs->getFileInfo(AsciiString(missingBefore.c_str()), &info));
	assert(info.sizeHigh == 0);
	assert(info.sizeLow == payloadLen);
	assert(info.timestampHigh != 0);

	// 4. Auto-create parent directory on write with backslash path
	const std::string autoFile = temp.path() + "/Auto\\Nested\\alpha.ini";
	File *f1 = fs->openFile(autoFile.c_str(), File::WRITE | File::CREATE | File::BINARY);
	assert(f1 != NULL);
	assert(f1->write("A=1", 3) == 3);
	f1->close();

	File *f2 = fs->openFile((temp.path() + "/Auto/Nested/BETA.INI").c_str(), File::WRITE | File::CREATE | File::BINARY);
	assert(f2 != NULL);
	assert(f2->write("B=2", 3) == 3);
	f2->close();

	File *f3 = fs->openFile((temp.path() + "/Auto/Nested/Sub/gamma.ini").c_str(), File::WRITE | File::CREATE | File::BINARY);
	assert(f3 != NULL);
	assert(f3->write("G=3", 3) == 3);
	f3->close();

	File *f4 = fs->openFile((temp.path() + "/Auto/Nested/file1.txt").c_str(), File::WRITE | File::CREATE | File::BINARY);
	assert(f4 != NULL);
	f4->close();

	File *f5 = fs->openFile((temp.path() + "/Auto/Nested/file10.txt").c_str(), File::WRITE | File::CREATE | File::BINARY);
	assert(f5 != NULL);
	f5->close();

	// Non-recursive *.ini search via case-insensitive backslash directory path
	FilenameList nonRec;
	fs->getFileListInDirectory(
		AsciiString(""),
		AsciiString((temp.path() + "/auto\\NESTED").c_str()),
		AsciiString("*.ini"),
		nonRec,
		FALSE);
	assert(nonRec.size() == 2);
	assert(listContainsNoCase(nonRec, (temp.path() + "/Auto/Nested/alpha.ini").c_str()));
	assert(listContainsNoCase(nonRec, (temp.path() + "/Auto/Nested/BETA.INI").c_str()));

	// Recursive *.INI search using currentDirectory parameter convention
	FilenameList rec;
	fs->getFileListInDirectory(
		AsciiString((temp.path() + "/auto/nested/").c_str()),
		AsciiString(""),
		AsciiString("*.INI"),
		rec,
		TRUE);
	assert(rec.size() == 3);
	assert(listContainsNoCase(rec, (temp.path() + "/Auto/Nested/alpha.ini").c_str()));
	assert(listContainsNoCase(rec, (temp.path() + "/Auto/Nested/BETA.INI").c_str()));
	assert(listContainsNoCase(rec, (temp.path() + "/Auto/Nested/Sub/gamma.ini").c_str()));

	// Single-char wildcard '?'
	FilenameList qList;
	fs->getFileListInDirectory(
		AsciiString(""),
		AsciiString((temp.path() + "/Auto/Nested").c_str()),
		AsciiString("FILE?.txt"),
		qList,
		FALSE);
	assert(qList.size() == 1);
	assert(listContainsNoCase(qList, (temp.path() + "/Auto/Nested/file1.txt").c_str()));

	fs->reset();
	delete fs;
}

void testBigFileSystemAndUnifiedFileSystem()
{
	ScopedTempDir temp("zh-bigfs");
	ScopedCwd cwd(temp.path());

	TheNameKeyGenerator = NEW NameKeyGenerator;
	TheNameKeyGenerator->init();

	TheLocalFileSystem = CreateLinuxLocalFileSystem();
	TheLocalFileSystem->init();

	LinuxBIGFileSystem *bigFS = static_cast<LinuxBIGFileSystem *>(CreateLinuxBIGFileSystem());
	TheArchiveFileSystem = bigFS;

	TheFileSystem = NEW FileSystem;

	// Prepare payloads
	const std::string iniText = "GameData\n  MaxFPS = 60\nEnd\n";
	std::vector<uint8_t> iniBytes(iniText.begin(), iniText.end());

	std::vector<uint8_t> binBytes(256);
	for (std::size_t i = 0; i < binBytes.size(); ++i)
	{
		binBytes[i] = static_cast<uint8_t>((i * 37u + 13u) & 0xFFu);
	}

	const std::string archiveSharedText = "FROM_ARCHIVE=1\n";
	std::vector<uint8_t> archiveSharedBytes(archiveSharedText.begin(), archiveSharedText.end());

	const std::string tgaPayload = "TGA_HEADER_PAYLOAD_DATA";
	std::vector<uint8_t> tgaBytes(tgaPayload.begin(), tgaPayload.end());

	const std::string mapPayload = "MAP_BIG4_CONTENT_OK";
	std::vector<uint8_t> mapBytes(mapPayload.begin(), mapPayload.end());

	const std::string readmePayload = "EXTENSIONLESS_BIG4_ENTRY";
	std::vector<uint8_t> readmeBytes(readmePayload.begin(), readmePayload.end());

	// Create BIGF archive
	const std::string bigDir = temp.path() + "/Archives";
	assert(TheLocalFileSystem->createDirectory(AsciiString(bigDir.c_str())));

	const std::string packOnePath = bigDir + "/PackOne.big";
	writeBigArchive(packOnePath, "BIGF", {
		{"Data\\INI\\TestConfig.ini", iniBytes},
		{"Data\\Binary\\Payload.bin", binBytes},
		{"Art\\Textures\\UnitTex.TGA", tgaBytes},
		{"Data\\INI\\Shared.ini", archiveSharedBytes},
	});

	// Create BIG4 archive with uppercase extension
	const std::string packTwoPath = bigDir + "/PackTwo.BIG";
	writeBigArchive(packTwoPath, "BIG4", {
		{"Data\\Maps\\Skirmish.map", mapBytes},
		{"Data\\NoExtDir\\README", readmeBytes},
	});

	// Create invalid & truncated archives to ensure parser rejects them cleanly
	{
		std::ofstream bad(bigDir + "/BadMagic.bad", std::ios::binary);
		bad << "NOPE0123456789ABCDEF";
	}
	assert(bigFS->openArchiveFile((bigDir + "/BadMagic.bad").c_str()) == NULL);
	{
		std::ofstream trunc(bigDir + "/Trunc.bad", std::ios::binary);
		trunc.write("BIGF\x10\x00\x00\x00\x00\x00\x00\x05\x00\x00\x00\x10", 16);
	}
	assert(bigFS->openArchiveFile((bigDir + "/Trunc.bad").c_str()) == NULL);

	// Mount archives from directory
	assert(bigFS->loadArchivesFromDirectory(AsciiString(bigDir.c_str()), AsciiString("*.big"), FALSE));

	// Verify case-insensitive lookup with forward slashes & backslashes
	assert(bigFS->doesFileExist("data/ini/testconfig.ini"));
	assert(bigFS->doesFileExist("DATA\\INI\\TESTCONFIG.INI"));
	assert(bigFS->doesFileExist("data/binary/payload.bin"));
	assert(bigFS->doesFileExist("art/textures/unittex.tga"));
	assert(bigFS->doesFileExist("data/maps/skirmish.map"));
	assert(bigFS->doesFileExist("DATA/NOEXTDIR/readme"));
	assert(!bigFS->doesFileExist("data/ini/does_not_exist.ini"));

	// Verify exact INI payload via RAMFile
	{
		File *f = bigFS->openFile("data/ini/testconfig.ini", File::READ | File::BINARY);
		assert(f != NULL);
		assert(f->size() == static_cast<Int>(iniBytes.size()));
		std::vector<uint8_t> buf(iniBytes.size());
		assert(f->read(buf.data(), static_cast<Int>(buf.size())) == static_cast<Int>(buf.size()));
		assert(buf == iniBytes);
		f->close();
	}

	// Verify exact binary payload via File::STREAMING (StreamingArchiveFile)
	{
		File *f = bigFS->openFile("DATA/BINARY/PAYLOAD.BIN", File::READ | File::BINARY | File::STREAMING);
		assert(f != NULL);
		assert(f->size() == static_cast<Int>(binBytes.size()));
		std::vector<uint8_t> part1(64);
		assert(f->read(part1.data(), 64) == 64);
		assert(std::memcmp(part1.data(), binBytes.data(), 64) == 0);
		assert(f->seek(128, File::START) == 128);
		std::vector<uint8_t> part2(128);
		assert(f->read(part2.data(), 128) == 128);
		assert(std::memcmp(part2.data(), binBytes.data() + 128, 128) == 0);
		assert(f->seek(-16, File::END) == 240);
		std::vector<uint8_t> tail(16);
		assert(f->read(tail.data(), 16) == 16);
		assert(std::memcmp(tail.data(), binBytes.data() + 240, 16) == 0);
		f->close();
	}

	// Verify BIG4 archive entry & extensionless entry
	{
		File *f = bigFS->openFile("data/maps/skirmish.map", File::READ | File::BINARY);
		assert(f != NULL);
		std::vector<uint8_t> buf(mapBytes.size());
		assert(f->read(buf.data(), static_cast<Int>(buf.size())) == static_cast<Int>(buf.size()));
		assert(buf == mapBytes);
		f->close();

		File *r = bigFS->openFile("data/noextdir/README", File::READ | File::BINARY);
		assert(r != NULL);
		std::vector<uint8_t> rbuf(readmeBytes.size());
		assert(r->read(rbuf.data(), static_cast<Int>(rbuf.size())) == static_cast<Int>(rbuf.size()));
		assert(rbuf == readmeBytes);
		r->close();
	}

	// Verify ArchiveFileSystem::getFileInfo & getFileListInDirectory
	{
		FileInfo info{};
		assert(bigFS->getFileInfo(AsciiString("data/binary/payload.bin"), &info));
		assert(info.sizeHigh == 0);
		assert(info.sizeLow == static_cast<Int>(binBytes.size()));

		FilenameList archList;
		bigFS->getFileListInDirectory(AsciiString(""), AsciiString("Data/INI"), AsciiString("*.ini"), archList, TRUE);
		assert(archList.size() == 2);
		assert(listContainsNoCase(archList, "Data/INI/testconfig.ini"));
		assert(listContainsNoCase(archList, "Data/INI/shared.ini"));
	}

	// Create a local file overriding Data\INI\Shared.ini and an extra local-only file
	const std::string localSharedText = "FROM_LOCAL_OVERRIDE=99\n";
	{
		File *lf = TheLocalFileSystem->openFile("Data/INI/Shared.ini", File::WRITE | File::CREATE | File::BINARY);
		assert(lf != NULL);
		assert(lf->write(localSharedText.data(), static_cast<Int>(localSharedText.size())) ==
		       static_cast<Int>(localSharedText.size()));
		lf->close();

		File *lo = TheLocalFileSystem->openFile("Data/INI/LocalOnly.ini", File::WRITE | File::CREATE | File::BINARY);
		assert(lo != NULL);
		assert(lo->write("LOCAL=1", 7) == 7);
		lo->close();
	}

	// Verify unified TheFileSystem resolves BOTH local files (with priority) AND BIG entries!
	assert(TheFileSystem->doesFileExist("data/ini/testconfig.ini"));
	assert(TheFileSystem->doesFileExist("DATA\\INI\\LocalOnly.ini"));
	assert(TheFileSystem->doesFileExist("data/ini/shared.ini"));
	assert(!TheFileSystem->doesFileExist("data/ini/nonexistent.ini"));

	{
		// Archive-only entry via TheFileSystem
		File *f = TheFileSystem->openFile("data/ini/testconfig.ini", File::READ | File::BINARY);
		assert(f != NULL);
		std::vector<uint8_t> buf(iniBytes.size());
		assert(f->read(buf.data(), static_cast<Int>(buf.size())) == static_cast<Int>(buf.size()));
		assert(buf == iniBytes);
		f->close();

		// Local override takes priority over BIG entry
		File *shared = TheFileSystem->openFile("DATA\\INI\\SHARED.INI", File::READ | File::BINARY);
		assert(shared != NULL);
		std::string sharedBuf(localSharedText.size(), '\0');
		assert(shared->read(&sharedBuf[0], static_cast<Int>(sharedBuf.size())) ==
		       static_cast<Int>(sharedBuf.size()));
		assert(sharedBuf == localSharedText);
		shared->close();

		// Unified getFileInfo
		FileInfo localInfo{};
		assert(TheFileSystem->getFileInfo(AsciiString("data/ini/shared.ini"), &localInfo));
		assert(localInfo.sizeLow == static_cast<Int>(localSharedText.size()));

		FileInfo archiveInfo{};
		assert(TheFileSystem->getFileInfo(AsciiString("data/ini/testconfig.ini"), &archiveInfo));
		assert(archiveInfo.sizeLow == static_cast<Int>(iniBytes.size()));

		// Unified getFileListInDirectory merges local + BIG files
		FilenameList merged;
		TheFileSystem->getFileListInDirectory(AsciiString("Data\\INI\\"), AsciiString("*.ini"), merged, TRUE);
		assert(listContainsNoCase(merged, "Data/INI/LocalOnly.ini"));
		assert(listContainsNoCase(merged, "Data/INI/Shared.ini"));
		assert(listContainsNoCase(merged, "Data/INI/testconfig.ini"));
	}

	// Verify closeArchiveFile removes entries cleanly
	bigFS->closeArchiveFile("PackTwo.BIG");
	assert(!bigFS->doesFileExist("data/maps/skirmish.map"));
	assert(bigFS->doesFileExist("data/ini/testconfig.ini"));

	bigFS->closeAllArchiveFiles();
	assert(!bigFS->doesFileExist("data/ini/testconfig.ini"));

	delete TheFileSystem;
	TheFileSystem = NULL;
	delete TheArchiveFileSystem;
	TheArchiveFileSystem = NULL;
	delete TheLocalFileSystem;
	TheLocalFileSystem = NULL;
	delete TheNameKeyGenerator;
	TheNameKeyGenerator = NULL;
}

void testCDManagerAndOSDisplay()
{
	CDManagerInterface *cd = CreateCDManager();
	assert(cd != NULL);
	TheCDManager = cd;

	cd->init();
	assert(cd->driveCount() == 0);
	assert(cd->getDrive(0) == NULL);

	cd->update();
	cd->reset();

	CDDriveInterface *drive = cd->newDrive("/mnt/generals_virtual");
	assert(drive != NULL);
	assert(cd->driveCount() == 1);
	assert(cd->getDrive(0) == drive);
	assert(drive->getPath() == "/mnt/generals_virtual");
	assert(drive->getDisk() == CD::DISK_1);

	cd->refreshDrives();
	assert(drive->getDisk() == CD::DISK_1);

	cd->destroyAllDrives();
	assert(cd->driveCount() == 0);

	delete cd;
	TheCDManager = NULL;

	// Factory helper smoke test
	CDManagerInterface *cd2 = CreateLinuxCDManager();
	assert(cd2 != NULL);
	delete cd2;

	// Non-blocking OSDisplayWarningBox smoke tests
	assert(OSDisplayWarningBox(
		       AsciiString("TEST:Title"),
		       AsciiString("TEST:WarningMessage"),
		       OSDBT_OK | OSDBT_CANCEL,
		       OSDOF_EXCLAMATIONICON) == OSDBT_OK);
	assert(OSDisplayWarningBox(
		       AsciiString("TEST:ErrorTitle"),
		       AsciiString("TEST:ErrorMessage"),
		       OSDBT_OK,
		       OSDOF_ERRORICON) == OSDBT_OK);
	assert(OSDisplayWarningBox(
		       AsciiString("TEST:CancelOnly"),
		       AsciiString("TEST:CancelMessage"),
		       OSDBT_CANCEL,
		       OSDOF_INFORMATIONICON) == OSDBT_CANCEL);
}

} // anonymous namespace

int main()
{
	initMemoryManager();

	testLocalFileSystem();
	testBigFileSystemAndUnifiedFileSystem();
	testCDManagerAndOSDisplay();

	shutdownMemoryManager();
	assert(!isMemoryManagerOfficiallyInited());
	return 0;
}
