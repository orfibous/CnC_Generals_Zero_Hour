// Command & Conquer Linux native port — GameSpy no-op stubs when CNC_ENABLE_GAMESPY is OFF.
// SPDX-License-Identifier: GPL-3.0-only

#include "PreRTS.h"

#ifndef CNC_ENABLE_GAMESPY

#include "Common/NameKeyGenerator.h"
#include "GameClient/GameWindow.h"
#include "GameNetwork/GameSpy/BuddyDefs.h"
#include "GameNetwork/GameSpy/BuddyThread.h"
#include "GameNetwork/GameSpy/GSConfig.h"
#include "GameNetwork/GameSpy/GameResultsThread.h"
#include "GameNetwork/GameSpy/LadderDefs.h"
#include "GameNetwork/GameSpy/LobbyUtils.h"
#include "GameNetwork/GameSpy/MainMenuUtils.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/PeerThread.h"
#include "GameNetwork/GameSpy/PersistentStorageDefs.h"
#include "GameNetwork/GameSpy/PersistentStorageThread.h"
#include "GameNetwork/GameSpy/PingThread.h"
#include "GameNetwork/GameSpy/StagingRoomGameInfo.h"
#include "GameNetwork/GameSpy/ThreadUtils.h"
#include "GameNetwork/GameSpyChat.h"
#include "GameNetwork/GameSpyGP.h"
#include "GameNetwork/GameSpyOverlay.h"

#include <cstring>

// ---------------------------------------------------------------------------
// Global pointers & UI handles
// ---------------------------------------------------------------------------

GameSpyInfoInterface *TheGameSpyInfo = NULL;
GameSpyStagingRoom *TheGameSpyGame = NULL;
GameSpyBuddyMessageQueueInterface *TheGameSpyBuddyMessageQueue = NULL;
GameSpyPeerMessageQueueInterface *TheGameSpyPeerMessageQueue = NULL;
GameSpyPSMessageQueueInterface *TheGameSpyPSMessageQueue = NULL;
GameResultsInterface *TheGameResultsQueue = NULL;
GameSpyConfigInterface *TheGameSpyConfig = NULL;
PingerInterface *ThePinger = NULL;
LadderList *TheLadderList = NULL;
GPConnection *TheGPConnection = NULL;

Color GameSpyColor[GSCOLOR_MAX] = {};

#if defined(__GNUC__) || defined(__clang__)
#define CNC_GAMESPY_WEAK_STUB __attribute__((weak))
#else
#define CNC_GAMESPY_WEAK_STUB
#endif

CNC_GAMESPY_WEAK_STUB GameWindow *progressTextWindow = NULL;
CNC_GAMESPY_WEAK_STUB GameWindow *quickmatchTextWindow = NULL;
GameWindow *listboxLobbyChat = NULL;
GameWindow *listboxLobbyPlayers = NULL;
GameWindow *listboxLobbyGames = NULL;
GameWindow *listboxLobbyChatChannels = NULL;
CNC_GAMESPY_WEAK_STUB GameWindow *listboxGameSetupChat = NULL;
CNC_GAMESPY_WEAK_STUB WindowLayout *WOLMapSelectLayout = NULL;

// ---------------------------------------------------------------------------
// ThreadUtils (functional portable string helpers used by GameInfo/GameLogic)
// ---------------------------------------------------------------------------

std::wstring MultiByteToWideCharSingleLine( const char *orig )
{
	std::wstring result;
	if (!orig)
		return result;

	for (const unsigned char *p = reinterpret_cast<const unsigned char *>(orig); *p != '\0'; ++p)
	{
		unsigned char c = *p;
		if (c == '\r' || c == '\n')
			result.push_back(L' ');
		else
			result.push_back(static_cast<wchar_t>(c));
	}
	return result;
}

std::string WideCharStringToMultiByte( const WideChar *orig )
{
	std::string result;
	if (!orig)
		return result;

	for (const WideChar *p = orig; *p != 0; ++p)
	{
		UnsignedInt cp = static_cast<UnsignedInt>(*p);
		if (cp < 0x80)
		{
			result.push_back(static_cast<char>(cp));
		}
		else if (cp < 0x800)
		{
			result.push_back(static_cast<char>(0xC0 | (cp >> 6)));
			result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
		}
		else if (cp < 0x10000)
		{
			result.push_back(static_cast<char>(0xE0 | (cp >> 12)));
			result.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
			result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
		}
		else if (cp <= 0x10FFFF)
		{
			result.push_back(static_cast<char>(0xF0 | (cp >> 18)));
			result.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
			result.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
			result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
		}
		else
		{
			result.push_back('?');
		}
	}
	return result;
}

// ---------------------------------------------------------------------------
// PeerDefs helpers & concrete no-op GameSpyInfoInterface
// ---------------------------------------------------------------------------

Bool PlayerInfo::isIgnored( void )
{
	return FALSE;
}

bool AsciiComparator::operator()( AsciiString s1, AsciiString s2 ) const
{
	return s1.compareNoCase(s2) < 0;
}

namespace
{

class GameSpyInfoStub : public GameSpyInfoInterface
{
public:
	GameSpyInfoStub()
		: m_currentGroupRoomID(0)
		, m_localProfileID(0)
		, m_disallowAsianText(FALSE)
		, m_disallowNonAsianText(FALSE)
		, m_internalIP(0)
		, m_externalIP(0)
		, m_isDisconAfterGameStart(FALSE)
		, m_disconReason(0)
		, m_maxMessagesPerUpdate(100)
		, m_additionalDisconnects(0)
	{}

	void clearGroupRoomList( void ) override { m_groupRooms.clear(); }
	GroupRoomMap *getGroupRoomList( void ) override { return &m_groupRooms; }
	void addGroupRoom( GameSpyGroupRoom room ) override { m_groupRooms[room.m_groupID] = room; }
	Bool gotGroupRoomList( void ) override { return FALSE; }
	void joinGroupRoom( Int ) override {}
	void leaveGroupRoom( void ) override {}
	void joinBestGroupRoom( void ) override {}
	void setCurrentGroupRoom( Int groupID ) override { m_currentGroupRoomID = groupID; }
	Int getCurrentGroupRoom( void ) override { return m_currentGroupRoomID; }
	void updatePlayerInfo( PlayerInfo, AsciiString ) override {}
	void playerLeftGroupRoom( AsciiString ) override {}
	PlayerInfoMap *getPlayerInfoMap( void ) override { return &m_playerInfoMap; }

	BuddyInfoMap *getBuddyMap( void ) override { return &m_buddyMap; }
	BuddyInfoMap *getBuddyRequestMap( void ) override { return &m_buddyRequestMap; }
	BuddyMessageList *getBuddyMessages( void ) override { return &m_buddyMessages; }
	Bool isBuddy( Int ) override { return FALSE; }

	void setLocalName( AsciiString name ) override { m_localName = name; }
	AsciiString getLocalName( void ) override { return m_localName; }
	void setLocalProfileID( Int profileID ) override { m_localProfileID = profileID; }
	Int getLocalProfileID( void ) override { return m_localProfileID; }
	AsciiString getLocalEmail( void ) override { return m_localEmail; }
	void setLocalEmail( AsciiString email ) override { m_localEmail = email; }
	AsciiString getLocalPassword( void ) override { return m_localPassword; }
	void setLocalPassword( AsciiString passwd ) override { m_localPassword = passwd; }
	void setLocalBaseName( AsciiString name ) override { m_localBaseName = name; }
	AsciiString getLocalBaseName( void ) override { return m_localBaseName; }

	void setCachedLocalPlayerStats( PSPlayerStats stats ) override { m_cachedStats = stats; }
	PSPlayerStats getCachedLocalPlayerStats( void ) override { return m_cachedStats; }

	void clearStagingRoomList( void ) override { m_stagingRooms.clear(); }
	StagingRoomMap *getStagingRoomList( void ) override { return &m_stagingRooms; }
	GameSpyStagingRoom *findStagingRoomByID( Int ) override { return NULL; }
	void addStagingRoom( GameSpyStagingRoom ) override {}
	void updateStagingRoom( GameSpyStagingRoom ) override {}
	void removeStagingRoom( GameSpyStagingRoom ) override {}
	Bool hasStagingRoomListChanged( void ) override { return FALSE; }
	void leaveStagingRoom( void ) override {}
	void markAsStagingRoomHost( void ) override {}
	void markAsStagingRoomJoiner( Int ) override {}
	void sawFullGameList( void ) override {}

	Bool amIHost( void ) override { return FALSE; }
	GameSpyStagingRoom *getCurrentStagingRoom( void ) override { return TheGameSpyGame; }
	void setGameOptions( void ) override {}
	Int getCurrentStagingRoomID( void ) override { return 0; }

	void setDisallowAsianText( Bool val ) override { m_disallowAsianText = val; }
	void setDisallowNonAsianText( Bool val ) override { m_disallowNonAsianText = val; }
	Bool getDisallowAsianText( void ) override { return m_disallowAsianText; }
	Bool getDisallowNonAsianText( void ) override { return m_disallowNonAsianText; }

	void registerTextWindow( GameWindow * ) override {}
	void unregisterTextWindow( GameWindow * ) override {}
	Int addText( UnicodeString, Color, GameWindow * ) override { return 0; }
	void addChat( PlayerInfo, UnicodeString, Bool, Bool, GameWindow * ) override {}
	void addChat( AsciiString, Int, UnicodeString, Bool, Bool, GameWindow * ) override {}
	Bool sendChat( UnicodeString, Bool, GameWindow * ) override { return FALSE; }

	void setMOTD( const AsciiString &motd ) override { m_motd = motd; }
	const AsciiString &getMOTD( void ) override { return m_motd; }

	void setConfig( const AsciiString &config ) override { m_config = config; }
	const AsciiString &getConfig( void ) override { return m_config; }

	void setPingString( const AsciiString &ping ) override { m_pingString = ping; }
	const AsciiString &getPingString( void ) override { return m_pingString; }
	Int getPingValue( const AsciiString & ) override { return 0; }

	void addToSavedIgnoreList( Int profileID, AsciiString nick ) override { m_savedIgnoreMap[profileID] = nick; }
	void removeFromSavedIgnoreList( Int profileID ) override { m_savedIgnoreMap.erase(profileID); }
	Bool isSavedIgnored( Int profileID ) override { return m_savedIgnoreMap.find(profileID) != m_savedIgnoreMap.end(); }
	SavedIgnoreMap returnSavedIgnoreList( void ) override { return m_savedIgnoreMap; }
	void loadSavedIgnoreList( void ) override {}

	IgnoreList returnIgnoreList( void ) override { return m_ignoreList; }
	void addToIgnoreList( AsciiString nick ) override { m_ignoreList.insert(nick); }
	void removeFromIgnoreList( AsciiString nick ) override { m_ignoreList.erase(nick); }
	Bool isIgnored( AsciiString nick ) override { return m_ignoreList.find(nick) != m_ignoreList.end(); }

	void setLocalIPs( UnsignedInt internalIP, UnsignedInt externalIP ) override
	{
		m_internalIP = internalIP;
		m_externalIP = externalIP;
	}
	UnsignedInt getInternalIP( void ) override { return m_internalIP; }
	UnsignedInt getExternalIP( void ) override { return m_externalIP; }

	Bool isDisconnectedAfterGameStart( Int *reason ) const override
	{
		if (reason)
			*reason = m_disconReason;
		return m_isDisconAfterGameStart;
	}
	void markAsDisconnectedAfterGameStart( Int reason ) override
	{
		m_isDisconAfterGameStart = TRUE;
		m_disconReason = reason;
	}

	Bool didPlayerPreorder( Int ) const override { return FALSE; }
	void markPlayerAsPreorder( Int ) override {}

	void setMaxMessagesPerUpdate( Int num ) override { m_maxMessagesPerUpdate = num; }
	Int getMaxMessagesPerUpdate( void ) override { return m_maxMessagesPerUpdate; }

	Int getAdditionalDisconnects( void ) override { return m_additionalDisconnects; }
	void clearAdditionalDisconnects( void ) override { m_additionalDisconnects = 0; }
	void readAdditionalDisconnects( void ) override {}
	void updateAdditionalGameSpyDisconnections( Int count ) override { m_additionalDisconnects += count; }

private:
	GroupRoomMap m_groupRooms;
	StagingRoomMap m_stagingRooms;
	PlayerInfoMap m_playerInfoMap;
	BuddyInfoMap m_buddyMap;
	BuddyInfoMap m_buddyRequestMap;
	BuddyMessageList m_buddyMessages;
	IgnoreList m_ignoreList;
	SavedIgnoreMap m_savedIgnoreMap;
	PSPlayerStats m_cachedStats;
	AsciiString m_localName;
	AsciiString m_localEmail;
	AsciiString m_localPassword;
	AsciiString m_localBaseName;
	AsciiString m_motd;
	AsciiString m_config;
	AsciiString m_pingString;
	Int m_currentGroupRoomID;
	Int m_localProfileID;
	Bool m_disallowAsianText;
	Bool m_disallowNonAsianText;
	UnsignedInt m_internalIP;
	UnsignedInt m_externalIP;
	Bool m_isDisconAfterGameStart;
	Int m_disconReason;
	Int m_maxMessagesPerUpdate;
	Int m_additionalDisconnects;
};

class GameSpyBuddyMessageQueueStub : public GameSpyBuddyMessageQueueInterface
{
public:
	void startThread( void ) override {}
	void endThread( void ) override {}
	Bool isThreadRunning( void ) override { return FALSE; }
	Bool isConnected( void ) override { return FALSE; }
	Bool isConnecting( void ) override { return FALSE; }
	void addRequest( const BuddyRequest & ) override {}
	Bool getRequest( BuddyRequest & ) override { return FALSE; }
	void addResponse( const BuddyResponse & ) override {}
	Bool getResponse( BuddyResponse & ) override { return FALSE; }
	GPProfile getLocalProfileID( void ) override { return 0; }
};

class GameSpyPeerMessageQueueStub : public GameSpyPeerMessageQueueInterface
{
public:
	void startThread( void ) override {}
	void endThread( void ) override {}
	Bool isThreadRunning( void ) override { return FALSE; }
	Bool isConnected( void ) override { return FALSE; }
	Bool isConnecting( void ) override { return FALSE; }
	void addRequest( const PeerRequest & ) override {}
	Bool getRequest( PeerRequest & ) override { return FALSE; }
	void addResponse( const PeerResponse & ) override {}
	Bool getResponse( PeerResponse & ) override { return FALSE; }
	SerialAuthResult getSerialAuthResult( void ) override { return SERIAL_NONEXISTENT; }
};

class GameSpyPSMessageQueueStub : public GameSpyPSMessageQueueInterface
{
public:
	void startThread( void ) override {}
	void endThread( void ) override {}
	Bool isThreadRunning( void ) override { return FALSE; }
	void addRequest( const PSRequest & ) override {}
	Bool getRequest( PSRequest & ) override { return FALSE; }
	void addResponse( const PSResponse & ) override {}
	Bool getResponse( PSResponse & ) override { return FALSE; }
	void trackPlayerStats( PSPlayerStats ) override {}
	PSPlayerStats findPlayerStatsByID( Int ) override { return PSPlayerStats(); }
};

class GameResultsStub : public GameResultsInterface
{
public:
	void init( void ) override {}
	void reset( void ) override {}
	void update( void ) override {}
	void startThreads( void ) override {}
	void endThreads( void ) override {}
	Bool areThreadsRunning( void ) override { return FALSE; }
	void addRequest( const GameResultsRequest & ) override {}
	Bool getRequest( GameResultsRequest & ) override { return FALSE; }
	void addResponse( const GameResultsResponse & ) override {}
	Bool getResponse( GameResultsResponse & ) override { return FALSE; }
	Bool areGameResultsBeingSent( void ) override { return FALSE; }
};

class GameSpyConfigStub : public GameSpyConfigInterface
{
public:
	GameSpyConfigStub() : m_qmChannel(0) {}
	std::list<AsciiString> getPingServers( void ) override { return m_emptyList; }
	Int getNumPingRepetitions( void ) override { return 0; }
	Int getPingTimeoutInMs( void ) override { return 1000; }
	Int getPingCutoffGood( void ) override { return 200; }
	Int getPingCutoffBad( void ) override { return 500; }
	std::list<AsciiString> getQMMaps( void ) override { return m_emptyList; }
	Int getQMBotID( void ) override { return 0; }
	Int getQMChannel( void ) override { return m_qmChannel; }
	void setQMChannel( Int channel ) override { m_qmChannel = channel; }
	Int getPointsForRank( Int ) override { return 0; }
	Bool isPlayerVIP( Int ) override { return FALSE; }
	Bool getManglerLocation( Int, AsciiString &host, UnsignedShort &port ) override
	{
		host.clear();
		port = 0;
		return FALSE;
	}
	AsciiString getLeftoverConfig( void ) override { return AsciiString::TheEmptyString; }
	Bool restrictGamesToLobby() override { return FALSE; }
    Int getTimeBetweenRetries() override { return 1000; }
    Int getMaxManglerRetries() override { return 25; }
    time_t getRetryInterval() override { return 300; }
    time_t getKeepaliveInterval() override { return 15000; }
    time_t getPortTimeout() override { return 10000; }
    time_t getRoundTimeout() override { return 10000; }

private:
	std::list<AsciiString> m_emptyList;
	Int m_qmChannel;
};

class PingerStub : public PingerInterface
{
public:
	void startThreads( void ) override {}
	void endThreads( void ) override {}
	Bool areThreadsRunning( void ) override { return FALSE; }
	void addRequest( const PingRequest & ) override {}
	Bool getRequest( PingRequest & ) override { return FALSE; }
	void addResponse( const PingResponse & ) override {}
	Bool getResponse( PingResponse & ) override { return FALSE; }
	Bool arePingsInProgress( void ) override { return FALSE; }
	Int getPing( AsciiString ) override { return 9999; }
	void clearPingMap( void ) override {}
	AsciiString getPingString( Int ) override { return AsciiString::TheEmptyString; }
};

} // anonymous namespace

GameSpyInfoInterface *GameSpyInfoInterface::createNewGameSpyInfoInterface( void )
{
	return NEW GameSpyInfoStub();
}

GameSpyBuddyMessageQueueInterface *GameSpyBuddyMessageQueueInterface::createNewMessageQueue( void )
{
	return NEW GameSpyBuddyMessageQueueStub();
}

GameSpyPeerMessageQueueInterface *GameSpyPeerMessageQueueInterface::createNewMessageQueue( void )
{
	return NEW GameSpyPeerMessageQueueStub();
}

GameSpyPSMessageQueueInterface *GameSpyPSMessageQueueInterface::createNewMessageQueue( void )
{
	return NEW GameSpyPSMessageQueueStub();
}

std::string GameSpyPSMessageQueueInterface::formatPlayerKVPairs( PSPlayerStats )
{
	return std::string();
}

PSPlayerStats GameSpyPSMessageQueueInterface::parsePlayerKVPairs( std::string )
{
	return PSPlayerStats();
}

GameResultsInterface *GameResultsInterface::createNewGameResultsInterface( void )
{
	return NEW GameResultsStub();
}

GameSpyConfigInterface *GameSpyConfigInterface::create( AsciiString )
{
	return NEW GameSpyConfigStub();
}

PingerInterface *PingerInterface::createNewPingerInterface( void )
{
	return NEW PingerStub();
}

// ---------------------------------------------------------------------------
// PSPlayerStats & PSRequest
// ---------------------------------------------------------------------------

PSPlayerStats::PSPlayerStats( void )
{
	reset();
}

PSPlayerStats::PSPlayerStats( const PSPlayerStats &other )
	: id(other.id)
	, wins(other.wins)
	, losses(other.losses)
	, games(other.games)
	, duration(other.duration)
	, unitsKilled(other.unitsKilled)
	, unitsLost(other.unitsLost)
	, unitsBuilt(other.unitsBuilt)
	, buildingsKilled(other.buildingsKilled)
	, buildingsLost(other.buildingsLost)
	, buildingsBuilt(other.buildingsBuilt)
	, earnings(other.earnings)
	, techCaptured(other.techCaptured)
	, discons(other.discons)
	, desyncs(other.desyncs)
	, surrenders(other.surrenders)
	, gamesOf2p(other.gamesOf2p)
	, gamesOf3p(other.gamesOf3p)
	, gamesOf4p(other.gamesOf4p)
	, gamesOf5p(other.gamesOf5p)
	, gamesOf6p(other.gamesOf6p)
	, gamesOf7p(other.gamesOf7p)
	, gamesOf8p(other.gamesOf8p)
	, customGames(other.customGames)
	, QMGames(other.QMGames)
	, locale(other.locale)
	, gamesAsRandom(other.gamesAsRandom)
	, options(other.options)
	, systemSpec(other.systemSpec)
	, lastFPS(other.lastFPS)
	, lastGeneral(other.lastGeneral)
	, gamesInRowWithLastGeneral(other.gamesInRowWithLastGeneral)
	, challengeMedals(other.challengeMedals)
	, battleHonors(other.battleHonors)
	, QMwinsInARow(other.QMwinsInARow)
	, maxQMwinsInARow(other.maxQMwinsInARow)
	, winsInARow(other.winsInARow)
	, maxWinsInARow(other.maxWinsInARow)
	, lossesInARow(other.lossesInARow)
	, maxLossesInARow(other.maxLossesInARow)
	, disconsInARow(other.disconsInARow)
	, maxDisconsInARow(other.maxDisconsInARow)
	, desyncsInARow(other.desyncsInARow)
	, maxDesyncsInARow(other.maxDesyncsInARow)
	, builtParticleCannon(other.builtParticleCannon)
	, builtNuke(other.builtNuke)
	, builtSCUD(other.builtSCUD)
	, lastLadderPort(other.lastLadderPort)
	, lastLadderHost(other.lastLadderHost)
{}

void PSPlayerStats::reset( void )
{
	id = 0;
	wins.clear();
	losses.clear();
	games.clear();
	duration.clear();
	unitsKilled.clear();
	unitsLost.clear();
	unitsBuilt.clear();
	buildingsKilled.clear();
	buildingsLost.clear();
	buildingsBuilt.clear();
	earnings.clear();
	techCaptured.clear();
	discons.clear();
	desyncs.clear();
	surrenders.clear();
	gamesOf2p.clear();
	gamesOf3p.clear();
	gamesOf4p.clear();
	gamesOf5p.clear();
	gamesOf6p.clear();
	gamesOf7p.clear();
	gamesOf8p.clear();
	customGames.clear();
	QMGames.clear();
	locale = 0;
	gamesAsRandom = 0;
	options.clear();
	systemSpec.clear();
	lastFPS = 0.0f;
	lastGeneral = 0;
	gamesInRowWithLastGeneral = 0;
	challengeMedals = 0;
	battleHonors = 0;
	QMwinsInARow = 0;
	maxQMwinsInARow = 0;
	winsInARow = 0;
	maxWinsInARow = 0;
	lossesInARow = 0;
	maxLossesInARow = 0;
	disconsInARow = 0;
	maxDisconsInARow = 0;
	desyncsInARow = 0;
	maxDesyncsInARow = 0;
	builtParticleCannon = 0;
	builtNuke = 0;
	builtSCUD = 0;
	lastLadderPort = 0;
	lastLadderHost.clear();
}

void PSPlayerStats::incorporate( const PSPlayerStats & )
{}

PSRequest::PSRequest()
	: requestType(PSREQUEST_MAX)
	, addDiscon(FALSE)
	, addDesync(FALSE)
	, lastHouse(0)
{}

// ---------------------------------------------------------------------------
// GameSpyGameSlot & GameSpyStagingRoom
// ---------------------------------------------------------------------------

GameSpyGameSlot::GameSpyGameSlot()
	: m_profileID(0)
	, m_pingInt(0)
	, m_wins(0)
	, m_losses(0)
	, m_rankPoints(0)
	, m_favoriteSide(0)
{}

void GameSpyGameSlot::setPingString( AsciiString pingStr )
{
	m_pingStr = pingStr;
	m_pingInt = 0;
}

GameSpyStagingRoom::GameSpyStagingRoom()
	: m_id(0)
	, m_transport(NULL)
	, m_requiresPassword(FALSE)
	, m_allowObservers(FALSE)
	, m_version(0)
	, m_exeCRC(0)
	, m_iniCRC(0)
	, m_isQM(FALSE)
	, m_pingInt(0)
	, m_ladderPort(0)
	, m_reportedNumPlayers(0)
	, m_reportedMaxPlayers(0)
	, m_reportedNumObservers(0)
{
	cleanUpSlotPointers();
}

void GameSpyStagingRoom::cleanUpSlotPointers( void )
{
	for (Int i = 0; i < MAX_SLOTS; ++i)
		setSlotPointer(i, &m_GameSpySlot[i]);
}

void GameSpyStagingRoom::reset( void )
{
	GameInfo::reset();
	cleanUpSlotPointers();
	m_id = 0;
	m_requiresPassword = FALSE;
	m_allowObservers = FALSE;
	m_isQM = FALSE;
}

void GameSpyStagingRoom::setPingString( AsciiString pingStr )
{
	m_pingStr = pingStr;
	m_pingInt = 0;
}

Bool GameSpyStagingRoom::amIHost( void ) const
{
	return FALSE;
}

GameSpyGameSlot *GameSpyStagingRoom::getGameSpySlot( Int index )
{
	if (index < 0 || index >= MAX_SLOTS)
		return NULL;
	return &m_GameSpySlot[index];
}

AsciiString GameSpyStagingRoom::generateGameSpyGameResultsPacket( void )
{
	return AsciiString::TheEmptyString;
}

AsciiString GameSpyStagingRoom::generateLadderGameResultsPacket( void )
{
	return AsciiString::TheEmptyString;
}

void GameSpyStagingRoom::init( void )
{
	GameInfo::init();
	cleanUpSlotPointers();
}

void GameSpyStagingRoom::resetAccepted( void )
{
	GameInfo::resetAccepted();
}

void GameSpyStagingRoom::startGame( Int gameID )
{
	GameInfo::startGame(gameID);
}

void GameSpyStagingRoom::launchGame( void )
{}

Int GameSpyStagingRoom::getLocalSlotNum( void ) const
{
	return -1;
}

// ---------------------------------------------------------------------------
// LadderInfo & LadderList
// ---------------------------------------------------------------------------

LadderInfo::LadderInfo()
	: playersPerTeam(1)
	, minWins(0)
	, maxWins(0)
	, randomMaps(FALSE)
	, randomFactions(FALSE)
	, validQM(FALSE)
	, validCustom(FALSE)
	, port(0)
	, submitReplay(FALSE)
	, index(-1)
{}

LadderList::LadderList() {}

LadderList::~LadderList()
{
	for (LadderInfo *info : m_localLadders) delete info;
	for (LadderInfo *info : m_specialLadders) delete info;
	for (LadderInfo *info : m_standardLadders) delete info;
}

const LadderInfo *LadderList::findLadder( const AsciiString &, UnsignedShort ) { return NULL; }
const LadderInfo *LadderList::findLadderByIndex( Int ) { return NULL; }
const LadderInfoList *LadderList::getLocalLadders( void ) { return &m_localLadders; }
const LadderInfoList *LadderList::getSpecialLadders( void ) { return &m_specialLadders; }
const LadderInfoList *LadderList::getStandardLadders( void ) { return &m_standardLadders; }
void LadderList::loadLocalLadders( void ) {}
void LadderList::checkLadder( AsciiString, Int ) {}

// ---------------------------------------------------------------------------
// Free functions across GameSpy headers
// ---------------------------------------------------------------------------

void SetUpGameSpy( const char *, const char * ) {}
void TearDownGameSpy( void ) {}

CNC_GAMESPY_WEAK_STUB void WOLDisplayGameOptions( void ) {}
CNC_GAMESPY_WEAK_STUB void WOLDisplaySlotList( void ) {}
Bool GetLocalChatConnectionAddress( AsciiString, UnsignedShort, UnsignedInt &localIP )
{
	localIP = 0;
	return FALSE;
}
CNC_GAMESPY_WEAK_STUB void SetLobbyAttemptHostJoin( Bool ) {}
CNC_GAMESPY_WEAK_STUB void SendStatsToOtherPlayers( const GameInfo * ) {}
CNC_GAMESPY_WEAK_STUB void GetAdditionalDisconnectsFromUserFile( PSPlayerStats * ) {}
CNC_GAMESPY_WEAK_STUB Int GetAdditionalDisconnectsFromUserFile( Int ) { return 0; }

CNC_GAMESPY_WEAK_STUB void HandleBuddyResponses( void ) {}
CNC_GAMESPY_WEAK_STUB void PopulateOldBuddyMessages( void ) {}

CNC_GAMESPY_WEAK_STUB void HandlePersistentStorageResponses( void ) {}
CNC_GAMESPY_WEAK_STUB void UpdateLocalPlayerStats( void ) {}
CNC_GAMESPY_WEAK_STUB void SetLookAtPlayer( Int, AsciiString ) {}
CNC_GAMESPY_WEAK_STUB void PopulatePlayerInfoWindows( AsciiString ) {}

GameWindow *GetGameListBox( void ) { return NULL; }
GameWindow *GetGameInfoListBox( void ) { return NULL; }
NameKeyType GetGameListBoxID( void ) { return NAMEKEY_INVALID; }
NameKeyType GetGameInfoListBoxID( void ) { return NAMEKEY_INVALID; }
void GrabWindowInfo( void ) {}
void ReleaseWindowInfo( void ) {}
void RefreshGameInfoListBox( GameWindow *, GameWindow * ) {}
void RefreshGameListBoxes( void ) {}
void ToggleGameListType( void ) {}
void playerTemplateComboBoxTooltip( GameWindow *, WinInstanceData *, UnsignedInt ) {}
void playerTemplateListBoxTooltip( GameWindow *, WinInstanceData *, UnsignedInt ) {}
Bool HandleSortButton( NameKeyType ) { return FALSE; }
CNC_GAMESPY_WEAK_STUB void PopulateLobbyPlayerListbox( void ) {}

void HTTPThinkWrapper( void ) {}
void StopAsyncDNSCheck( void ) {}
void StartPatchCheck( void ) {}
void CancelPatchCheckCallback( void ) {}
void StartDownloadingPatches( void ) {}
CNC_GAMESPY_WEAK_STUB void HandleCanceledDownload( Bool ) {}
CNC_GAMESPY_WEAK_STUB OverallStats::OverallStats()
{
    std::fill_n(wins, STATS_MAX, 0);
    std::fill_n(losses, STATS_MAX, 0);
}
void CheckOverallStats( void ) {}
CNC_GAMESPY_WEAK_STUB void HandleOverallStats( const OverallStats &, const OverallStats &, const OverallStats & ) {}
void CheckNumPlayersOnline( void ) {}
CNC_GAMESPY_WEAK_STUB void HandleNumPlayersOnline( Int ) {}

void ClearGSMessageBoxes( void ) {}
void GSMessageBoxOk( UnicodeString, UnicodeString, GameWinMsgBoxFunc ) {}
void GSMessageBoxOkCancel( UnicodeString, UnicodeString, GameWinMsgBoxFunc, GameWinMsgBoxFunc ) {}
void GSMessageBoxYesNo( UnicodeString, UnicodeString, GameWinMsgBoxFunc, GameWinMsgBoxFunc ) {}
void RaiseGSMessageBox( void ) {}
void GameSpyOpenOverlay( GSOverlayType ) {}
void GameSpyCloseOverlay( GSOverlayType ) {}
void GameSpyCloseAllOverlays( void ) {}
Bool GameSpyIsOverlayOpen( GSOverlayType ) { return FALSE; }
void GameSpyToggleOverlay( GSOverlayType ) {}
void GameSpyUpdateOverlays( void ) {}
void ReOpenPlayerInfo( void ) {}
void CheckReOpenPlayerInfo( void ) {}

Bool GameSpySendChat( UnicodeString, Bool, GameWindow * ) { return FALSE; }
void GameSpyAddText( UnicodeString, GameSpyColors ) {}
void RoomMessageCallback( PEER, RoomType, const char *, const char *, MessageType, void * ) {}
void PlayerMessageCallback( PEER, const char *, const char *, MessageType, void * ) {}

void GPRecvBuddyRequestCallback( GPConnection *, GPRecvBuddyRequestArg *, void * ) {}
void GPRecvBuddyMessageCallback( GPConnection *, GPRecvBuddyMessageArg *, void * ) {}
void GPRecvBuddyStatusCallback( GPConnection *, GPRecvBuddyStatusArg *, void * ) {}
void GPErrorCallback( GPConnection *, GPErrorArg *, void * ) {}
void GPConnectCallback( GPConnection *, GPConnectResponseArg *, void * ) {}
void GameSpyUpdateBuddyOverlay( void ) {}
Bool IsGameSpyBuddy( GPProfile ) { return FALSE; }

int isThreadHosting = 0;
extern "C" int getQR2HostingStatus( void ) { return 0; }
void INI::parseOnlineChatColorDefinition( INI * ) {}

#endif // !CNC_ENABLE_GAMESPY
