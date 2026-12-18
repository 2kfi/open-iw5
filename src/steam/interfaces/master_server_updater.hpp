#pragma once

#include <chrono>
#include <string>
#include <utility>
#include <vector>

#include "master_server_protocol.hpp"

namespace steam
{
	// Steam's ISteamMasterServerUpdater surface, implemented with the DP master protocol that
	// the master server speaks.
	//
	// The interface is what the engine uses to register a game server: it asks for the outgoing
	// packet, sends it to the address the interface reports, and feeds the replies back in.
	class master_server_updater
	{
	public:
		~master_server_updater() = default;
		virtual void SetActive(bool bActive);
		virtual void SetHeartbeatInterval(int iHeartbeatInterval);
		virtual bool HandleIncomingPacket(const void* pData, int cbData, unsigned int srcIP,
		                                 unsigned short srcPort);
		virtual int GetNextOutgoingPacket(void* pOut, int cbMaxOut, unsigned int* pNetAdr,
		                                 unsigned short* pPort);
		virtual void SetBasicServerData(unsigned short nProtocolVersion, bool bDedicatedServer,
		                               const char* pRegionName, const char* pProductName,
		                               unsigned short nMaxReportedClients, bool bPasswordProtected,
		                               const char* pGameDescription);
		virtual void ClearAllKeyValues();
		virtual void SetKeyValue(const char* pKey, const char* pValue);
		virtual void NotifyShutdown();
		virtual bool WasRestartRequested();
		virtual void ForceHeartbeat();
		virtual bool AddMasterServer(const char* pServerAddress);
		virtual bool RemoveMasterServer(const char* pServerAddress);
		virtual int GetNumMasterServers();
		virtual int GetMasterServerAddress(int iServer, char* pOut, int outBufferSize);

	private:
		struct master
		{
			std::string address{};   // "host:port"
			unsigned int ip{};
			unsigned short port{};
			std::string challenge{};
			std::chrono::steady_clock::time_point last_heartbeat{};
			bool registered{false};
		};

		std::vector<master> masters_{};
		master_server_protocol::server_data data_{};
		std::vector<std::pair<std::string, std::string>> key_values_{};
		std::string pending_packet_{};
		std::string pending_master_address_{};
		unsigned int pending_ip_{};
		unsigned short pending_port_{};
		int heartbeat_interval_{30};
		bool pending_heartbeat_{false};
		bool pending_registration_response_{false};
		bool active_{false};
		bool restart_requested_{false};

		static bool split_address(const std::string& address, unsigned int& ip, unsigned short& port);
	};
}
