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

#define TEST_ASSERT(expr) do { \
    if (!(expr)) { \
        std::fprintf(stderr, "TEST_ASSERT failed at %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        std::abort(); \
    } \
} while (false)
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
		TEST_ASSERT(created != NULL);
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
		TEST_ASSERT(!ec);
		std::filesystem::current_path(target, ec);
		TEST_ASSERT(!ec);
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
	TEST_ASSERT(bytes.size() == tocSize);

	// Payloads
	for (const auto &entry : entries)
	{
		bytes.insert(bytes.end(), entry.data.begin(), entry.data.end());
	}
	TEST_ASSERT(bytes.size() == totalSize);

	std::ofstream out(outputPath, std::ios::binary | std::ios::trunc);
	TEST_ASSERT(out.is_open());
	out.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
	TEST_ASSERT(out.good());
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
	TEST_ASSERT(fs != NULL);
	fs->init();

	// 1. Nested createDirectory with mixed slashes and case-insensitive reuse
	const std::string dir1 = temp.path() + "/data\\SubDir";
	TEST_ASSERT(fs->createDirectory(AsciiString(dir1.c_str())));
	TEST_ASSERT(fs->doesFileExist((temp.path() + "/DATA/subdir").c_str()));

	const std::string dir2 = temp.path() + "/DATA/subdir/Deep";
	TEST_ASSERT(fs->createDirectory(AsciiString(dir2.c_str())));
	TEST_ASSERT(std::filesystem::is_directory(temp.path() + "/data/SubDir/Deep"));

	// Opening a directory as a file must fail cleanly.
	TEST_ASSERT(fs->openFile((temp.path() + "/data/SubDir").c_str(), File::READ | File::BINARY) == NULL);

	// 2. Write + read round-trip and cache invalidation
	const std::string missingBefore = temp.path() + "/DATA\\SubDir\\TEST.txt";
	TEST_ASSERT(!fs->doesFileExist(missingBefore.c_str())); // populates dir cache

	const std::string actualFile = temp.path() + "/data/SubDir/test.txt";
	const char payload[] = "Hello Zero Hour on Linux!\nLine2\n";
	const Int payloadLen = static_cast<Int>(std::strlen(payload));

	File *writer = fs->openFile(actualFile.c_str(), File::WRITE | File::CREATE | File::BINARY);
	TEST_ASSERT(writer != NULL);
	TEST_ASSERT(writer->write(payload, payloadLen) == payloadLen);
	writer->close();

	// Immediately visible via case-insensitive backslash path (cache invalidated on write).
	TEST_ASSERT(fs->doesFileExist(missingBefore.c_str()));

	// File::ONLYNEW must reject overwriting an existing file.
	TEST_ASSERT(fs->openFile(missingBefore.c_str(), File::WRITE | File::CREATE | File::ONLYNEW) == NULL);

	// Read back via mixed-case backslash path.
	File *reader = fs->openFile(missingBefore.c_str(), File::READ | File::BINARY);
	TEST_ASSERT(reader != NULL);
	TEST_ASSERT(reader->size() == payloadLen);
	std::vector<char> readBuf(static_cast<std::size_t>(payloadLen), '\0');
	TEST_ASSERT(reader->read(readBuf.data(), payloadLen) == payloadLen);
	TEST_ASSERT(std::memcmp(readBuf.data(), payload, static_cast<std::size_t>(payloadLen)) == 0);
	TEST_ASSERT(reader->seek(6, File::START) == 6);
	char slice[9] = {};
	TEST_ASSERT(reader->read(slice, 9) == 9);
	TEST_ASSERT(std::memcmp(slice, "Zero Hour", 9) == 0);
	reader->close();

	// readEntireAndClose test
	File *entire = fs->openFile(missingBefore.c_str(), File::READ | File::BINARY);
	TEST_ASSERT(entire != NULL);
	char *entireBuf = entire->readEntireAndClose();
	TEST_ASSERT(entireBuf != NULL);
	TEST_ASSERT(std::memcmp(entireBuf, payload, static_cast<std::size_t>(payloadLen)) == 0);
	delete[] entireBuf;

	// 3. getFileInfo
	FileInfo info{};
	TEST_ASSERT(fs->getFileInfo(AsciiString(missingBefore.c_str()), &info));
	TEST_ASSERT(info.sizeHigh == 0);
	TEST_ASSERT(info.sizeLow == payloadLen);
	TEST_ASSERT(info.timestampHigh != 0);

	// 4. Auto-create parent directory on write with backslash path
	const std::string autoFile = temp.path() + "/Auto\\Nested\\alpha.ini";
	File *f1 = fs->openFile(autoFile.c_str(), File::WRITE | File::CREATE | File::BINARY);
	TEST_ASSERT(f1 != NULL);
	TEST_ASSERT(f1->write("A=1", 3) == 3);
	f1->close();

	File *f2 = fs->openFile((temp.path() + "/Auto/Nested/BETA.INI").c_str(), File::WRITE | File::CREATE | File::BINARY);
	TEST_ASSERT(f2 != NULL);
	TEST_ASSERT(f2->write("B=2", 3) == 3);
	f2->close();

	File *f3 = fs->openFile((temp.path() + "/Auto/Nested/Sub/gamma.ini").c_str(), File::WRITE | File::CREATE | File::BINARY);
	TEST_ASSERT(f3 != NULL);
	TEST_ASSERT(f3->write("G=3", 3) == 3);
	f3->close();

	File *f4 = fs->openFile((temp.path() + "/Auto/Nested/file1.txt").c_str(), File::WRITE | File::CREATE | File::BINARY);
	TEST_ASSERT(f4 != NULL);
	f4->close();

	File *f5 = fs->openFile((temp.path() + "/Auto/Nested/file10.txt").c_str(), File::WRITE | File::CREATE | File::BINARY);
	TEST_ASSERT(f5 != NULL);
	f5->close();

	// Non-recursive *.ini search via case-insensitive backslash directory path
	FilenameList nonRec;
	fs->getFileListInDirectory(
		AsciiString(""),
		AsciiString((temp.path() + "/auto\\NESTED").c_str()),
		AsciiString("*.ini"),
		nonRec,
		FALSE);
	TEST_ASSERT(nonRec.size() == 2);
	TEST_ASSERT(listContainsNoCase(nonRec, (temp.path() + "/Auto/Nested/alpha.ini").c_str()));
	TEST_ASSERT(listContainsNoCase(nonRec, (temp.path() + "/Auto/Nested/BETA.INI").c_str()));

	// Recursive *.INI search using currentDirectory parameter convention
	FilenameList rec;
	fs->getFileListInDirectory(
		AsciiString((temp.path() + "/auto/nested/").c_str()),
		AsciiString(""),
		AsciiString("*.INI"),
		rec,
		TRUE);
	TEST_ASSERT(rec.size() == 3);
	TEST_ASSERT(listContainsNoCase(rec, (temp.path() + "/Auto/Nested/alpha.ini").c_str()));
	TEST_ASSERT(listContainsNoCase(rec, (temp.path() + "/Auto/Nested/BETA.INI").c_str()));
	TEST_ASSERT(listContainsNoCase(rec, (temp.path() + "/Auto/Nested/Sub/gamma.ini").c_str()));

	// Single-char wildcard '?'
	FilenameList qList;
	fs->getFileListInDirectory(
		AsciiString(""),
		AsciiString((temp.path() + "/Auto/Nested").c_str()),
		AsciiString("FILE?.txt"),
		qList,
		FALSE);
	TEST_ASSERT(qList.size() == 1);
	TEST_ASSERT(listContainsNoCase(qList, (temp.path() + "/Auto/Nested/file1.txt").c_str()));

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
	TEST_ASSERT(TheLocalFileSystem->createDirectory(AsciiString(bigDir.c_str())));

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
	TEST_ASSERT(bigFS->openArchiveFile((bigDir + "/BadMagic.bad").c_str()) == NULL);
	{
		std::ofstream trunc(bigDir + "/Trunc.bad", std::ios::binary);
		trunc.write("BIGF\x10\x00\x00\x00\x00\x00\x00\x05\x00\x00\x00\x10", 16);
	}
	TEST_ASSERT(bigFS->openArchiveFile((bigDir + "/Trunc.bad").c_str()) == NULL);

	// Mount archives from directory
	TEST_ASSERT(bigFS->loadArchivesFromDirectory(AsciiString(bigDir.c_str()), AsciiString("*.big"), FALSE));

	// Verify case-insensitive lookup with forward slashes & backslashes
	TEST_ASSERT(bigFS->doesFileExist("data/ini/testconfig.ini"));
	TEST_ASSERT(bigFS->doesFileExist("DATA\\INI\\TESTCONFIG.INI"));
	TEST_ASSERT(bigFS->doesFileExist("data/binary/payload.bin"));
	TEST_ASSERT(bigFS->doesFileExist("art/textures/unittex.tga"));
	TEST_ASSERT(bigFS->doesFileExist("data/maps/skirmish.map"));
	TEST_ASSERT(bigFS->doesFileExist("DATA/NOEXTDIR/readme"));
	TEST_ASSERT(!bigFS->doesFileExist("data/ini/does_not_exist.ini"));

	// Verify exact INI payload via RAMFile
	{
		File *f = bigFS->openFile("data/ini/testconfig.ini", File::READ | File::BINARY);
		TEST_ASSERT(f != NULL);
		TEST_ASSERT(f->size() == static_cast<Int>(iniBytes.size()));
		std::vector<uint8_t> buf(iniBytes.size());
		TEST_ASSERT(f->read(buf.data(), static_cast<Int>(buf.size())) == static_cast<Int>(buf.size()));
		TEST_ASSERT(buf == iniBytes);
		f->close();
	}

	// Verify exact binary payload via File::STREAMING (StreamingArchiveFile)
	{
		File *f = bigFS->openFile("DATA/BINARY/PAYLOAD.BIN", File::READ | File::BINARY | File::STREAMING);
		TEST_ASSERT(f != NULL);
		TEST_ASSERT(f->size() == static_cast<Int>(binBytes.size()));
		std::vector<uint8_t> part1(64);
		TEST_ASSERT(f->read(part1.data(), 64) == 64);
		TEST_ASSERT(std::memcmp(part1.data(), binBytes.data(), 64) == 0);
		TEST_ASSERT(f->seek(128, File::START) == 128);
		std::vector<uint8_t> part2(128);
		TEST_ASSERT(f->read(part2.data(), 128) == 128);
		TEST_ASSERT(std::memcmp(part2.data(), binBytes.data() + 128, 128) == 0);
		TEST_ASSERT(f->seek(-16, File::END) == 240);
		std::vector<uint8_t> tail(16);
		TEST_ASSERT(f->read(tail.data(), 16) == 16);
		TEST_ASSERT(std::memcmp(tail.data(), binBytes.data() + 240, 16) == 0);
		f->close();
	}

	// Verify BIG4 archive entry & extensionless entry
	{
		File *f = bigFS->openFile("data/maps/skirmish.map", File::READ | File::BINARY);
		TEST_ASSERT(f != NULL);
		std::vector<uint8_t> buf(mapBytes.size());
		TEST_ASSERT(f->read(buf.data(), static_cast<Int>(buf.size())) == static_cast<Int>(buf.size()));
		TEST_ASSERT(buf == mapBytes);
		f->close();

		File *r = bigFS->openFile("data/noextdir/README", File::READ | File::BINARY);
		TEST_ASSERT(r != NULL);
		std::vector<uint8_t> rbuf(readmeBytes.size());
		TEST_ASSERT(r->read(rbuf.data(), static_cast<Int>(rbuf.size())) == static_cast<Int>(rbuf.size()));
		TEST_ASSERT(rbuf == readmeBytes);
		r->close();
	}

	// Verify ArchiveFileSystem::getFileInfo & getFileListInDirectory
	{
		FileInfo info{};
		TEST_ASSERT(bigFS->getFileInfo(AsciiString("data/binary/payload.bin"), &info));
		TEST_ASSERT(info.sizeHigh == 0);
		TEST_ASSERT(info.sizeLow == static_cast<Int>(binBytes.size()));

		FilenameList archList;
		bigFS->getFileListInDirectory(AsciiString(""), AsciiString("Data/INI"), AsciiString("*.ini"), archList, TRUE);
		TEST_ASSERT(archList.size() == 2);
		TEST_ASSERT(listContainsNoCase(archList, "Data/INI/testconfig.ini"));
		TEST_ASSERT(listContainsNoCase(archList, "Data/INI/shared.ini"));
	}

	// Create a local file overriding Data\INI\Shared.ini and an extra local-only file
	const std::string localSharedText = "FROM_LOCAL_OVERRIDE=99\n";
	{
		File *lf = TheLocalFileSystem->openFile("Data/INI/Shared.ini", File::WRITE | File::CREATE | File::BINARY);
		TEST_ASSERT(lf != NULL);
		TEST_ASSERT(lf->write(localSharedText.data(), static_cast<Int>(localSharedText.size())) ==
		       static_cast<Int>(localSharedText.size()));
		lf->close();

		File *lo = TheLocalFileSystem->openFile("Data/INI/LocalOnly.ini", File::WRITE | File::CREATE | File::BINARY);
		TEST_ASSERT(lo != NULL);
		TEST_ASSERT(lo->write("LOCAL=1", 7) == 7);
		lo->close();
	}

	// Verify unified TheFileSystem resolves BOTH local files (with priority) AND BIG entries!
	TEST_ASSERT(TheFileSystem->doesFileExist("data/ini/testconfig.ini"));
	TEST_ASSERT(TheFileSystem->doesFileExist("DATA\\INI\\LocalOnly.ini"));
	TEST_ASSERT(TheFileSystem->doesFileExist("data/ini/shared.ini"));
	TEST_ASSERT(!TheFileSystem->doesFileExist("data/ini/nonexistent.ini"));

	{
		// Archive-only entry via TheFileSystem
		File *f = TheFileSystem->openFile("data/ini/testconfig.ini", File::READ | File::BINARY);
		TEST_ASSERT(f != NULL);
		std::vector<uint8_t> buf(iniBytes.size());
		TEST_ASSERT(f->read(buf.data(), static_cast<Int>(buf.size())) == static_cast<Int>(buf.size()));
		TEST_ASSERT(buf == iniBytes);
		f->close();

		// Local override takes priority over BIG entry
		File *shared = TheFileSystem->openFile("DATA\\INI\\SHARED.INI", File::READ | File::BINARY);
		TEST_ASSERT(shared != NULL);
		std::string sharedBuf(localSharedText.size(), '\0');
		TEST_ASSERT(shared->read(&sharedBuf[0], static_cast<Int>(sharedBuf.size())) ==
		       static_cast<Int>(sharedBuf.size()));
		TEST_ASSERT(sharedBuf == localSharedText);
		shared->close();

		// Unified getFileInfo
		FileInfo localInfo{};
		TEST_ASSERT(TheFileSystem->getFileInfo(AsciiString("data/ini/shared.ini"), &localInfo));
		TEST_ASSERT(localInfo.sizeLow == static_cast<Int>(localSharedText.size()));

		FileInfo archiveInfo{};
		TEST_ASSERT(TheFileSystem->getFileInfo(AsciiString("data/ini/testconfig.ini"), &archiveInfo));
		TEST_ASSERT(archiveInfo.sizeLow == static_cast<Int>(iniBytes.size()));

		// Unified getFileListInDirectory merges local + BIG files
		FilenameList merged;
		TheFileSystem->getFileListInDirectory(AsciiString("Data\\INI\\"), AsciiString("*.ini"), merged, TRUE);
		TEST_ASSERT(listContainsNoCase(merged, "Data/INI/LocalOnly.ini"));
		TEST_ASSERT(listContainsNoCase(merged, "Data/INI/Shared.ini"));
		TEST_ASSERT(listContainsNoCase(merged, "Data/INI/testconfig.ini"));
	}

	// Verify closeArchiveFile removes entries cleanly
	bigFS->closeArchiveFile("PackTwo.BIG");
	TEST_ASSERT(!bigFS->doesFileExist("data/maps/skirmish.map"));
	TEST_ASSERT(bigFS->doesFileExist("data/ini/testconfig.ini"));

	bigFS->closeAllArchiveFiles();
	TEST_ASSERT(!bigFS->doesFileExist("data/ini/testconfig.ini"));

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
	TEST_ASSERT(cd != NULL);
	TheCDManager = cd;

	cd->init();
	TEST_ASSERT(cd->driveCount() == 0);
	TEST_ASSERT(cd->getDrive(0) == NULL);

	cd->update();
	cd->reset();

	CDDriveInterface *drive = cd->newDrive("/mnt/generals_virtual");
	TEST_ASSERT(drive != NULL);
	TEST_ASSERT(cd->driveCount() == 1);
	TEST_ASSERT(cd->getDrive(0) == drive);
	TEST_ASSERT(drive->getPath() == "/mnt/generals_virtual");
	TEST_ASSERT(drive->getDisk() == CD::DISK_1);

	cd->refreshDrives();
	TEST_ASSERT(drive->getDisk() == CD::DISK_1);

	cd->destroyAllDrives();
	TEST_ASSERT(cd->driveCount() == 0);

	delete cd;
	TheCDManager = NULL;

	// Factory helper smoke test
	CDManagerInterface *cd2 = CreateLinuxCDManager();
	TEST_ASSERT(cd2 != NULL);
	delete cd2;

	// Non-blocking OSDisplayWarningBox smoke tests
	TEST_ASSERT(OSDisplayWarningBox(
		       AsciiString("TEST:Title"),
		       AsciiString("TEST:WarningMessage"),
		       OSDBT_OK | OSDBT_CANCEL,
		       OSDOF_EXCLAMATIONICON) == OSDBT_OK);
	TEST_ASSERT(OSDisplayWarningBox(
		       AsciiString("TEST:ErrorTitle"),
		       AsciiString("TEST:ErrorMessage"),
		       OSDBT_OK,
		       OSDOF_ERRORICON) == OSDBT_OK);
	TEST_ASSERT(OSDisplayWarningBox(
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
	TEST_ASSERT(!isMemoryManagerOfficiallyInited());
	return 0;
}
