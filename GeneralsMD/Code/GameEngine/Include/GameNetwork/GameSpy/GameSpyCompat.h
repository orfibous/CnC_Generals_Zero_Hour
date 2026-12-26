// Command & Conquer Linux native port — opaque GameSpy SDK placeholders when CNC_ENABLE_GAMESPY is OFF.
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#ifndef __GAMESPY_COMPAT_H__
#define __GAMESPY_COMPAT_H__

#ifndef CNC_ENABLE_GAMESPY

typedef int GPResult;
typedef int GPProfile;
typedef void *GPConnection;
typedef int GPEnum;
typedef int GPErrorCode;

struct GPRecvBuddyRequestArg;
struct GPRecvBuddyMessageArg;
struct GPRecvBuddyStatusArg;
struct GPErrorArg;
struct GPConnectResponseArg;

#ifndef GP_NICK_LEN
#define GP_NICK_LEN 31
#endif
#ifndef GP_EMAIL_LEN
#define GP_EMAIL_LEN 51
#endif
#ifndef GP_PASSWORD_LEN
#define GP_PASSWORD_LEN 31
#endif
#ifndef GP_STATUS_STRING_LEN
#define GP_STATUS_STRING_LEN 256
#endif
#ifndef GP_LOCATION_STRING_LEN
#define GP_LOCATION_STRING_LEN 256
#endif
#ifndef GP_COUNTRYCODE_LEN
#define GP_COUNTRYCODE_LEN 3
#endif
#ifndef GP_REASON_LEN
#define GP_REASON_LEN 1025
#endif

#ifndef GP_NO_ERROR
#define GP_NO_ERROR 0
#endif
#ifndef GP_OFFLINE
#define GP_OFFLINE 0
#endif
#ifndef GP_ONLINE
#define GP_ONLINE 1
#endif
#ifndef GP_PLAYING
#define GP_PLAYING 2
#endif
#ifndef GP_STAGING
#define GP_STAGING 3
#endif
#ifndef GP_CHATTING
#define GP_CHATTING 4
#endif
#ifndef GP_MATCHING
#define GP_MATCHING 5
#endif
#ifndef GP_RECV_GAME_INVITE
#define GP_RECV_GAME_INVITE 6
#endif

typedef void *PEER;
typedef void *SBServer;
typedef int PEERBool;

#ifndef PEERFalse
#define PEERFalse 0
#endif
#ifndef PEERTrue
#define PEERTrue 1
#endif

typedef enum
{
	TitleRoom = 0,
	GroupRoom,
	StagingRoom,
	NumRooms
} RoomType;

typedef enum
{
	NormalMessage = 0,
	ActionMessage,
	NoticeMessage
} MessageType;

typedef enum
{
	PEERJoinSuccess = 0,
	PEERFullRoom,
	PEERInviteOnlyRoom,
	PEERBannedFromRoom,
	PEERBadPassword,
	PEERAlreadyInRoom,
	PEERNoConnection,
	PEERJoinFailed
} PEERJoinResult;

#ifndef PEER_CLEAR
#define PEER_CLEAR 0
#endif
#ifndef PEER_ADD
#define PEER_ADD 1
#endif
#ifndef PEER_UPDATE
#define PEER_UPDATE 2
#endif
#ifndef PEER_REMOVE
#define PEER_REMOVE 3
#endif

#ifndef PEER_FLAG_STAGING
#define PEER_FLAG_STAGING 0x01
#endif
#ifndef PEER_FLAG_READY
#define PEER_FLAG_READY 0x02
#endif
#ifndef PEER_FLAG_PLAYING
#define PEER_FLAG_PLAYING 0x04
#endif
#ifndef PEER_FLAG_AWAY
#define PEER_FLAG_AWAY 0x08
#endif
#ifndef PEER_FLAG_HOST
#define PEER_FLAG_HOST 0x10
#endif
#ifndef PEER_FLAG_OP
#define PEER_FLAG_OP 0x20
#endif

static inline void ghttpStartup(void) {}
static inline void ghttpCleanup(void) {}
static inline int ghttpSetProxy(const char *) { return 0; }

#endif // !CNC_ENABLE_GAMESPY

#endif // __GAMESPY_COMPAT_H__
