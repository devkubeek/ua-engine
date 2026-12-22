// UA build: client of the relay server (see UARelay.h). The server side is online/ on the main branch.
//
// Frames are binary WebSocket messages, each a chain of records (all numbers big-endian):
//   u16 length | u32 peer address | u16 destination port | u16 source port | payload
// "peer" is the receiver on the way up and the sender on the way down; 255.255.255.255 reaches the whole room.
#ifndef UARELAY_STANDALONE_TEST
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#endif

#include "GameNetwork/UARelay.h"

#if defined(SAGE_USE_NGMP) && !defined(__EMSCRIPTEN__)

#include <curl/curl.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace
{
	struct Packet
	{
		UnsignedInt ip;
		UnsignedShort port;
		std::vector<unsigned char> data;
	};

	enum { RECORD_HEAD = 10, INBOX_MAX = 1024, OUTBOX_MAX_BYTES = 256 * 1024, FRAME_MAX = 48 * 1024 };

	struct Relay
	{
		std::string url;
		UnsignedInt ip = 0;
		std::mutex mutex;
		std::map<UnsignedShort, std::deque<Packet>> inbox;   // one per bound port
		std::vector<unsigned char> outbox;                   // whole records, ready to send
		std::atomic<int> state{UARELAY_CONNECTING};
		bool started = false;
	};

	void put16(std::vector<unsigned char> &v, unsigned x) { v.push_back((unsigned char)(x >> 8)); v.push_back((unsigned char)x); }
	void put32(std::vector<unsigned char> &v, unsigned x) { put16(v, x >> 16); put16(v, x & 0xFFFF); }
	unsigned get16(const unsigned char *p) { return ((unsigned)p[0] << 8) | p[1]; }
	unsigned get32(const unsigned char *p) { return (get16(p) << 16) | get16(p + 2); }

	// never destroyed: the worker thread may still use it while the process exits
	Relay &relay()
	{
		static Relay *s_relay = [] {
			Relay *r = new Relay;
			const char *u = getenv("GENERALSUA_RELAY");
			if (u && (strncmp(u, "wss://", 6) == 0 || strncmp(u, "ws://", 5) == 0))
			{
				r->url = u;
				std::random_device rd;
				// 100.64.0.0/10 without the .0 and .255 ends
				r->ip = 0x64400000u | ((rd() & 0x3FFFu) << 8) | (1u + rd() % 254u);
			}
			return r;
		}();
		return *s_relay;
	}

	void deliver(Relay &r, const std::vector<unsigned char> &frame)
	{
		std::lock_guard<std::mutex> lock(r.mutex);
		size_t at = 0;
		while (at + RECORD_HEAD <= frame.size())
		{
			const unsigned char *p = &frame[at];
			const size_t len = get16(p);
			if (at + RECORD_HEAD + len > frame.size())
				break;
			auto box = r.inbox.find((UnsignedShort)get16(p + 6));
			if (box != r.inbox.end() && len > 0)
			{
				if (box->second.size() >= INBOX_MAX)
					box->second.pop_front();
				Packet k;
				k.ip = get32(p + 2);
				k.port = (UnsignedShort)get16(p + 8);
				k.data.assign(p + RECORD_HEAD, p + RECORD_HEAD + len);
				box->second.push_back(std::move(k));
			}
			at += RECORD_HEAD + len;
		}
	}

	bool sendAll(CURL *curl, const void *data, size_t size, unsigned flags)
	{
		const char *p = (const char *)data;
		size_t off = 0;
		const auto start = std::chrono::steady_clock::now();
		for (;;)
		{
			size_t sent = 0;
			const CURLcode res = curl_ws_send(curl, p + off, size - off, &sent, 0, flags);
			off += sent;
			if (res == CURLE_OK && off >= size)
				return true;
			if (res != CURLE_OK && res != CURLE_AGAIN)
				return false;
			if (std::chrono::steady_clock::now() - start > std::chrono::seconds(10))
				return false;
			std::this_thread::sleep_for(std::chrono::milliseconds(1));
		}
	}

	void session(Relay &r)
	{
		CURL *curl = curl_easy_init();
		if (!curl)
			return;
		char query[64];
		snprintf(query, sizeof(query), "?ip=%u.%u.%u.%u", r.ip >> 24, (r.ip >> 16) & 255, (r.ip >> 8) & 255, r.ip & 255);
		const std::string full = r.url + query;
		curl_easy_setopt(curl, CURLOPT_URL, full.c_str());
		curl_easy_setopt(curl, CURLOPT_CONNECT_ONLY, 2L);     // WebSocket mode
		curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 8L);
		curl_easy_setopt(curl, CURLOPT_TIMEOUT, 12L);
		curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
		curl_easy_setopt(curl, CURLOPT_TCP_NODELAY, 1L);
		curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
		curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
		curl_easy_setopt(curl, CURLOPT_USERAGENT, "GeneralsUA");
		const CURLcode res = curl_easy_perform(curl);
		if (res != CURLE_OK)
		{
			long http = 0;
			curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http);
			fprintf(stderr, "[UA_RELAY] no connection: %s (HTTP %ld)\n", curl_easy_strerror(res), http);
			fflush(stderr);
			curl_easy_cleanup(curl);
			return;
		}
		curl_easy_setopt(curl, CURLOPT_TIMEOUT, 0L);
		curl_socket_t sock = CURL_SOCKET_BAD;
		curl_easy_getinfo(curl, CURLINFO_ACTIVESOCKET, &sock);
		fprintf(stderr, "[UA_RELAY] connected as %s\n", query + 4);
		fflush(stderr);
		{
			std::lock_guard<std::mutex> lock(r.mutex);
			r.outbox.clear();
		}
		r.state = UARELAY_ONLINE;

		typedef std::chrono::steady_clock Clock;
		Clock::time_point lastSend = Clock::now(), lastPing = lastSend, lastHeard = lastSend, lastUsed = lastSend;
		std::vector<unsigned char> frame, out;
		std::vector<char> buf(64 * 1024);
		const char *why = "closed by the server";
		for (;;)
		{
			const Clock::time_point now = Clock::now();

			// packets of the last few milliseconds leave as one message
			if (now - lastSend >= std::chrono::milliseconds(8))
			{
				bool inUse;
				{
					std::lock_guard<std::mutex> lock(r.mutex);
					out.swap(r.outbox);
					inUse = !r.inbox.empty();
				}
				if (inUse)
					lastUsed = now;
				else if (now - lastUsed > std::chrono::seconds(20))
				{
					curl_easy_cleanup(curl);        // nobody plays online any more
					r.state = UARELAY_CONNECTING;
					fprintf(stderr, "[UA_RELAY] idle, disconnected\n");
					return;
				}
				size_t at = 0;
				bool ok = true;
				while (ok && at < out.size())
				{
					size_t end = at;
					while (end < out.size())
					{
						const size_t rec = RECORD_HEAD + get16(&out[end]);
						if (end > at && end + rec - at > FRAME_MAX)
							break;
						end += rec;
					}
					ok = sendAll(curl, &out[at], end - at, CURLWS_BINARY);
					at = end;
				}
				if (!out.empty())
					lastSend = now;
				out.clear();
				if (!ok) { why = "send failed"; break; }
			}
			if (now - lastPing >= std::chrono::seconds(15))
			{
				lastPing = now;
				if (!sendAll(curl, "ping", 4, CURLWS_TEXT)) { why = "ping failed"; break; }
			}
			if (now - lastHeard > std::chrono::seconds(45)) { why = "no answer"; break; }

			bool any = false, dead = false;
			for (;;)
			{
				size_t got = 0;
				const struct curl_ws_frame *meta = nullptr;
				const CURLcode rc = curl_ws_recv(curl, buf.data(), buf.size(), &got, &meta);
				if (rc == CURLE_AGAIN)
					break;
				if (rc != CURLE_OK || meta == nullptr || (meta->flags & CURLWS_CLOSE)) { dead = true; break; }
				any = true;
				lastHeard = Clock::now();
				if (!(meta->flags & CURLWS_BINARY))
					continue;
				frame.insert(frame.end(), buf.data(), buf.data() + got);
				if (meta->bytesleft == 0 && !(meta->flags & CURLWS_CONT))
				{
					deliver(r, frame);
					frame.clear();
				}
				else if (frame.size() > 1024 * 1024) { dead = true; break; }
			}
			if (dead)
				break;
			if (!any && sock != CURL_SOCKET_BAD)
			{
				fd_set rd;
				FD_ZERO(&rd);
				FD_SET(sock, &rd);
				struct timeval tv = { 0, 3000 };
				select((int)sock + 1, &rd, nullptr, nullptr, &tv);
			}
		}
		fprintf(stderr, "[UA_RELAY] connection lost: %s\n", why);
		fflush(stderr);
		r.state = UARELAY_CONNECTING;
		curl_easy_cleanup(curl);
	}

	void worker()
	{
		Relay &r = relay();
		for (;;)
		{
			bool wanted;
			{
				std::lock_guard<std::mutex> lock(r.mutex);
				wanted = !r.inbox.empty();
			}
			if (wanted)
				session(r);
			std::this_thread::sleep_for(std::chrono::milliseconds(wanted ? 1500 : 200));
		}
	}
}

Bool UARelay_enabled() { return relay().ip != 0; }
UnsignedInt UARelay_virtualIP() { return relay().ip; }
UARelayState UARelay_state() { return UARelay_enabled() ? (UARelayState)relay().state.load() : UARELAY_OFF; }

void UARelay_bind(UnsignedShort port)
{
	Relay &r = relay();
	std::lock_guard<std::mutex> lock(r.mutex);
	r.inbox[port].clear();
	if (!r.started)
	{
		r.started = true;
		curl_global_init(CURL_GLOBAL_DEFAULT);
		std::thread(worker).detach();
	}
}

void UARelay_close(UnsignedShort port)
{
	Relay &r = relay();
	std::lock_guard<std::mutex> lock(r.mutex);
	r.inbox.erase(port);
}

Int UARelay_write(const unsigned char *msg, UnsignedInt len, UnsignedInt ip, UnsignedShort port, UnsignedShort localPort)
{
	Relay &r = relay();
	// like UDP: with no connection the packet is simply lost, the game sends it again when it matters
	if (r.state != UARELAY_ONLINE || len == 0 || len > 0xFFFF || ip == r.ip)
		return (Int)len;
	std::lock_guard<std::mutex> lock(r.mutex);
	if (r.outbox.size() + RECORD_HEAD + len > OUTBOX_MAX_BYTES)
		return (Int)len;
	put16(r.outbox, len);
	put32(r.outbox, ip);
	put16(r.outbox, port);
	put16(r.outbox, localPort);
	r.outbox.insert(r.outbox.end(), msg, msg + len);
	return (Int)len;
}

Int UARelay_read(unsigned char *msg, UnsignedInt capacity, UnsignedShort localPort, UnsignedInt *ip, UnsignedShort *port)
{
	Relay &r = relay();
	std::lock_guard<std::mutex> lock(r.mutex);
	auto box = r.inbox.find(localPort);
	if (box == r.inbox.end() || box->second.empty())
		return 0;
	const Packet k = std::move(box->second.front());
	box->second.pop_front();
	const size_t n = k.data.size() < capacity ? k.data.size() : capacity;
	memcpy(msg, k.data.data(), n);
	if (ip) *ip = k.ip;
	if (port) *port = k.port;
	return (Int)n;
}

#else

Bool UARelay_enabled() { return FALSE; }
UnsignedInt UARelay_virtualIP() { return 0; }
UARelayState UARelay_state() { return UARELAY_OFF; }
void UARelay_bind(UnsignedShort) {}
void UARelay_close(UnsignedShort) {}
Int UARelay_write(const unsigned char *, UnsignedInt, UnsignedInt, UnsignedShort, UnsignedShort) { return -1; }
Int UARelay_read(unsigned char *, UnsignedInt, UnsignedShort, UnsignedInt *, UnsignedShort *) { return 0; }

#endif
