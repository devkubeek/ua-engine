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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: Network.cpp ////////////////////////////////////////////////////
// Implementation of Network singleton
// Author: Matthew D. Campbell, July 2001
///////////////////////////////////////////////////////////////////////////////

// SYSTEM INCLUDES ////////////////////////////////////////////////////////////

// USER INCLUDES //////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/GameEngine.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/NameKeyGenerator.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameNetwork/UAPause.h"
#include "GameClient/InGameUI.h"
#include "GameClient/UALang.h"
#include "GameClient/Mouse.h"
#include "GameNetwork/udp.h"
#include "GameNetwork/Transport.h"
#include "WWLib/strtok_r.h"
#include "GameClient/Shell.h"
#include "Common/CRCDebug.h"
#include "GameLogic/GameLogic.h"

#include "Common/RandomValue.h"


#include "GameLogic/ScriptActions.h"
#include "GameLogic/ScriptEngine.h"
#include "Common/Recorder.h"
#include "GameClient/MessageBox.h"


#if defined(DEBUG_CRC) && !RETAIL_COMPATIBLE_NETWORKING
Int NET_CRC_INTERVAL = 1;
#else
// GeneralsX @bugfix Captain97r 26/11/2026 Preserve the LAN checksum cadence in seconds at both simulation rates.
Int NET_CRC_INTERVAL = GameInfo::defaultCRCInterval;
#endif

// DEFINES ////////////////////////////////////////////////////////////////////

#define RESEND_INTERVAL 1

// PRIVATE TYPES //////////////////////////////////////////////////////////////

/**
 * Connection message - encapsulating info kept by the connection layer about each
 * packet.  These structs make up the in/out buffers at the connection layer.
 */
#pragma pack(push, 1)
struct ConnectionMessage
{
	Int id;
	NetMessageFlags flags;
	UnsignedByte data[MAX_NETWORK_MESSAGE_LEN];
	time_t lastSendTime;
	Int retries;
	Int length;
};
#pragma pack(pop)

static const int CmdMsgLen = 6; //< Minimum size of a command packet (Int + Unsigned Short)

// PRIVATE DATA ///////////////////////////////////////////////////////////////



// PUBLIC DATA ////////////////////////////////////////////////////////////////

/// The Network singleton instance
NetworkInterface *TheNetwork = nullptr;

// PRIVATE PROTOTYPES /////////////////////////////////////////////////////////

/**
 * The Network class is used to instantiate a singleton which
 * implements the interface to all Network operations such as message stream processing and network communications.
 */
class Network : public NetworkInterface
{
public:
	//---------------------------------------------------------------------------------------
	// Setup / Teardown functions
	Network();
	virtual ~Network() override;
	virtual void init() override;																				///< Initialize or re-initialize the instance
	virtual void reset() override;																				///< Reinitialize the network
	virtual void update() override;																			///< Process command list
	virtual void liteupdate() override;																	///< Do a lightweight update to send packets and pass messages.
	Bool deinit();																			///< Shutdown connections, release memory

	virtual void setLocalAddress(UnsignedInt ip, UnsignedInt port) override;
	virtual UnsignedInt getRunAhead() override { return m_runAhead; }
	virtual UnsignedInt getBufferedFramesAvailable() override;
	virtual UnsignedInt getFrameRate() override { return m_frameRate; }
	virtual UnsignedInt getPacketArrivalCushion() override;								///< Returns the smallest packet arrival cushion since this was last called.
	virtual Bool isFrameDataReady() override;
	virtual Bool isStalling() override;
	virtual void parseUserList( const GameInfo *game ) override;
	virtual void startGame() override;																			///< Sets the network game frame counter to -1

	virtual void sendChat(UnicodeString text, Int playerMask) override;
	virtual void sendDisconnectChat(UnicodeString text) override;

	virtual void sendFile(AsciiString path, UnsignedByte playerMask, UnsignedShort commandID) override;
	virtual UnsignedShort sendFileAnnounce(AsciiString path, UnsignedByte playerMask) override;
	virtual Int getFileTransferProgress(Int playerID, AsciiString path) override;
	virtual Bool areAllQueuesEmpty() override;

	virtual void quitGame() override;
	virtual void selfDestructPlayer(Int index) override;


	virtual void voteForPlayerDisconnect(Int slot) override;
	virtual Bool isPacketRouter() override;

	// Bandwidth metrics
	virtual Real getIncomingBytesPerSecond() override;
	virtual Real getIncomingPacketsPerSecond() override;
	virtual Real getOutgoingBytesPerSecond() override;
	virtual Real getOutgoingPacketsPerSecond() override;
	virtual Real getUnknownBytesPerSecond() override;
	virtual Real getUnknownPacketsPerSecond() override;

	// Multiplayer Load Progress Functions
	virtual void updateLoadProgress( Int percent ) override;
	virtual void loadProgressComplete() override;
	virtual void sendTimeOutGameStart() override;

#if defined(RTS_DEBUG)
	// Disconnect screen testing
	virtual void toggleNetworkOn() override;
#endif

	// Exposing some info contained in the Connection Manager
	virtual UnsignedInt getLocalPlayerID() override;
	virtual UnicodeString getPlayerName(Int playerNum) override;
	virtual Int getNumPlayers() override;

	virtual Int getAverageFPS() override { return m_conMgr->getAverageFPS(); }
	virtual Int getSlotAverageFPS(Int slot) override;

	virtual void attachTransport(Transport *transport) override;
	virtual void initTransport() override;

#if DEEP_CRC_TO_MEMORY
	virtual void setSawCRCMismatch(const UnicodeString& strMismatchDetails) override;
#else
	virtual void setSawCRCMismatch() override;
#endif
	virtual Bool sawCRCMismatch() override { return m_sawCRCMismatch; }
	virtual Bool isPlayerConnected( Int playerID ) override;

	virtual void notifyOthersOfCurrentFrame() override;														///< Tells all the other players what frame we are on.
	virtual void notifyOthersOfNewFrame(UnsignedInt frame) override;								///< Tells all the other players that we are on a new frame.

	virtual Int  getExecutionFrame() override;																			///< Returns the next valid frame for simultaneous command execution.

	// For disconnect blame assignment
	virtual UnsignedInt getPingFrame() override;
	virtual Int getPingsSent() override;
	virtual Int getPingsReceived() override;

protected:
	void GetCommandsFromCommandList();														///< Remove commands from TheCommandList and put them on the Network command list.
	void SendCommandsToConnectionManager();												///< Send the new commands to the ConnectionManager
	Bool AllCommandsReady(UnsignedInt frame);											///< Do we have all the commands for the given frame?
	void RelayCommandsToCommandList(UnsignedInt frame);						///< Put the commands for the given frame onto TheCommandList.
	static Bool isMessageTypeWithinNetworkRange(GameMessage::Type type);
	void updateLogicFrame();																			///< Send our frame info to the other players when the logic frame has changed.
	Bool processCommand(GameMessage *msg);												///< Whatever needs to be done as a result of this command, do it now.
	void processFrameSynchronizedNetCommand(NetCommandRef *msg);	///< If there is a network command that needs to be executed at the same frame number on all clients, it happens here.
	void processRunAheadCommand(NetRunAheadCommandMsg *msg);			///< Do what needs to be done when we get a new run ahead command.
	void processDestroyPlayerCommand(NetDestroyPlayerCommandMsg *msg);	///< Do what needs to be done when we need to destroy a player.
	void endOfGameCheck();																				///< Checks to see if its ok to leave this game.  If it is, send the apropriate command to the game logic.
	Bool timeForNewFrame();

	ConnectionManager *m_conMgr;																	///< The connection manager object

	UnsignedInt m_lastFrame;																			///< The last game logic frame that was processed.

	NetLocalStatus m_localStatus;															///< My local status as a player in this game.

	Int m_runAhead;																						///< The current run ahead of the game.
	Int m_frameRate;
	Int m_lastExecutionFrame;																	///< The highest frame number that a command could have been executed on.
	Int m_lastFrameCompleted;
	Bool m_didSelfSlug;
	// GeneralsX @bugfix BenderAI 13/02/2026 Use int64_t instead of __int64 (C99 standard, fighter19 pattern)
	int64_t m_perfCountFreq;														///< The frequency of the performance counter.

	int64_t m_nextFrameTime;														///< When did we execute the last frame?  For slugging the GameLogic...

	Bool m_frameDataReady;																		///< Is the frame data for the next frame ready to be executed by TheGameLogic?
	Bool m_isStalling;

	// CRC info
	Bool m_checkCRCsThisFrame;
	Bool m_sawCRCMismatch;
	std::vector<UnsignedInt> m_CRC[MAX_SLOTS];
	std::list<Int> m_playersToDisconnect;
	GameWindow *m_messageWindow;

#if defined(RTS_DEBUG)
	Bool m_networkOn;
#endif
};

UnsignedInt Network::getPingFrame()
{
	return (m_conMgr)?m_conMgr->getPingFrame():0;
}

Int Network::getPingsSent()
{
	return (m_conMgr)?m_conMgr->getPingsSent():0;
}

Int Network::getPingsReceived()
{
	return (m_conMgr)?m_conMgr->getPingsReceived():0;
}

Bool Network::isPlayerConnected( Int playerID ) {
	if (playerID == getLocalPlayerID()) {
		return m_localStatus == NETLOCALSTATUS_INGAME || m_localStatus == NETLOCALSTATUS_LEAVING;
	}
	return m_conMgr->isPlayerConnected(playerID);
}


// PRIVATE FUNCTIONS //////////////////////////////////////////////////////////

///////////////////////////////////////////////////////////////////////////////
// PUBLIC FUNCTIONS ///////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

/**
 * This creates a network object and returns it.
 */
NetworkInterface *NetworkInterface::createNetwork()
{
	return NEW Network;
}

////////////////////////////////////////////////////////////////////////////////

/**
 * The constructor.
 */
Network::Network()
{
	m_checkCRCsThisFrame = FALSE;
	m_didSelfSlug = FALSE;
	m_frameDataReady = FALSE;
	m_isStalling = FALSE;
	m_sawCRCMismatch = FALSE;
	m_conMgr = nullptr;
	m_messageWindow = nullptr;

#if defined(RTS_DEBUG)
	m_networkOn = TRUE;
#endif
}

/**
 * The destructor.
 */
Network::~Network()
{
	deinit();
}

/**
 * This basically releases all the memory.
 */
Bool Network::deinit()
{
	if (m_conMgr)
	{
		m_conMgr->destroyGameMessages();
		delete m_conMgr;
		m_conMgr = nullptr;
	}
	if (m_messageWindow) {
		TheWindowManager->winDestroy(m_messageWindow);
		m_messageWindow = nullptr;
	}

	return true;
}

/**
 * Takes the network back to the initial state.
 */
void Network::reset() {
	init();
}

/**
 * Initializes all the network subsystems.
 */
void Network::init()
{
	if (!deinit())
	{
		DEBUG_LOG(("Could not deinit network prior to init!"));
		return;
	}

	m_conMgr = NEW ConnectionManager;
	m_conMgr->init();
	UAPause_reset();

	m_lastFrame = 0;
	// GeneralsX @feature Codex 22/11/2026 Start all peers with the same one-second command horizon and tick rate.
	m_frameRate = LOGICFRAMES_PER_SECOND;
	m_runAhead = clamp<Int>(MIN_RUNAHEAD, m_frameRate, MAX_FRAMES_AHEAD / 2);
	m_lastExecutionFrame = m_runAhead - 1; // subtract 1 since we're starting on frame 0
	m_lastFrameCompleted = m_runAhead - 1; // subtract 1 since we're starting on frame 0
	m_frameDataReady = FALSE;
	m_isStalling = FALSE;
	m_didSelfSlug = FALSE;

	m_localStatus = NETLOCALSTATUS_PREGAME;

	// GeneralsX @bugfix GitHubCopilot 27/04/2026 Align Linux network timing with nanosecond clock frequency
	#ifdef _WIN32
	QueryPerformanceFrequency((LARGE_INTEGER *)&m_perfCountFreq);
	#else
	m_perfCountFreq = 1000000000; // Linux CLOCK_MONOTONIC uses nanoseconds
	#endif
	m_nextFrameTime = 0;
	m_sawCRCMismatch = FALSE;
	m_checkCRCsThisFrame = FALSE;

	DEBUG_LOG(("Network timing values:"));
	DEBUG_LOG(("NetworkFPSHistoryLength: %d", TheGlobalData->m_networkFPSHistoryLength));
	DEBUG_LOG(("NetworkLatencyHistoryLength: %d", TheGlobalData->m_networkLatencyHistoryLength));
	DEBUG_LOG(("NetworkRunAheadMetricsTime: %d", TheGlobalData->m_networkRunAheadMetricsTime));
	DEBUG_LOG(("NetworkCushionHistoryLength: %d", TheGlobalData->m_networkCushionHistoryLength));
	DEBUG_LOG(("NetworkRunAheadSlack: %d", TheGlobalData->m_networkRunAheadSlack));
	DEBUG_LOG(("NetworkKeepAliveDelay: %d", TheGlobalData->m_networkKeepAliveDelay));
	DEBUG_LOG(("NetworkDisconnectTime: %d", TheGlobalData->m_networkDisconnectTime));
	DEBUG_LOG(("NetworkPlayerTimeoutTime: %d", TheGlobalData->m_networkPlayerTimeoutTime));
	DEBUG_LOG(("NetworkDisconnectScreenNotifyTime: %d", TheGlobalData->m_networkDisconnectScreenNotifyTime));
	DEBUG_LOG(("Other network stuff:"));
	DEBUG_LOG(("FRAME_DATA_LENGTH = %d", FRAME_DATA_LENGTH));
	DEBUG_LOG(("FRAMES_TO_KEEP = %d", FRAMES_TO_KEEP));


#if defined(RTS_DEBUG)
	m_networkOn = TRUE;
#endif
}

#if DEEP_CRC_TO_MEMORY
void Network::setSawCRCMismatch(const UnicodeString& strMismatchDetails)
#else
void Network::setSawCRCMismatch()
#endif
{
	m_sawCRCMismatch = TRUE;
	// GeneralsX @build GitHubCopilot 12/04/2026 Surface mismatch UI activation in manual Linux/macOS captures.
	/* 	fprintf(stderr, "[LAN86] setSawCRCMismatch logicFrame=%u latestMismatchFrame=%d runAhead=%d\n",
		TheGameLogic->getFrame(), TheGameLogic->getFrame() - m_runAhead - 1, m_runAhead); */

	TheScriptActions->closeWindows( TRUE );
	m_messageWindow = TheWindowManager->winCreateFromScript("Menus/CRCMismatch.wnd");
	TheScriptEngine->startEndGameTimer();

	TheRecorder->logCRCMismatch();

	// dump GameLogic random seed
	DEBUG_LOG(("Latest frame for mismatch = %d GameLogic frame = %d",
		TheGameLogic->getFrame()-m_runAhead-1, TheGameLogic->getFrame()));
	DEBUG_LOG(("GetGameLogicRandomSeedCRC() = %d", GetGameLogicRandomSeedCRC()));

	// dump CRCs
	{
		DEBUG_LOG(("--- GameState Dump ---"));
#ifdef DEBUG_CRC
		outputCRCDumpLines();
#endif
		DEBUG_LOG(("------ End Dump ------"));
	}
	{
		DEBUG_LOG(("--- DebugInfo Dump ---"));
#ifdef DEBUG_CRC
		outputCRCDebugLines();
#endif
		DEBUG_LOG(("------ End Dump ------"));
	}
}

/**
 * Take a user list and build the connection queues and player lists and stuff like that.
 */
void Network::parseUserList( const GameInfo *game )
{
	if (!game)
	{
		DEBUG_LOG(("FAILED parseUserList with a null game"));
		return;
	}

	m_conMgr->parseUserList(game);

	// Now that we have the players in this game, we need to reset the FrameData stuff.
	m_conMgr->destroyGameMessages();
	m_conMgr->zeroFrames(1, m_runAhead-1); ///< we zero out m_runAhead frames +1 because the game actually starts at frame 1.
}

/**
 * Guess what, we're starting a game!
 */
void Network::startGame() {
}

/**
 * Tell the network which ip address the user has chosen to use.  Well ok, they probably didn't choose
 * it explicitly, but regardless, this is the one we're going to use.
 */
void Network::setLocalAddress(UnsignedInt ip, UnsignedInt port) {
	DEBUG_ASSERTCRASH(m_conMgr != nullptr, ("Connection manager does not exist."));
	if (m_conMgr != nullptr) {
		m_conMgr->setLocalAddress(ip, port);
	}
}

/**
 * Tell the network to initialize the transport object
 */
void Network::initTransport() {
	DEBUG_ASSERTCRASH(m_conMgr != nullptr, ("Connection manager does not exist."));
	if (m_conMgr != nullptr) {
		m_conMgr->initTransport();
	}
}

void Network::attachTransport(Transport *transport) {
	DEBUG_ASSERTCRASH(m_conMgr != nullptr, ("Connection manager does not exist."));
	if (m_conMgr != nullptr) {
		m_conMgr->attachTransport(transport);
	}
}

Bool Network::isMessageTypeWithinNetworkRange(GameMessage::Type type) {
	return type > GameMessage::MSG_BEGIN_NETWORK_MESSAGES && type < GameMessage::MSG_END_NETWORK_MESSAGES;
}

/**
 * Take commands from TheCommandList and give them to the connection manager for transport.
 */
// TheSuperHackers @refactor The logic frame update no longer depends on a MSG_FRAME_TICK in TheCommandList.
// It now runs once before any message is sent, and on logic frame 1 it puts the local player in game.
void Network::GetCommandsFromCommandList() {
	updateLogicFrame();

	GameMessage *msg = TheCommandList->getFirstMessage();
	GameMessage *next = nullptr;
	while (msg != nullptr) {
		next = msg->next();
		if (isMessageTypeWithinNetworkRange(msg->getType())) {
			// Is this something we should be sending to the other players?
			if (m_localStatus == NETLOCALSTATUS_INGAME) {
				m_conMgr->sendLocalGameMessage(msg, getExecutionFrame());
			}
			TheCommandList->removeMessage(msg); // This does not destroy msg's prev and next pointers, so they should still be valid.
			deleteInstance(msg);
		} else {
			if (processCommand(msg)) {
				TheCommandList->removeMessage(msg);
				deleteInstance(msg);
			}
		}
		msg = next;
	}
}

Int Network::getExecutionFrame() {
	Int logicFrame = TheGameLogic->getFrame() + m_runAhead;
	if (logicFrame > m_lastExecutionFrame) {
		m_lastExecutionFrame = logicFrame;
		return (logicFrame);
	}
	return m_lastExecutionFrame;
}

/**
 * Check to see if the logic frame number has changed to see if we need to
 * send our info for the last frame to the other players.
 */
void Network::updateLogicFrame()
{
	if ((m_lastFrame != TheGameLogic->getFrame()) || (m_localStatus == NETLOCALSTATUS_PREGAME)) {
		// If this is the start of a new game logic frame, then tell the connection manager that the last
		// frame is over and that it should now produce a frame info packet for the other players.

		if (m_localStatus == NETLOCALSTATUS_PREGAME) {
			// a sort-of-hack that prevents extraneous frames from being executed before the game actually starts.
			// Ideally this shouldn't be necessary, but I don't think its hurting anything by being here.
			if (TheGameLogic->getFrame() == 1) {
				m_localStatus = NETLOCALSTATUS_INGAME;
				NetCommandList *netcmdlist = m_conMgr->getFrameCommandList(0); // clear out frame 0 since we skipped it
				deleteInstance(netcmdlist);
			} else {
				return;
			}
		}

		// Only send frame info packets for frames where we are actually going to be in the game.
		// The reason is so we don't have to wait for frame info packets to be sent that aren't going to
		// matter anyways when we actually try to leave the game ourselves.
		if (m_localStatus == NETLOCALSTATUS_INGAME) {
			Int executionFrame = getExecutionFrame();

			// Send command counts for all the frames we can.
			for (Int i = m_lastFrameCompleted + 1; i < executionFrame; ++i) {
				m_conMgr->processFrameTick(i);
				//DEBUG_LOG(("Network::processCommand - calling processFrameTick for frame %d", i));
				m_lastFrameCompleted = i;
			}
		}

		//DEBUG_LOG(("Next Execution Frame - %d, last frame completed - %d", getExecutionFrame(), m_lastFrameCompleted));
		m_lastFrame = TheGameLogic->getFrame();
	}
}

/**
 * This is where any processing that needs to be done for specific game messages.
 * Return true if the message should be "eaten" by the network.
 */
Bool Network::processCommand(GameMessage *msg)
{
	// Are we leaving the game?
	// This has to happen after the check to see if this is the start of a new logic frame.
	// The reason is that we have to send all the frame info packets necessary to get to the
	// frame where everyone else is going to see that we left.
	if ((msg->getType() == GameMessage::MSG_CLEAR_GAME_DATA) && (m_localStatus == NETLOCALSTATUS_INGAME)) {
		Int executionFrame = getExecutionFrame();
		DEBUG_LOG(("Network::processCommand - local player leaving, executionFrame = %d, player leaving on frame %d", executionFrame, executionFrame+1));

		m_conMgr->handleLocalPlayerLeaving(executionFrame+1);
		m_conMgr->processFrameTick(executionFrame); // This is the last command we will execute, so send the command count.
																								// Also, we are guaranteed not to send any more commands for this frame
																								// since the local status will change to "Leaving" so we don't have to
																								// worry about messing up the other players.
		m_conMgr->processFrameTick(executionFrame+1); // since we send it for executionFrame+1, we need to process both ticks
		m_lastFrameCompleted = executionFrame;
		DEBUG_LOG(("Network::processCommand - player leaving on frame %d", executionFrame));
		m_localStatus = NETLOCALSTATUS_LEAVING;
		return TRUE;
	}
	return FALSE;
}

/**
 * returns true if all the commands are ready for the given frame.
 */
Bool Network::AllCommandsReady(UnsignedInt frame) {
	if (m_conMgr == nullptr) {
		return TRUE;
	}

	if (m_localStatus == NETLOCALSTATUS_PREGAME) {
		return TRUE;
	}

	if (m_localStatus == NETLOCALSTATUS_POSTGAME) {
		return TRUE;
	}

	return m_conMgr->allCommandsReady(frame);// && m_conMgr->allCRCsReady(frame);
}

UnsignedInt Network::getBufferedFramesAvailable() {
	UnsignedInt currentFrame = TheGameLogic->getFrame();
	UnsignedInt readyCount = 0;
	// Limit the search so we don't loop forever if network is somehow way ahead
	while(AllCommandsReady(currentFrame + readyCount) && readyCount < 100) {
		readyCount++;
	}
	return readyCount;
}

/**
 * Take commands from the connection manager and put them on TheCommandList.
 * The commands need to be put on in the same order across all clients.
 */
void Network::RelayCommandsToCommandList(UnsignedInt frame) {
	if ((m_conMgr == nullptr) || (m_localStatus == NETLOCALSTATUS_PREGAME)) {
		return;
	}
	m_checkCRCsThisFrame = FALSE;
	NetCommandList *netcmdlist = m_conMgr->getFrameCommandList(frame);
	NetCommandRef *msg = netcmdlist->getFirstMessage();
	while (msg != nullptr) {
		NetCommandType cmdType = msg->getCommand()->getNetCommandType();
		if (cmdType == NETCOMMANDTYPE_GAMECOMMAND) {
			//DEBUG_LOG(("Network::RelayCommandsToCommandList - appending command %d of type %s to command list on frame %d", msg->getCommand()->getID(), ((NetGameCommandMsg *)msg->getCommand())->constructGameMessage()->getCommandAsString(), TheGameLogic->getFrame()));
			TheCommandList->appendMessage(((NetGameCommandMsg *)msg->getCommand())->constructGameMessage());
		} else {
			processFrameSynchronizedNetCommand(msg);
		}
		msg = msg->getNext();
	}

	for (std::list<Int>::iterator selfDestructIt = m_playersToDisconnect.begin(); selfDestructIt != m_playersToDisconnect.end(); ++selfDestructIt)
	{
		//Int playerToDisconnect = *selfDestructIt;
		//GameMessage *msg = newInstance(GameMessage)( GameMessage::MSG_SELF_DESTRUCT );
		//msg->friend_setPlayerIndex(playerToDisconnect);
		//msg->appendBooleanArgument(TRUE);
		//TheCommandList->appendMessage(msg);
	}
	m_playersToDisconnect.clear();

	deleteInstance(netcmdlist);
}

/**
 * This is where network commands that need to be executed on the same frame should be executed.
 */
void Network::processFrameSynchronizedNetCommand(NetCommandRef *msg) {
	NetCommandMsg *cmdMsg = msg->getCommand();
	if (cmdMsg->getNetCommandType() == NETCOMMANDTYPE_PLAYERLEAVE) {
		PlayerLeaveCode retval = m_conMgr->processPlayerLeave((NetPlayerLeaveCommandMsg *)cmdMsg);
		if (retval == PLAYERLEAVECODE_LOCAL) {
			DEBUG_LOG(("Network::processFrameSynchronizedNetCommand - Local player left the game on frame %d.", TheGameLogic->getFrame()));
			m_localStatus = NETLOCALSTATUS_LEFT;
		} else if (retval == PLAYERLEAVECODE_PACKETROUTER) {
			DEBUG_LOG(("Network::processFrameSynchronizedNetCommand - Packet router left the game on frame %d", TheGameLogic->getFrame()));
		} else {
			DEBUG_LOG(("Network::processFrameSynchronizedNetCommand - Client left the game on frame %d", TheGameLogic->getFrame()));
		}
	}
	else if (cmdMsg->getNetCommandType() == NETCOMMANDTYPE_RUNAHEAD) {
		NetRunAheadCommandMsg *netmsg = (NetRunAheadCommandMsg *)cmdMsg;
		processRunAheadCommand(netmsg);
		DEBUG_LOG_LEVEL(DEBUG_LEVEL_NET, ("command to set run ahead to %d and frame rate to %d on frame %d actually executed on frame %d", netmsg->getRunAhead(), netmsg->getFrameRate(), netmsg->getExecutionFrame(), TheGameLogic->getFrame()));
	}
	else if (cmdMsg->getNetCommandType() == NETCOMMANDTYPE_DESTROYPLAYER) {
		NetDestroyPlayerCommandMsg *netmsg = (NetDestroyPlayerCommandMsg *)cmdMsg;
		processDestroyPlayerCommand(netmsg);
	}
}

void Network::processRunAheadCommand(NetRunAheadCommandMsg *msg) {
	m_runAhead = msg->getRunAhead();
	m_frameRate = msg->getFrameRate();
	time_t frameGrouping = (1000 * m_runAhead) / m_frameRate; // number of miliseconds between packet sends
	frameGrouping = frameGrouping / 2; // since we only want the latency for one way to be a factor.
//	DEBUG_LOG(("Network::processRunAheadCommand - trying to set frame grouping to %d.  run ahead = %d, m_frameRate = %d", frameGrouping, m_runAhead, m_frameRate));
	if (frameGrouping < 1) {
		frameGrouping = 1; // Having a value less than 1 doesn't make sense.
	}
	if (frameGrouping > 500) {
		frameGrouping = 500; // Max of a half a second.
	}
	m_conMgr->setFrameGrouping(frameGrouping);
}

void Network::processDestroyPlayerCommand(NetDestroyPlayerCommandMsg *msg)
{
	UnsignedInt slotIndex = msg->getPlayerIndex();
	DEBUG_ASSERTCRASH(slotIndex < MAX_SLOTS, ("Bad slot index"));
	if (slotIndex >= MAX_SLOTS)
		return;

	Player *pPlayer = ThePlayerList->getPlayerFromSlotIndex(slotIndex);
	if (pPlayer)
	{
		GameMessage *msg = newInstance(GameMessage)(GameMessage::MSG_SELF_DESTRUCT);
#if RETAIL_COMPATIBLE_CRC
		const Bool transferAssets = FALSE;
#else
		const Bool transferAssets = TRUE;
#endif
		msg->appendBooleanArgument(transferAssets);
		msg->friend_setPlayerIndex(pPlayer->getPlayerIndex());
		TheCommandList->appendMessage(msg);
	}

	DEBUG_LOG(("Saw DestroyPlayer from %d about %d for frame %d on frame %d", msg->getPlayerID(), msg->getPlayerIndex(),
		msg->getExecutionFrame(), TheGameLogic->getFrame()));
}

/**
 * Service queues, process message stream, etc
 */
void Network::update()
{
//
// 1. Take Commands off TheCommandList, hand them off to the ConnectionManager.
// 2. Call ConnectionManager->update;
// 3. Check to see if all the commands for the next frame are there.
// 4. If all commands are there, put that frame's commands on TheCommandList.
//
	m_frameDataReady = FALSE;
	m_isStalling = FALSE;

#if defined(RTS_DEBUG)
	if (m_networkOn == FALSE) {
		return;
	}
#endif

	GetCommandsFromCommandList(); // Remove commands from TheCommandList and send them to the connection manager.
	if (m_conMgr != nullptr) {
		if (m_localStatus == NETLOCALSTATUS_INGAME) {
			m_conMgr->updateRunAhead(m_runAhead, m_frameRate, m_didSelfSlug, getExecutionFrame());
			m_didSelfSlug = FALSE;
		}
		//m_conMgr->update(); // Do the priority thing, packetize thing. This also calls the Transport::update function.
									 // depacketizes the incoming packets and puts them on the Network command list.
	}

	liteupdate();

	if (m_localStatus == NETLOCALSTATUS_LEFT) {
		// || (m_localStatus == NETLOCALSTATUS_LEAVING)) {
		endOfGameCheck();
	}

	if (AllCommandsReady(TheGameLogic->getFrame())) {
		// If all the commands are ready for the next frame...
		m_conMgr->handleAllCommandsReady();
//		DEBUG_LOG(("Network::update - frame %d is ready", TheGameLogic->getFrame()));
		if (UAPause_blocksFrame(TheGameLogic->getFrame())) {
			// UA build: the game is paused by a player; hold this frame on every peer.
		}
		else if (timeForNewFrame()) {
			// This needs to come after any other pre-frame execution checks as this changes the timing variables.
			RelayCommandsToCommandList(TheGameLogic->getFrame());	// Put the commands for the next frame on TheCommandList.
			m_frameDataReady = TRUE; // Tell the GameEngine to run the commands for the new frame.
		}
	}
	else {
		// GeneralsX @bugfix GitHubCopilot 27/04/2026 Keep stall check in nanoseconds on Linux
		int64_t curTime;
		#ifdef _WIN32
		QueryPerformanceCounter((LARGE_INTEGER *)&curTime);
		#else
		struct timespec ts;
		clock_gettime(CLOCK_MONOTONIC, &ts);
		curTime = static_cast<int64_t>(ts.tv_sec) * 1000000000 + ts.tv_nsec;
		#endif
		m_isStalling = curTime >= m_nextFrameTime;
	}
}

void Network::liteupdate() {

#if defined(RTS_DEBUG)
	if (m_networkOn == FALSE) {
		return;
	}
#endif

	if (m_conMgr != nullptr) {
		if (m_localStatus == NETLOCALSTATUS_PREGAME) {
			m_conMgr->update(FALSE);
		} else {
			m_conMgr->update(TRUE);
		}
	}
}

void Network::endOfGameCheck() {
	if (m_conMgr != nullptr) {
		if (m_conMgr->canILeave()) {
			m_conMgr->disconnectLocalPlayer();
			TheGameLogic->exitGame();
			m_localStatus = NETLOCALSTATUS_POSTGAME;

			DEBUG_LOG(("Network::endOfGameCheck - about to show the shell"));
		}
#if defined(RTS_DEBUG)
		else {
			m_conMgr->debugPrintConnectionCommands();
		}
#endif
	}
}

Bool Network::timeForNewFrame() {
	// GeneralsX @bugfix GitHubCopilot 27/04/2026 Keep network frame pacing in nanoseconds on Linux
	int64_t curTime;
	#ifdef _WIN32
	QueryPerformanceCounter((LARGE_INTEGER *)&curTime);
	#else
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	curTime = static_cast<int64_t>(ts.tv_sec) * 1000000000 + ts.tv_nsec;
	#endif
	int64_t frameDelay = m_perfCountFreq / m_frameRate;

	/*
	 * If we're pushing up against the edge of our run ahead, we should slow the framerate down a bit
	 * to avoid being frozen by spikes in network lag.  This will happen if another user's computer is
	 * running too far behind us, so we need to slow down to let them catch up.
	 */
	if (m_conMgr != nullptr) {
		Real cushion = m_conMgr->getMinimumCushion();
		Real runAheadPercentage = m_runAhead * (TheGlobalData->m_networkRunAheadSlack / (Real)100.0); // If we are at least 50% into our slack, we need to slow down.
		if (cushion < runAheadPercentage) {
			int64_t oldFrameDelay = frameDelay;
			frameDelay += oldFrameDelay / 10; // temporarily decrease the frame rate by 20%.
//			DEBUG_LOG(("Average cushion = %f, run ahead percentage = %f.  Adjusting frameDelay from %I64d to %I64d", cushion, runAheadPercentage, oldFrameDelay, frameDelay));
			m_didSelfSlug = TRUE;
//		} else {
//			DEBUG_LOG(("Average cushion = %f, run ahead percentage = %f", cushion, runAheadPercentage));
		}
	}

	// Check to see if we can run another frame.
	if (curTime >= m_nextFrameTime) {
//		DEBUG_LOG(("Allowing a new frame, frameDelay = %I64d, curTime - m_nextFrameTime = %I64d", frameDelay, curTime - m_nextFrameTime));

//		if (m_nextFrameTime + frameDelay < curTime) {
		if ((m_nextFrameTime + (2 * frameDelay)) < curTime) {
			// If we get too far behind on our framerate we need to reset the nextFrameTime thing.
			m_nextFrameTime = curTime;
//			DEBUG_LOG(("Initializing m_nextFrameTime to %I64d", m_nextFrameTime));
		} else {
			// Set the soonest possible starting time for the next frame.
			m_nextFrameTime += frameDelay;
//			DEBUG_LOG(("m_nextFrameTime = %I64d", m_nextFrameTime));
		}

		return TRUE;
	}
//	DEBUG_LOG(("Slowing down frame rate. frame rate = %d, frame delay = %I64d, curTime - m_nextFrameTime = %I64d", m_frameRate, frameDelay, curTime - m_nextFrameTime));
	return FALSE;
}

/**
 * Returns true if the game commands for the next frame have been put on the command list.
 */
Bool Network::isFrameDataReady() {
	return (m_frameDataReady || (m_localStatus == NETLOCALSTATUS_LEFT));
}

Bool Network::isStalling()
{
	return m_isStalling;
}

/**
 * returns the number of incoming bytes per second averaged over the last 30 sec.
 */
Real Network::getIncomingBytesPerSecond()
{
	if (m_conMgr)
		return m_conMgr->getIncomingBytesPerSecond();
	else
	  return 0.0;
}

/**
 * returns the number of incoming packets per second averaged over the last 30 sec.
 */
Real Network::getIncomingPacketsPerSecond()
{
	if (m_conMgr)
		return m_conMgr->getIncomingPacketsPerSecond();
	else
	  return 0.0;
}

/**
 * returns the number of outgoing bytes per second averaged over the last 30 sec.
 */
Real Network::getOutgoingBytesPerSecond()
{
	if (m_conMgr)
		return m_conMgr->getOutgoingBytesPerSecond();
	else
	  return 0.0;
}

/**
 * returns the number of outgoing packets per second averaged over the last 30 sec.
 */
Real Network::getOutgoingPacketsPerSecond()
{
	if (m_conMgr)
		return m_conMgr->getOutgoingPacketsPerSecond();
	else
	  return 0.0;
}

/**
 * returns the number of bytes received per second that are not from a generals client averaged over 30 sec.
 */
Real Network::getUnknownBytesPerSecond()
{
	if (m_conMgr)
		return m_conMgr->getUnknownBytesPerSecond();
	else
	  return 0.0;
}

/**
 * returns the number of packets received per second that are not from a generals client averaged over 30 sec.
 */
Real Network::getUnknownPacketsPerSecond()
{
	if (m_conMgr)
		return m_conMgr->getUnknownPacketsPerSecond();
	else
	  return 0.0;
}

/**
 * returns the smallest packet arrival cushion since this was last called.
 */
UnsignedInt Network::getPacketArrivalCushion()
{
	if (m_conMgr)
		return m_conMgr->getPacketArrivalCushion();
	else
		return 0;
}

/**
 * Sends a line of chat to the other players
 */
void Network::sendChat(UnicodeString text, Int playerMask) {
	Int executionFrame = getExecutionFrame();
	m_conMgr->sendChat(text, playerMask, executionFrame);
}

/**
 * Sends a line of chat to the other players using the disconnect manager.
 */
void Network::sendDisconnectChat(UnicodeString text) {
	m_conMgr->sendDisconnectChat(text);
}

// send a file.  woohoo.
void Network::sendFile(AsciiString path, UnsignedByte playerMask, UnsignedShort commandID)
{
	m_conMgr->sendFile(path, playerMask, commandID);
}

// send a file.  woohoo.
UnsignedShort Network::sendFileAnnounce(AsciiString path, UnsignedByte playerMask)
{
	return m_conMgr->sendFileAnnounce(path, playerMask);
}

Int Network::getFileTransferProgress(Int playerID, AsciiString path)
{
	return m_conMgr->getFileTransferProgress(playerID, path);
}

Bool Network::areAllQueuesEmpty()
{
	return m_conMgr->canILeave();
}

/**
 * Quit the game now.  This should only be called from the disconnect screen.
 */
void Network::quitGame() {
	if (m_conMgr != nullptr) {
		m_conMgr->quitGame();
	}

#if !RTS_GENERALS || !RETAIL_COMPATIBLE_CRC
	// Blow up / Transfer your units when you quit.  Like a normal quit menu quit.
	GameMessage *msg = TheMessageStream->appendMessage(GameMessage::MSG_SELF_DESTRUCT);
	msg->appendBooleanArgument(TRUE);
#endif

	TheGameLogic->exitGame();
	m_localStatus = NETLOCALSTATUS_POSTGAME;
	DEBUG_LOG(("Network::quitGame - quitting game..."));
}

void Network::selfDestructPlayer(Int index)
{
	m_playersToDisconnect.push_back(index);
}


Bool Network::isPacketRouter()
{
	return m_conMgr && m_conMgr->isPacketRouter();
}

/**
 * Register a vote towards a player being disconnected.
 */
void Network::voteForPlayerDisconnect(Int slot) {
	if (m_conMgr != nullptr) {
		m_conMgr->voteForPlayerDisconnect(slot);
	}
}

void Network::updateLoadProgress( Int percent )
{
	if (m_conMgr != nullptr) {
		m_conMgr->updateLoadProgress( percent );
	}
}

void Network::loadProgressComplete()
{
	if (m_conMgr != nullptr) {
		m_conMgr->loadProgressComplete();
	}
}

void Network::sendTimeOutGameStart()
{
	if (m_conMgr != nullptr) {
		m_conMgr->sendTimeOutGameStart();
	}
}


UnsignedInt Network::getLocalPlayerID()
{
if (m_conMgr != nullptr) {
		return m_conMgr->getLocalPlayerID();
	}
	return 49;
}
UnicodeString Network::getPlayerName(Int playerNum)
{
	if (playerNum == m_conMgr->getLocalPlayerID()) {
		if (m_localStatus != NETLOCALSTATUS_INGAME) {
			return UnicodeString::TheEmptyString;
		}
	}
	if (m_conMgr != nullptr) {
		return m_conMgr->getPlayerName( playerNum );
	}
	return UnicodeString::TheEmptyString;
}
Int Network::getNumPlayers()
{
	if (m_conMgr != nullptr) {
		return m_conMgr->getNumPlayers();
	}
	return -1;
}

Int Network::getSlotAverageFPS(Int slot) {
	if (m_conMgr != nullptr) {
		return m_conMgr->getSlotAverageFPS(slot);
	}
	return -1;
}

#if defined(RTS_DEBUG)
void Network::toggleNetworkOn() {
	if (m_networkOn == TRUE) {
		m_networkOn = FALSE;
	} else {
		m_networkOn = TRUE;
	}
}
#endif

void Network::notifyOthersOfCurrentFrame() {
	if (m_conMgr != nullptr) {
		m_conMgr->notifyOthersOfCurrentFrame(TheGameLogic->getFrame());
	}
}

void Network::notifyOthersOfNewFrame(UnsignedInt frame) {
	if (m_conMgr != nullptr) {
		m_conMgr->notifyOthersOfNewFrame(frame);
	}
}


//-------------------------------------------------------------------------------------------------
// UA build: Dota-style pause (see UAPause.h)
//-------------------------------------------------------------------------------------------------
static const UnsignedInt UA_PAUSE_DELAY_FRAMES = 3 * LOGICFRAMES_PER_SECOND;   // 3 s countdown before the pause
static const UnsignedInt UA_RESUME_DELAY_MS = 3000;                             // 3 s countdown before the game goes on
static UnsignedInt s_uaPauseFrame = 0;     // frame every peer holds; 0 = not paused
static UnsignedInt s_uaResumeAt = 0;       // wall clock (ms) at which a requested resume happens; 0 = none
static Bool s_uaPauseShown = FALSE;        // the local client has frozen sound and animations
static Int s_uaLastShownSecond = -1;
static const UnsignedInt UA_PAUSER_ONLY_MS = 60000;                            // the first minute only the one who paused can resume
static UnsignedInt s_uaPausedAtMs = 0;     // wall clock when the current pause was announced
static Bool s_uaPausedByMe = FALSE;        // the current pause was requested by this client
static Bool s_uaSendingMine = FALSE;       // set while this client's own pause request is processed locally
static UnicodeString s_uaPauser;           // name of the player who paused
static const wchar_t *UA_PAUSE_CMD = L"\x7fUAPAUSE ";
static const wchar_t *UA_PLAY_CMD = L"\x7fUAPLAY";

static UnsignedInt uaNowMs()
{
	return (UnsignedInt)timeGetTime();
}

void UAPause_reset()
{
	s_uaPauseFrame = 0;
	s_uaResumeAt = 0;
	s_uaPauseShown = FALSE;
	s_uaLastShownSecond = -1;
	s_uaPausedAtMs = 0;
	s_uaPausedByMe = FALSE;
	s_uaSendingMine = FALSE;
	s_uaPauser.clear();
}

Bool UAPause_isActive()
{
	return s_uaPauseFrame != 0;
}

void UAPause_toggleRequest()
{
	if (TheNetwork == nullptr || TheGameLogic == nullptr)
		return;
	UnicodeString text;
	if (s_uaPauseFrame != 0)
	{
		if (s_uaResumeAt != 0)
			return;   // already counting down to go on
		// decided by the sender only, so every peer still accepts the same resume message
		UnsignedInt held = uaNowMs() - s_uaPausedAtMs;
		if (!s_uaPausedByMe && held < UA_PAUSER_ONLY_MS)
		{
			if (TheInGameUI)
				TheInGameUI->message(UnicodeString(UA_T(L"\u0417\u043d\u044f\u0442\u0438 \u043f\u0430\u0443\u0437\u0443 \u043c\u043e\u0436\u0435 \u0442\u0456\u043b\u044c\u043a\u0438 %ls, \u0449\u0435 %d \u0441.", L"Only %ls can end the pause, for %d more s.")), s_uaPauser.str(), (Int)((UA_PAUSER_ONLY_MS - held + 999) / 1000));
			return;
		}
		text = UA_PLAY_CMD;
	}
	else
	{
		// Peers can run at most run-ahead frames past this client, so this frame is still ahead of every one of them.
		UnsignedInt frame = TheGameLogic->getFrame() + TheNetwork->getRunAhead() + UA_PAUSE_DELAY_FRAMES;
		text.format(L"%ls%u", UA_PAUSE_CMD, frame);
	}
	s_uaSendingMine = TRUE;
	TheNetwork->sendChat(text, 0xff);
	s_uaSendingMine = FALSE;
}

static Bool UADraw_handleChat(const wchar_t *t, const UnicodeString &playerName);

Bool UAPause_handleChat(const UnicodeString &text, const UnicodeString &playerName)
{
	const wchar_t *t = text.str();
	if (t == nullptr || t[0] != L'\x7f')
		return FALSE;
	if (UADraw_handleChat(t, playerName))
		return TRUE;
	if (wcsncmp(t, UA_PAUSE_CMD, wcslen(UA_PAUSE_CMD)) == 0)
	{
		UnsignedInt frame = (UnsignedInt)wcstoul(t + wcslen(UA_PAUSE_CMD), nullptr, 10);
		if (frame != 0 && (s_uaPauseFrame == 0 || frame < s_uaPauseFrame))
		{
			s_uaPauseFrame = frame;
			s_uaResumeAt = 0;
			s_uaLastShownSecond = -1;
			s_uaPausedAtMs = uaNowMs();
			s_uaPausedByMe = s_uaSendingMine;
			s_uaPauser = playerName;
			if (TheInGameUI)
				TheInGameUI->message(UnicodeString(UA_T(L"%ls \u0441\u0442\u0430\u0432\u0438\u0442\u044c \u0433\u0440\u0443 \u043d\u0430 \u043f\u0430\u0443\u0437\u0443 \u0447\u0435\u0440\u0435\u0437 3 \u0441\u0435\u043a\u0443\u043d\u0434\u0438.", L"%ls pauses the game in 3 seconds.")), playerName.str());
		}
		return TRUE;
	}
	if (wcsncmp(t, UA_PLAY_CMD, wcslen(UA_PLAY_CMD)) == 0)
	{
		if (s_uaPauseFrame != 0 && s_uaResumeAt == 0)
		{
			s_uaResumeAt = uaNowMs() + UA_RESUME_DELAY_MS;
			s_uaLastShownSecond = -1;
			if (TheInGameUI)
				TheInGameUI->message(UnicodeString(UA_T(L"%ls \u043f\u0440\u043e\u0434\u043e\u0432\u0436\u0443\u0454 \u0433\u0440\u0443 \u0447\u0435\u0440\u0435\u0437 3 \u0441\u0435\u043a\u0443\u043d\u0434\u0438.", L"%ls resumes the game in 3 seconds.")), playerName.str());
		}
		return TRUE;
	}
	return TRUE; // some other hidden command: never shown as chat
}

Bool UAPause_blocksFrame(UnsignedInt frame)
{
	if (s_uaPauseFrame == 0)
		return FALSE;
	if (frame < s_uaPauseFrame)
	{
		// countdown to the pause
		Int left = (Int)((s_uaPauseFrame - frame + LOGICFRAMES_PER_SECOND - 1) / LOGICFRAMES_PER_SECOND);
		if (left <= 3 && left != s_uaLastShownSecond && TheInGameUI)
		{
			s_uaLastShownSecond = left;
			TheInGameUI->message(UnicodeString(UA_T(L"\u041f\u0430\u0443\u0437\u0430 \u0447\u0435\u0440\u0435\u0437 %d...", L"Pause in %d...")), left);
		}
		return FALSE;
	}
	if (s_uaResumeAt != 0)
	{
		UnsignedInt now = uaNowMs();
		if ((Int)(now - s_uaResumeAt) >= 0)
		{
			s_uaPauseFrame = 0;
			s_uaResumeAt = 0;
			s_uaLastShownSecond = -1;
			if (s_uaPauseShown && TheGameLogic)
				TheGameLogic->setGamePaused(FALSE);
			s_uaPauseShown = FALSE;
			if (TheInGameUI)
				TheInGameUI->message(UnicodeString(UA_T(L"\u0413\u0440\u0430 \u0442\u0440\u0438\u0432\u0430\u0454!", L"The game goes on!")));
			return FALSE;
		}
		Int left = (Int)((s_uaResumeAt - now + 999) / 1000);
		if (left != s_uaLastShownSecond && TheInGameUI)
		{
			s_uaLastShownSecond = left;
			TheInGameUI->message(UnicodeString(UA_T(L"\u0413\u0440\u0430 \u043f\u0440\u043e\u0434\u043e\u0432\u0436\u0438\u0442\u044c\u0441\u044f \u0447\u0435\u0440\u0435\u0437 %d...", L"The game resumes in %d...")), left);
		}
		return TRUE;
	}
	if (!s_uaPauseShown)
	{
		if (TheGameLogic)
			TheGameLogic->setGamePaused(TRUE, FALSE, FALSE);
		s_uaPauseShown = TRUE;
		if (TheInGameUI)
			TheInGameUI->message(UnicodeString(UA_T(L"\u041f\u0410\u0423\u0417\u0410. F9 \u2014 \u043f\u0440\u043e\u0434\u043e\u0432\u0436\u0438\u0442\u0438 \u0433\u0440\u0443.", L"PAUSE. F9 \u2014 resume the game.")));
	}
	return TRUE;
}


//-------------------------------------------------------------------------------------------------
// UA build: the same pause in games without network (skirmish with bots): 3 s countdown each way
//-------------------------------------------------------------------------------------------------
enum { UA_LOCAL_NONE, UA_LOCAL_TO_PAUSE, UA_LOCAL_PAUSED, UA_LOCAL_TO_PLAY };
static Int s_uaLocalState = UA_LOCAL_NONE;
static UnsignedInt s_uaLocalAt = 0;

void UAPause_localToggle()
{
	if (TheGameLogic == nullptr || !TheGameLogic->isInGame())
		return;
	const UnsignedInt now = uaNowMs();
	switch (s_uaLocalState)
	{
		case UA_LOCAL_NONE:
			if (TheGameLogic->isGamePaused())
			{
				// paused some other way (old binding): just go on
				TheGameLogic->setGamePaused(FALSE);
				return;
			}
			s_uaLocalState = UA_LOCAL_TO_PAUSE; s_uaLocalAt = now + 3000;
			break;
		case UA_LOCAL_TO_PAUSE:
			s_uaLocalState = UA_LOCAL_NONE;   // pressed again during the countdown: cancel
			break;
		case UA_LOCAL_PAUSED:
			s_uaLocalState = UA_LOCAL_TO_PLAY; s_uaLocalAt = now + UA_RESUME_DELAY_MS;
			break;
		default:
			break;
	}
}

void UAPause_localUpdate()
{
	if (s_uaLocalState == UA_LOCAL_NONE)
		return;
	if (TheGameLogic == nullptr || !TheGameLogic->isInGame())
	{
		s_uaLocalState = UA_LOCAL_NONE;
		return;
	}
	const UnsignedInt now = uaNowMs();
	if (s_uaLocalState == UA_LOCAL_TO_PAUSE && (Int)(now - s_uaLocalAt) >= 0)
	{
		TheGameLogic->setGamePaused(TRUE, FALSE, FALSE);
		s_uaLocalState = UA_LOCAL_PAUSED;
	}
	else if (s_uaLocalState == UA_LOCAL_TO_PLAY && (Int)(now - s_uaLocalAt) >= 0)
	{
		TheGameLogic->setGamePaused(FALSE);
		s_uaLocalState = UA_LOCAL_NONE;
	}
	else if (s_uaLocalState == UA_LOCAL_PAUSED && !TheGameLogic->isGamePaused())
	{
		s_uaLocalState = UA_LOCAL_NONE;   // the menu took the pause off
	}
}

Bool UAPause_banner(UnicodeString &title, UnicodeString &sub)
{
	const UnsignedInt now = uaNowMs();
	title.clear(); sub.clear();
	// games without network
	if (s_uaLocalState != UA_LOCAL_NONE)
	{
		Int left = (Int)(((Int)(s_uaLocalAt - now) + 999) / 1000);
		if (left < 1) left = 1;
		if (s_uaLocalState == UA_LOCAL_TO_PAUSE)
		{
			title.format(UA_T(L"\u041f\u0410\u0423\u0417\u0410 \u0427\u0415\u0420\u0415\u0417 %d", L"PAUSE IN %d"), left);
			sub = UnicodeString(UA_T(L"F9 \u2014 \u0441\u043a\u0430\u0441\u0443\u0432\u0430\u0442\u0438", L"F9 \u2014 cancel"));
		}
		else if (s_uaLocalState == UA_LOCAL_PAUSED)
		{
			title = UnicodeString(UA_T(L"\u041f\u0410\u0423\u0417\u0410", L"PAUSE"));
			sub = UnicodeString(UA_T(L"F9 \u2014 \u043f\u0440\u043e\u0434\u043e\u0432\u0436\u0438\u0442\u0438 \u0433\u0440\u0443", L"F9 \u2014 resume the game"));
		}
		else
		{
			title.format(UA_T(L"\u0413\u0420\u0410 \u0422\u0420\u0418\u0412\u0410\u0404 \u0427\u0415\u0420\u0415\u0417 %d", L"GAME RESUMES IN %d"), left);
		}
		return TRUE;
	}
	// network games
	if (s_uaPauseFrame == 0 || TheGameLogic == nullptr)
		return FALSE;
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame < s_uaPauseFrame)
	{
		Int left = (Int)((s_uaPauseFrame - frame + LOGICFRAMES_PER_SECOND - 1) / LOGICFRAMES_PER_SECOND);
		title.format(UA_T(L"\u041f\u0410\u0423\u0417\u0410 \u0427\u0415\u0420\u0415\u0417 %d", L"PAUSE IN %d"), left);
	}
	else if (s_uaResumeAt != 0)
	{
		Int left = (Int)(((Int)(s_uaResumeAt - now) + 999) / 1000);
		if (left < 1) left = 1;
		title.format(UA_T(L"\u0413\u0420\u0410 \u0422\u0420\u0418\u0412\u0410\u0404 \u0427\u0415\u0420\u0415\u0417 %d", L"GAME RESUMES IN %d"), left);
	}
	else
	{
		title = UnicodeString(UA_T(L"\u041f\u0410\u0423\u0417\u0410", L"PAUSE"));
		UnsignedInt held = now - s_uaPausedAtMs;
		if (!s_uaPausedByMe && held < UA_PAUSER_ONLY_MS)
			sub.format(UA_T(L"\u041f\u043e\u0441\u0442\u0430\u0432\u0438\u0432 %ls \u00b7 \u0437\u043d\u044f\u0442\u0438 \u043c\u043e\u0436\u0435 \u0442\u0456\u043b\u044c\u043a\u0438 \u0432\u0456\u043d, \u0449\u0435 %d \u0441.", L"Paused by %ls \u00b7 only they can resume, for %d more s."), s_uaPauser.str(), (Int)((UA_PAUSER_ONLY_MS - held + 999) / 1000));
		else
			sub = UnicodeString(UA_T(L"F9 \u2014 \u043f\u0440\u043e\u0434\u043e\u0432\u0436\u0438\u0442\u0438 \u0433\u0440\u0443", L"F9 \u2014 resume the game"));
	}
	if (!s_uaPauser.isEmpty() && sub.isEmpty())
		sub.format(UA_T(L"\u041f\u043e\u0441\u0442\u0430\u0432\u0438\u0432 %ls", L"Paused by %ls"), s_uaPauser.str());
	return TRUE;
}


//-------------------------------------------------------------------------------------------------
// UA build: team drawing on the minimap (see UAPause.h)
//-------------------------------------------------------------------------------------------------
static const wchar_t *UA_DRAW_CMD = L"\x7fUADRAW ";
static const UnsignedInt UA_DRAW_LIFE_MS = 7000;
static const UnsignedInt UA_DRAW_FADE_MS = 2000;
static const Real UA_DRAW_STEP = 40.0f;          // world units between recorded points
static const Int UA_DRAW_SEND_POINTS = 16;       // points per network line (keeps the chat packet small)
enum { UA_DRAW_KEEP = 128 };                     // pieces: a long line is a chain of them
static UADrawStroke s_uaStrokes[UA_DRAW_KEEP + 1];
static Int s_uaStrokeCount = 0;
static UADrawStroke s_uaLocal;                   // the stroke being drawn by the local player
static Bool s_uaDrawing = FALSE;

static const UnsignedInt UA_PING_LIFE_MS = 2500;
static const UnsignedInt UA_PING_FADE_MS = 600;
static const UnsignedInt UA_PING_RING_MS = 800;  // one ring grows for this long
static const UnsignedInt UA_PING_MIN_GAP_MS = 300;

UnsignedInt UADraw_playerColor(const Player *player)
{
	if (player == nullptr)
		return 0xffffffff;
#if RTS_ZEROHOUR
	// personal colours, one per game slot: far apart from each other and from the sides' blue and red
	static const UnsignedInt palette[8] = {
		0xFF66FFBF, 0xFFF3F00B, 0xFFFF7A1A, 0xFFE05CFF, 0xFFFF9AD0, 0xFF7BE03C, 0xFFFFFFFF, 0xFFC08A4A };
	if (ThePlayerList && TheScriptEngine)
	{
		for (Int n = 0; n < 8; ++n)
		{
			AsciiString nm; nm.format("player%d", n);
			if (ThePlayerList->findPlayerWithNameKey(NAMEKEY(nm)) != player)
				continue;
			AsciiString fw; fw.format("RzP%dW", n);
			AsciiString fe; fe.format("RzP%dE", n);
			if (TheScriptEngine->uaGetFlag(fw) || TheScriptEngine->uaGetFlag(fe))
				return palette[n];
			break;
		}
	}
#endif
	return (UnsignedInt)player->getPlayerColor();
}

static UnsignedInt uaLocalColor()
{
	return UADraw_playerColor(ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr);
}

void UADraw_begin(const Coord3D &world)
{
	s_uaDrawing = TRUE;
	s_uaLocal.n = 1;
	s_uaLocal.x[0] = world.x; s_uaLocal.y[0] = world.y;
	s_uaLocal.color = uaLocalColor();
	s_uaLocal.startMs = uaNowMs();
}

void UADraw_add(const Coord3D &world)
{
	if (!s_uaDrawing)
		return;
	Real dx = world.x - s_uaLocal.x[s_uaLocal.n - 1], dy = world.y - s_uaLocal.y[s_uaLocal.n - 1];
	if (dx * dx + dy * dy < UA_DRAW_STEP * UA_DRAW_STEP)
		return;
	s_uaLocal.x[s_uaLocal.n] = world.x; s_uaLocal.y[s_uaLocal.n] = world.y;
	s_uaLocal.n++;
	s_uaLocal.startMs = uaNowMs();
	// a full piece goes out at once and the line goes on from its last point, for as long as the button is held
	if (s_uaLocal.n >= UA_DRAW_SEND_POINTS)
	{
		UADraw_end();
		UADraw_begin(world);
	}
}

Bool UADraw_isDrawing()
{
	return s_uaDrawing;
}

static void uaAddStroke(const UADrawStroke &st)
{
	if (UADraw_isPing(st) && TheAudio)
	{
		static AudioEventRTS pingSound("UA_MapPing");
		TheAudio->addAudioEvent(&pingSound);
	}
	if (s_uaStrokeCount >= UA_DRAW_KEEP)
	{
		for (Int i = 1; i < s_uaStrokeCount; ++i)
			s_uaStrokes[i - 1] = s_uaStrokes[i];
		s_uaStrokeCount--;
	}
	s_uaStrokes[s_uaStrokeCount++] = st;
}

void UADraw_end()
{
	if (!s_uaDrawing)
		return;
	s_uaDrawing = FALSE;
	if (s_uaLocal.n < 2)
		return;
	// spread the points to send evenly over the stroke
	Int n = s_uaLocal.n < UA_DRAW_SEND_POINTS ? s_uaLocal.n : UA_DRAW_SEND_POINTS;
	UnicodeString text(UA_DRAW_CMD);
	for (Int i = 0; i < n; ++i)
	{
		Int k = (n == 1) ? 0 : (i * (s_uaLocal.n - 1)) / (n - 1);
		UnicodeString pt;
		pt.format(L"%d,%d;", (Int)(s_uaLocal.x[k] / 10.0f), (Int)(s_uaLocal.y[k] / 10.0f));
		text.concat(pt);
	}
	if (TheNetwork)
		TheNetwork->sendChat(text, 0xff);     // processed locally too: the sender sees the stroke like everyone else
	else
	{
		UADrawStroke st = s_uaLocal;
		st.startMs = uaNowMs();
		uaAddStroke(st);
	}
}

void UAPing_place(const Coord3D &world)
{
	Player *p = ThePlayerList ? ThePlayerList->getLocalPlayer() : nullptr;
	if (p == nullptr || !p->isPlayerActive() || TheGameLogic == nullptr || !TheGameLogic->isInGame() ||
			TheGameLogic->isInShellGame() || TheGameLogic->isInReplayGame())
		return;
	static UnsignedInt s_last = 0;
	const UnsignedInt now = uaNowMs();
	if (now - s_last < UA_PING_MIN_GAP_MS)
		return;
	s_last = now;
	if (TheNetwork)
	{
		UnicodeString text;
		text.format(L"%ls%d,%d;", UA_DRAW_CMD, (Int)(world.x / 10.0f), (Int)(world.y / 10.0f));
		TheNetwork->sendChat(text, 0xff);   // processed locally too
		return;
	}
	UADrawStroke st;
	st.n = 1;
	st.x[0] = world.x; st.y[0] = world.y;
	st.color = uaLocalColor();
	st.startMs = now;
	uaAddStroke(st);
}

void UAPing_ring(const UADrawStroke &st, Int ring, Real *radius, Real *alpha)
{
	const UnsignedInt age = uaNowMs() - st.startMs + (UnsignedInt)ring * (UA_PING_RING_MS / 2);
	const Real t = (Real)(age % UA_PING_RING_MS) / (Real)UA_PING_RING_MS;
	*radius = 0.15f + 0.85f * t;
	*alpha = (1.0f - t * t) * UADraw_alpha(st);
}

static Bool UADraw_handleChat(const wchar_t *t, const UnicodeString &playerName)
{
	size_t len = wcslen(UA_DRAW_CMD);
	if (wcsncmp(t, UA_DRAW_CMD, len) != 0)
		return FALSE;
	if (ThePlayerList == nullptr)
		return TRUE;
	// only the sender's allies (and the sender) see it
	Player *local = ThePlayerList->getLocalPlayer();
	Player *from = nullptr;
	for (Int i = 0; i < ThePlayerList->getPlayerCount(); ++i)
	{
		Player *p = ThePlayerList->getNthPlayer(i);
		if (p && p->getPlayerDisplayName() == playerName)
		{
			from = p;
			break;
		}
	}
	if (from == nullptr || local == nullptr)
		return TRUE;
	if (from != local && (from->getDefaultTeam() == nullptr || local->getRelationship(from->getDefaultTeam()) != ALLIES))
		return TRUE;
	UADrawStroke st;
	st.n = 0;
	st.color = UADraw_playerColor(from);
	st.startMs = uaNowMs();
	const wchar_t *c = t + len;
	while (*c && st.n < UA_DRAW_MAX_POINTS)
	{
		wchar_t *e = nullptr;
		long x = wcstol(c, &e, 10);
		if (e == c || *e != L',')
			break;
		c = e + 1;
		long y = wcstol(c, &e, 10);
		if (e == c)
			break;
		st.x[st.n] = (Real)x * 10.0f + 5.0f; st.y[st.n] = (Real)y * 10.0f + 5.0f;
		st.n++;
		c = (*e == L';') ? e + 1 : e;
	}
	if (st.n >= 1)
		uaAddStroke(st);
	return TRUE;
}

Int UADraw_strokes(const UADrawStroke **out)
{
	// the button was let go somewhere the minimap could not see it
	if (s_uaDrawing && TheMouse && TheMouse->getMouseStatus()->leftState == MBS_Up)
		UADraw_end();
	UnsignedInt now = uaNowMs();
	Int k = 0;
	for (Int i = 0; i < s_uaStrokeCount; ++i)
		if (now - s_uaStrokes[i].startMs < (UADraw_isPing(s_uaStrokes[i]) ? UA_PING_LIFE_MS : UA_DRAW_LIFE_MS))
			s_uaStrokes[k++] = s_uaStrokes[i];
	s_uaStrokeCount = k;
	Int n = s_uaStrokeCount;
	if (s_uaDrawing && s_uaLocal.n >= 2)
	{
		s_uaStrokes[n] = s_uaLocal;            // the spare last slot shows the stroke in progress
		s_uaStrokes[n].startMs = now;
		n++;
	}
	*out = s_uaStrokes;
	return n;
}

Real UADraw_alpha(const UADrawStroke &st)
{
	UnsignedInt age = uaNowMs() - st.startMs;
	const UnsignedInt life = UADraw_isPing(st) ? UA_PING_LIFE_MS : UA_DRAW_LIFE_MS;
	const UnsignedInt fade = UADraw_isPing(st) ? UA_PING_FADE_MS : UA_DRAW_FADE_MS;
	if (age + fade < life)
		return 1.0f;
	if (age >= life)
		return 0.0f;
	return (Real)(life - age) / (Real)fade;
}
