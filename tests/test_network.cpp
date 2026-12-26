// Standalone GameNetwork POSIX sockets & wire-format tests.
#include "PreRTS.h"
#include "GameNetwork/udp.h"
#include "GameNetwork/IPEnumeration.h"
#include "GameNetwork/Transport.h"
#include "GameNetwork/NetPacket.h"
#include "GameNetwork/NetCommandMsg.h"
#include "GameNetwork/NetCommandRef.h"
#include "GameNetwork/networkutil.h"
#include "GameNetwork/LANAPI.h"
#include "GameNetwork/FirewallHelper.h"
#include "GameNetwork/DownloadManager.h"
#include "GameNetwork/WOLBrowser/WebBrowser.h"
#include "GameNetwork/GameSpy/PeerDefs.h"
#include "GameNetwork/GameSpy/BuddyThread.h"
#include "GameNetwork/GameSpy/PeerThread.h"
#include "GameNetwork/GameSpy/PersistentStorageThread.h"
#include "GameNetwork/GameSpy/GameResultsThread.h"
#include "GameNetwork/GameSpy/GSConfig.h"
#include "GameNetwork/GameSpy/PingThread.h"
#include "GameNetwork/GameSpy/LadderDefs.h"
#include "GameNetwork/GameSpy/ThreadUtils.h"
#include <cstdio>
#include <cstdlib>
#define TEST_ASSERT(expr) do { \
    if (!(expr)) { \
        std::fprintf(stderr, "TEST_ASSERT failed at %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        std::abort(); \
    } \
} while (false)
#include <cstring>

// Bounded memory pools for standalone test executable
void userMemoryManagerGetDmaParms(Int *count, const PoolInitRec **parms) {
    static const PoolInitRec pools[] = {
        {"test16", 16, 64, 32},
        {"test64", 64, 64, 32},
        {"test256", 256, 64, 32},
        {"test1024", 1024, 64, 32}
    };
    *count = 4;
    *parms = pools;
}
void userMemoryManagerInitPools() {}
void userMemoryAdjustPoolSize(const char *, Int &initial, Int &overflow) {
    if (initial <= 0) initial = 16;
    if (overflow <= 0) overflow = 16;
}

static void testWireStructSizes() {
    static_assert(sizeof(UnsignedInt) == 4, "IPv4 / header UnsignedInt must be 32-bit");
    static_assert(sizeof(Int) == 4, "Wire Int must be 32-bit");
    static_assert(sizeof(UnsignedShort) == 2, "Port UnsignedShort must be 16-bit");
    static_assert(sizeof(TransportMessageHeader) == 6, "TransportMessageHeader must be 6 bytes");
    static_assert(sizeof(ManglerData) == 20, "ManglerData wire size check");
    static_assert(sizeof(LANMessage) <= MAX_PACKET_SIZE, "LANMessage must fit within MAX_PACKET_SIZE");
}

static void testUDPLoopback() {
    const UnsignedInt loopback = 0x7F000001u; // 127.0.0.1

    UDP server;
    TEST_ASSERT(server.Bind(loopback, 0) == UDP::OK);
    UnsignedInt srvIP = 0;
    UnsignedShort srvPort = 0;
    TEST_ASSERT(server.getLocalAddr(srvIP, srvPort) == UDP::OK);
    TEST_ASSERT(srvIP == loopback);
    TEST_ASSERT(srvPort != 0);

    UDP client;
    TEST_ASSERT(client.Bind(loopback, 0) == UDP::OK);
    UnsignedInt cliIP = 0;
    UnsignedShort cliPort = 0;
    TEST_ASSERT(client.getLocalAddr(cliIP, cliPort) == UDP::OK);
    TEST_ASSERT(cliIP == loopback);
    TEST_ASSERT(cliPort != 0);

    // Non-blocking read on empty socket must return 0 (not error)
    unsigned char emptyBuf[64] = {};
    sockaddr_in fromAddr = {};
    TEST_ASSERT(server.Read(emptyBuf, sizeof(emptyBuf), &fromAddr) == 0);

    // Send loopback datagram client -> server
    const char payload[] = "CnC-ZH-Linux-UDP-Loopback-Test";
    Int sent = client.Write(reinterpret_cast<const unsigned char *>(payload),
                            static_cast<UnsignedInt>(sizeof(payload)),
                            loopback, srvPort);
    TEST_ASSERT(sent == static_cast<Int>(sizeof(payload)));

    unsigned char recvBuf[64] = {};
    Int recvd = 0;
    for (int attempt = 0; attempt < 50 && recvd == 0; ++attempt) {
        recvd = server.Read(recvBuf, sizeof(recvBuf), &fromAddr);
        if (recvd == 0) Sleep(1);
    }
    TEST_ASSERT(recvd == static_cast<Int>(sizeof(payload)));
    TEST_ASSERT(memcmp(recvBuf, payload, sizeof(payload)) == 0);
    TEST_ASSERT(ntohl(fromAddr.sin_addr.s_addr) == loopback);
    TEST_ASSERT(ntohs(fromAddr.sin_port) == cliPort);

    // Broadcast option toggle should succeed
    TEST_ASSERT(client.AllowBroadcasts(TRUE) == TRUE);
    TEST_ASSERT(client.AllowBroadcasts(FALSE) == TRUE);
}

static void testIPEnumeration() {
    IPEnumeration ips;
    EnumeratedIP *head = ips.getAddresses();
    TEST_ASSERT(head != NULL);

    bool foundLoopback = false;
    UnsignedInt prev = 0;
    int count = 0;
    for (EnumeratedIP *cur = head; cur != NULL; cur = cur->getNext()) {
        TEST_ASSERT(cur->getIPstring().getLength() > 0);
        TEST_ASSERT(cur->getIP() >= prev);
        prev = cur->getIP();
        if (cur->getIP() == 0x7F000001u)
            foundLoopback = true;
        ++count;
    }
    TEST_ASSERT(count >= 1);
    TEST_ASSERT(foundLoopback);

    AsciiString host = ips.getMachineName();
    TEST_ASSERT(host.getLength() > 0);
}

static void testTransportLoopback() {
    const UnsignedInt loopback = 0x7F000001u;

    Transport rx;
    TEST_ASSERT(rx.init(loopback, 0));
    TEST_ASSERT(rx.m_port != 0);

    Transport tx;
    TEST_ASSERT(tx.init(loopback, 0));
    TEST_ASSERT(tx.m_port != 0);

    const UnsignedByte msgData[] = {0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88};
    TEST_ASSERT(tx.queueSend(loopback, rx.m_port, msgData, sizeof(msgData)));
    TEST_ASSERT(tx.doSend());

    bool received = false;
    for (int attempt = 0; attempt < 50 && !received; ++attempt) {
        TEST_ASSERT(rx.doRecv());
        for (int i = 0; i < MAX_MESSAGES; ++i) {
            if (rx.m_inBuffer[i].length > 0) {
                TEST_ASSERT(rx.m_inBuffer[i].length == static_cast<Int>(sizeof(msgData)));
                TEST_ASSERT(rx.m_inBuffer[i].addr == loopback);
                TEST_ASSERT(rx.m_inBuffer[i].port == tx.m_port);
                TEST_ASSERT(memcmp(rx.m_inBuffer[i].data, msgData, sizeof(msgData)) == 0);
                rx.m_inBuffer[i].length = 0;
                received = true;
                break;
            }
        }
        if (!received) Sleep(1);
    }
    TEST_ASSERT(received);

    tx.reset();
    rx.reset();
}

static void testNetworkUtilAndNetPacket() {
    TEST_ASSERT(ResolveIP(AsciiString("127.0.0.1")) == 0x7F000001u);
    TEST_ASSERT(ResolveIP(AsciiString("192.168.1.42")) == 0xC0A8012Au);
    TEST_ASSERT(ResolveIP(AsciiString("")) == 0u);

    UnsignedShort id1 = GenerateNextCommandID();
    UnsignedShort id2 = GenerateNextCommandID();
    TEST_ASSERT(id2 == static_cast<UnsignedShort>(id1 + 1));

    TEST_ASSERT(DoesCommandRequireACommandID(NETCOMMANDTYPE_GAMECOMMAND) == TRUE);
    TEST_ASSERT(DoesCommandRequireACommandID(NETCOMMANDTYPE_KEEPALIVE) == FALSE);
    TEST_ASSERT(IsCommandSynchronized(NETCOMMANDTYPE_FRAMEINFO) == TRUE);
    TEST_ASSERT(IsCommandSynchronized(NETCOMMANDTYPE_CHAT) == FALSE);
    TEST_ASSERT(GetAsciiNetCommandType(NETCOMMANDTYPE_CHAT) == "NETCOMMANDTYPE_CHAT");

    // NetPacket round-trip for a chat command (validates UTF-16LE wire encoding on Linux)
    NetChatCommandMsg *chatMsg = newInstance(NetChatCommandMsg);
    chatMsg->setPlayerID(2);
    chatMsg->setID(101);
    chatMsg->setExecutionFrame(42);
    chatMsg->setText(UnicodeString(L"Hello Linux LAN!"));
    chatMsg->setPlayerMask(0xFF);

    NetCommandRef *ref = newInstance(NetCommandRef)(chatMsg);
    NetPacket *pkt = newInstance(NetPacket);
    pkt->init();
    pkt->setAddress(0x7F000001, 8088);
    TEST_ASSERT(pkt->addCommand(ref) == TRUE);
    TEST_ASSERT(pkt->getNumCommands() == 1);
    TEST_ASSERT(pkt->getLength() > 0);
    TEST_ASSERT(pkt->getAddr() == 0x7F000001u);
    TEST_ASSERT(pkt->getPort() == 8088);

    TransportMessage tmsg = {};
    tmsg.length = pkt->getLength();
    tmsg.addr = pkt->getAddr();
    tmsg.port = pkt->getPort();
    memcpy(tmsg.data, pkt->getData(), pkt->getLength());

    NetPacket *decodedPkt = newInstance(NetPacket)(&tmsg);
    NetCommandList *cmdList = decodedPkt->getCommandList();
    TEST_ASSERT(cmdList != NULL);
    NetCommandRef *decodedRef = cmdList->getFirstMessage();
    TEST_ASSERT(decodedRef != NULL);
    NetCommandMsg *decodedMsg = decodedRef->getCommand();
    TEST_ASSERT(decodedMsg != NULL);
    TEST_ASSERT(decodedMsg->getNetCommandType() == NETCOMMANDTYPE_CHAT);
    NetChatCommandMsg *decodedChat = static_cast<NetChatCommandMsg *>(decodedMsg);
    TEST_ASSERT(decodedChat->getText() == UnicodeString(L"Hello Linux LAN!"));
    TEST_ASSERT(decodedChat->getPlayerMask() == 0xFF);
    TEST_ASSERT(decodedChat->getPlayerID() == 2);

    cmdList->deleteInstance();
    decodedPkt->deleteInstance();
    pkt->deleteInstance();
    ref->deleteInstance();
    chatMsg->detach();
}

static void testLANMessageWireHelpers() {
    LANMessage msg = {};
    LANCopyWideString(msg.name, g_lanPlayerNameLength, L"Commander");
    TEST_ASSERT(LANReadWideString(msg.name, g_lanPlayerNameLength) == UnicodeString(L"Commander"));
    LANCopyWideString(msg.Chat.message, g_lanMaxChatLength, L"Attack at dawn!");
    TEST_ASSERT(LANReadWideString(msg.Chat.message, g_lanMaxChatLength) == UnicodeString(L"Attack at dawn!"));
}

int main() {
    initMemoryManager();
    testWireStructSizes();
    testUDPLoopback();
    testIPEnumeration();
    testTransportLoopback();
    testNetworkUtilAndNetPacket();
    testLANMessageWireHelpers();
    shutdownMemoryManager();
    return 0;
}

// MapCache belongs to GameClient and is unavailable in the standalone network test.
#include "GameClient/MapUtil.h"
MapCache *TheMapCache = nullptr;
AsciiString MapCache::getMapDir() const { abort(); }
AsciiString MapCache::getUserMapDir() const { abort(); }
