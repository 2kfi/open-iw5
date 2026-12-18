#include <std_include.hpp>
#include "steam/steam.hpp"

#include <ws2tcpip.h>

namespace
{
	constexpr int DEFAULT_HEARTBEAT_INTERVAL = 30;
}

namespace steam
{
	bool master_server_updater::split_address(const std::string& address, unsigned int& ip,
	                                          unsigned short& port)
	{
		const auto separator = address.rfind(':');
		if (separator == std::string::npos || separator == 0 || separator + 1 == address.size())
		{
			return false;
		}

		const auto host = address.substr(0, separator);
		const auto number = std::strtoul(address.substr(separator + 1).c_str(), nullptr, 10);
		if (number < 1 || number > 65535) return false;

		addrinfo hints{};
		hints.ai_family = AF_INET;
		hints.ai_socktype = SOCK_DGRAM;

		addrinfo* result = nullptr;
		if (getaddrinfo(host.c_str(), nullptr, &hints, &result) != 0 || !result)
		{
			return false;
		}

		ip = ntohl(reinterpret_cast<sockaddr_in*>(result->ai_addr)->sin_addr.s_addr);
		port = static_cast<unsigned short>(number);

		freeaddrinfo(result);
		return true;
	}

	void master_server_updater::SetActive(const bool bActive)
	{
		if (bActive && !this->active_)
		{
			this->ForceHeartbeat();
		}

		this->active_ = bActive;
		if (!bActive)
		{
			this->pending_packet_.clear();
			this->pending_master_address_.clear();
			this->pending_heartbeat_ = false;
			this->pending_registration_response_ = false;
		}
	}

	void master_server_updater::SetHeartbeatInterval(const int iHeartbeatInterval)
	{
		this->heartbeat_interval_ = iHeartbeatInterval > 0 ? iHeartbeatInterval : DEFAULT_HEARTBEAT_INTERVAL;
	}

	bool master_server_updater::HandleIncomingPacket(const void* pData, const int cbData,
	                                                const unsigned int srcIP, const unsigned short srcPort)
	{
		master_server_protocol::packet packet{};
		if (!master_server_protocol::parse(static_cast<const char*>(pData), cbData, packet))
		{
			return false;
		}

		if (packet.type != master_server_protocol::packet_type::getinfo) return false;

		for (auto& current : this->masters_)
		{
			if (current.ip != srcIP || current.port != srcPort) continue;

			current.challenge = packet.challenge;

			this->pending_packet_ = master_server_protocol::info_response_packet(this->data_, this->key_values_,
			                                                                packet.challenge);
			this->pending_ip_ = srcIP;
			this->pending_port_ = srcPort;
			this->pending_master_address_ = current.address;
			this->pending_heartbeat_ = false;
			this->pending_registration_response_ = true;
			return true;
		}

		return false;
	}

	int master_server_updater::GetNextOutgoingPacket(void* pOut, const int cbMaxOut, unsigned int* pNetAdr,
	                                                unsigned short* pPort)
	{
		if (!this->active_ || this->masters_.empty()) return 0;

		// Prefer a challenge response already queued by HandleIncomingPacket().
		// Otherwise, queue a heartbeat only when a master's interval has elapsed.
		if (this->pending_packet_.empty())
		{
			const auto now = std::chrono::steady_clock::now();
			const auto interval = std::chrono::seconds(this->heartbeat_interval_);

			for (auto& current : this->masters_)
			{
				const auto never_sent = current.last_heartbeat.time_since_epoch().count() == 0;
				if (!never_sent && now - current.last_heartbeat < interval) continue;

				this->pending_packet_ = master_server_protocol::heartbeat_packet();
				this->pending_ip_ = current.ip;
				this->pending_port_ = current.port;
				this->pending_master_address_ = current.address;
				this->pending_heartbeat_ = true;
				this->pending_registration_response_ = false;
				break;
			}
		}

		if (this->pending_packet_.empty()) return 0;

		const auto size = static_cast<int>(this->pending_packet_.size());
		if (size > cbMaxOut) return 0;

		std::memcpy(pOut, this->pending_packet_.data(), size);
		if (pNetAdr) *pNetAdr = this->pending_ip_;
		if (pPort) *pPort = this->pending_port_;

		// A heartbeat starts the retry timer. A challenge response completes the
		// registration handshake; the next heartbeat is then sent after the interval.
		const auto sent_at = std::chrono::steady_clock::now();
		for (auto& current : this->masters_)
		{
			if (current.address != this->pending_master_address_) continue;

			current.last_heartbeat = sent_at;
			if (this->pending_heartbeat_)
			{
				current.registered = false;
				current.challenge.clear();
			}
			else if (this->pending_registration_response_)
			{
				current.registered = true;
			}
			break;
		}

		this->pending_packet_.clear();
		this->pending_master_address_.clear();
		this->pending_heartbeat_ = false;
		this->pending_registration_response_ = false;
		return size;
	}
	void master_server_updater::SetBasicServerData(const unsigned short nProtocolVersion,
	                                               const bool bDedicatedServer, const char* pRegionName,
	                                               const char* pProductName,
	                                               const unsigned short nMaxReportedClients,
	                                               const bool bPasswordProtected, const char* pGameDescription)
	{
		this->data_.protocol_version = nProtocolVersion;
		this->data_.dedicated = bDedicatedServer;
		this->data_.region = pRegionName ? pRegionName : "";
		this->data_.product = pProductName ? pProductName : "";
		this->data_.max_clients = nMaxReportedClients;
		this->data_.password_protected = bPasswordProtected;
		this->data_.description = pGameDescription ? pGameDescription : "";
	}

	void master_server_updater::ClearAllKeyValues()
	{
		this->key_values_.clear();
	}

	void master_server_updater::SetKeyValue(const char* pKey, const char* pValue)
	{
		if (!pKey || !pValue) return;

		const std::string key = pKey;
		const std::string value = pValue;

		for (auto& current : this->key_values_)
		{
			if (current.first == key)
			{
				current.second = value;
				return;
			}
		}

		this->key_values_.emplace_back(key, value);
	}

	void master_server_updater::NotifyShutdown()
	{
		this->active_ = false;
	}

	bool master_server_updater::WasRestartRequested()
	{
		return this->restart_requested_;
	}

	void master_server_updater::ForceHeartbeat()
	{
		this->pending_packet_.clear();
		this->pending_master_address_.clear();
		this->pending_heartbeat_ = false;
		this->pending_registration_response_ = false;

		for (auto& current : this->masters_)
		{
			current.registered = false;
			current.challenge.clear();
			current.last_heartbeat = {};
		}
	}

	bool master_server_updater::AddMasterServer(const char* pServerAddress)
	{
		if (!pServerAddress) return false;

		const std::string address = pServerAddress;
		for (const auto& current : this->masters_)
		{
			if (current.address == address) return true;
		}

		master entry{};
		entry.address = address;
		if (!split_address(address, entry.ip, entry.port)) return false;

		this->masters_.push_back(entry);
		return true;
	}

	bool master_server_updater::RemoveMasterServer(const char* pServerAddress)
	{
		if (!pServerAddress) return false;

		const std::string address = pServerAddress;
		for (auto it = this->masters_.begin(); it != this->masters_.end(); ++it)
		{
			if (it->address != address) continue;

			if (this->pending_master_address_ == address)
			{
				this->pending_packet_.clear();
				this->pending_master_address_.clear();
				this->pending_heartbeat_ = false;
				this->pending_registration_response_ = false;
			}

			this->masters_.erase(it);
			return true;
		}

		return false;
	}

	int master_server_updater::GetNumMasterServers()
	{
		return static_cast<int>(this->masters_.size());
	}

	int master_server_updater::GetMasterServerAddress(const int iServer, char* pOut, const int outBufferSize)
	{
		if (iServer < 0 || iServer >= static_cast<int>(this->masters_.size()) || !pOut) return 0;

		const auto& address = this->masters_[iServer].address;
		const auto size = static_cast<int>(address.size()) + 1;
		if (size > outBufferSize) return 0;

		std::memcpy(pOut, address.c_str(), size);
		return size;
	}
}
