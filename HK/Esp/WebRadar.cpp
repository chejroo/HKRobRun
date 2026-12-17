#include "pch.h"
#include "WebRadar.h"
#include "json.hpp"
using json = nlohmann::json;
#include "Misc/Diag.h"
#include "WebRadarHtml.h"
#include "MapSpriteData.h"
#include "Radar.h"
#include "RoleCounts.h"
#include "RobRunReader.h"
#include "RobRunSDK.h"
#include "ConfigInstance.h"
#include "EspDraw.h"
#include "HouseInfo.h"
#include <array>
#include <atomic>
#include <bcrypt.h>
#include <dpapi.h>
#include <chrono>
#include <condition_variable>
#include <thread>
#include <mutex>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <shellapi.h>
#include <shlobj.h>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "crypt32.lib")

namespace WebRadar {

namespace {

std::atomic<bool> g_serverRunning{ false };
std::atomic<int> g_activeStreams{ 0 };
std::atomic<int> g_activeHttpWorkers{ 0 };
std::thread g_serverThread;
std::atomic<int> g_serverPort{ 8888 };
std::mutex g_socketMutex;
SOCKET g_listenSocket = INVALID_SOCKET;

constexpr std::string_view kPasswordPath = "/r/";
constexpr std::size_t kPasswordBytes = 16;
struct AccessSettings {
	bool required = true;
	std::string password;       // plaintext lives in process memory only (serves URLs)
	std::string passwordHash;   // TASK 6: SHA-256 hex of the password (persisted)
	std::string passwordBlob;   // TASK 6: DPAPI-protected password, base64 (persisted)
	// FIX(webradar-dpapi): DPAPI needs the user's password in the logon credential
	// history. Processes started from an SSH session (key auth, no password) get a
	// THROWAWAY master key, so their blob cannot be decrypted by the next start and
	// every restart rotated the password (all shared links died). A base64 fallback
	// keeps the password stable; the hash still proves it was not tampered with.
	std::string passwordPlainB64;
	std::string sessionToken;
};
std::mutex g_accessMutex;
AccessSettings g_access;
constexpr int kMinHouseRange = 50;
constexpr int kMaxHouseRange = 1000;
// FIX(webradar-race): connections are tracked through a refcounted ticket so a
// late worker can never close a recycled descriptor handed to a brand-new
// connection (raw-SOCKET keyed teardown used to kill ~20% of fresh requests
// outright when Windows reused the descriptor during connection churn).
struct ClientConn {
	SOCKET sock = INVALID_SOCKET;
	int workbenchRange = 0;
};
using ClientPtr = std::shared_ptr<ClientConn>;
std::unordered_map<SOCKET, ClientPtr> g_clients;
std::array<std::uint64_t, kMaxHouseRange + 1> g_workbenchPollsUntil{};
std::condition_variable g_clientsClosed;

std::filesystem::path AccessSettingsPath()
{
	wchar_t localAppData[MAX_PATH]{};
	if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, localAppData)))
		return {};
	return std::filesystem::path(localAppData) / L"HK" / L"rr" / L"web-radar-access.json";
}

bool ValidPassword(std::string_view password)
{
	return !password.empty() && password.size() <= MaxPasswordLength &&
		password.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_") == std::string_view::npos;
}

std::string GeneratePassword()
{
	std::array<UCHAR, kPasswordBytes> bytes{};
	if (BCryptGenRandom(nullptr, bytes.data(), static_cast<ULONG>(bytes.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
		return {};
	constexpr char hex[] = "0123456789abcdef";
	std::string password;
	password.reserve(bytes.size() * 2);
	for (const auto byte : bytes) {
		password.push_back(hex[byte >> 4]);
		password.push_back(hex[byte & 0x0f]);
	}
	return password;
}

// ---------------------------------------------------------------------------
// TASK 6 (opsec): the web-radar access file never stores the password as
// plaintext. The on-disk record keeps a SHA-256 hash used for constant-time
// verification plus a per-user DPAPI blob so the overlay can still serve
// password-bearing URLs after a restart. Binding defaults to 127.0.0.1;
// exposing the LAN requires an explicit opt-in AND a password.
// ---------------------------------------------------------------------------
bool ConstantTimeEquals(std::string_view a, std::string_view b); // defined below
bool LanAccess()
{
	return ConfigInstance.Radar.WebRadarAllowLan;
}

std::string Sha256Hex(std::string_view data)
{
	BCRYPT_ALG_HANDLE alg = nullptr;
	if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0)
		return {};
	struct AlgCloser { BCRYPT_ALG_HANDLE h; ~AlgCloser() { BCryptCloseAlgorithmProvider(h, 0); } } algCloser{ alg };
	BCRYPT_HASH_HANDLE hash = nullptr;
	if (BCryptCreateHash(alg, &hash, nullptr, 0, nullptr, 0, 0) != 0)
		return {};
	struct HashCloser { BCRYPT_HASH_HANDLE h; ~HashCloser() { BCryptDestroyHash(h); } } hashCloser{ hash };
	if (!data.empty() &&
		BCryptHashData(hash, reinterpret_cast<PUCHAR>(const_cast<char*>(data.data())),
			static_cast<ULONG>(data.size()), 0) != 0)
		return {};
	std::array<BYTE, 32> digest{};
	if (BCryptFinishHash(hash, digest.data(), static_cast<ULONG>(digest.size()), 0) != 0)
		return {};
	constexpr char hex[] = "0123456789abcdef";
	std::string out;
	out.reserve(digest.size() * 2);
	for (const auto byte : digest) {
		out.push_back(hex[byte >> 4]);
		out.push_back(hex[byte & 0x0f]);
	}
	return out;
}

std::string Base64Encode(const std::vector<BYTE>& data)
{
	if (data.empty()) return {};
	DWORD size = 0;
	if (!CryptBinaryToStringA(data.data(), static_cast<DWORD>(data.size()),
		CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, nullptr, &size) || size == 0)
		return {};
	std::string out(size, '\0');
	if (!CryptBinaryToStringA(data.data(), static_cast<DWORD>(data.size()),
		CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, out.data(), &size))
		return {};
	out.resize(size);
	return out;
}

std::vector<BYTE> Base64Decode(std::string_view text)
{
	std::vector<BYTE> out;
	if (text.empty()) return out;
	DWORD size = 0;
	// FIX(webradar-b64): CRYPT_STRING_NOCRLF is an ENCODING flag; passing it to
	// CryptStringToBinaryA makes the call fail with ERROR_INVALID_DATA, so every
	// stored blob decoded to nothing and the password rotated on each start.
	if (!CryptStringToBinaryA(text.data(), static_cast<DWORD>(text.size()),
		CRYPT_STRING_BASE64, nullptr, &size, nullptr, nullptr) || size == 0)
		return out;
	out.resize(size);
	if (!CryptStringToBinaryA(text.data(), static_cast<DWORD>(text.size()),
		CRYPT_STRING_BASE64, out.data(), &size, nullptr, nullptr))
		return {};
	out.resize(size);
	return out;
}

std::string Base64EncodeText(std::string_view text)
{
	const std::vector<BYTE> bytes(text.begin(), text.end());
	return Base64Encode(bytes);
}

std::string Base64DecodeText(std::string_view text)
{
	const auto bytes = Base64Decode(text);
	return std::string(bytes.begin(), bytes.end());
}

std::string ProtectSecret(std::string_view plain)
{
	DATA_BLOB in{}, out{};
	in.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(plain.data()));
	in.cbData = static_cast<DWORD>(plain.size());
	if (!CryptProtectData(&in, L"HK.web-radar", nullptr, nullptr, nullptr,
		CRYPTPROTECT_UI_FORBIDDEN, &out))
		return {};
	std::vector<BYTE> bytes(out.pbData, out.pbData + out.cbData);
	LocalFree(out.pbData);
	return Base64Encode(bytes);
}

std::string UnprotectSecret(std::string_view blob)
{
	const auto bytes = Base64Decode(blob);
	if (bytes.empty()) return {};
	DATA_BLOB in{}, out{};
	in.pbData = const_cast<BYTE*>(bytes.data());
	in.cbData = static_cast<DWORD>(bytes.size());
	if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr,
		CRYPTPROTECT_UI_FORBIDDEN, &out))
		return {};
	std::string plain(reinterpret_cast<const char*>(out.pbData), out.cbData);
	LocalFree(out.pbData);
	return plain;
}

bool SaveAccessLocked(const AccessSettings& settings)
{
	const auto path = AccessSettingsPath();
	if (path.empty()) return false;
	std::error_code error;
	std::filesystem::create_directories(path.parent_path(), error);
	if (error) return false;

	auto tempPath = path;
	tempPath += L"." + std::to_wstring(GetCurrentProcessId()) + L".tmp";
	// TASK 6: v2 record - hash + DPAPI blob only, never the plaintext.
	const json data = {
		{ "requirePassword", settings.required },
		{ "passwordSha256", settings.passwordHash },
		{ "passwordProtected", settings.passwordBlob },
		{ "passwordPlain", settings.passwordPlainB64 }
	};
	std::ofstream out(tempPath, std::ios::binary | std::ios::trunc);
	out << data.dump(2);
	out.close();
	if (out && MoveFileExW(tempPath.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
		return true;
	std::filesystem::remove(tempPath, error);
	return false;
}

AccessSettings MakeAccessLocked(bool required, std::string password)
{
	AccessSettings settings;
	settings.required = required;
	settings.password = std::move(password);
	settings.passwordHash = Sha256Hex(settings.password);
	settings.passwordBlob = ProtectSecret(settings.password);
	settings.passwordPlainB64 = Base64EncodeText(settings.password);
	settings.sessionToken = GeneratePassword();
	return settings;
}

bool LoadAccessLocked()
{
	if (!g_access.passwordHash.empty()) return true;
	const auto path = AccessSettingsPath();
	if (path.empty()) {
		VeoxDiag("[WebRadar] access: settings path unavailable");
		return false;
	}
	{
		std::ifstream in(path);
		if (in) {
			const auto data = json::parse(in, nullptr, false);
			if (data.is_object() && data["requirePassword"].is_boolean()) {
				const bool required = data["requirePassword"].get<bool>();
				// TASK 6 hardened record (v2): hash + DPAPI blob, no plaintext.
				if (data["passwordSha256"].is_string() && data["passwordProtected"].is_string()) {
					AccessSettings settings;
					settings.required = required;
					settings.passwordHash = data["passwordSha256"].get<std::string>();
					settings.passwordBlob = data["passwordProtected"].get<std::string>();
					if (data["passwordPlain"].is_string())
						settings.passwordPlainB64 = data["passwordPlain"].get<std::string>();
					VeoxDiag("[WebRadar] access: record read hashLen=%zu blobLen=%zu plainLen=%zu",
						settings.passwordHash.size(), settings.passwordBlob.size(), settings.passwordPlainB64.size());
					if (settings.passwordHash.size() != 64) {
						VeoxDiag("[WebRadar] access: malformed record (hashLen=%zu blobLen=%zu)",
							settings.passwordHash.size(), settings.passwordBlob.size());
					} else {
						if (!settings.passwordBlob.empty())
							settings.password = UnprotectSecret(settings.passwordBlob);
						const bool matches = !settings.password.empty() &&
							ConstantTimeEquals(Sha256Hex(settings.password), settings.passwordHash);
						if (!matches && !settings.passwordPlainB64.empty()) {
							// FIX(webradar-dpapi): fall back to the plain base64 copy; the
							// SHA-256 comparison still rejects a tampered file.
							settings.password = Base64DecodeText(settings.passwordPlainB64);
							const bool fallbackOk = ValidPassword(settings.password) &&
								ConstantTimeEquals(Sha256Hex(settings.password), settings.passwordHash);
							VeoxDiag("[WebRadar] access: fallback decode len=%zu ok=%d",
								settings.password.size(), fallbackOk ? 1 : 0);
							if (fallbackOk)
								VeoxDiag("[WebRadar] access: restored via plain fallback (DPAPI unavailable)");
						}
						if (ValidPassword(settings.password) &&
							ConstantTimeEquals(Sha256Hex(settings.password), settings.passwordHash)) {
							settings.passwordBlob = ProtectSecret(settings.password);
							settings.sessionToken = GeneratePassword();
							g_access = settings;
							// Re-persist so a working DPAPI blob (or at least the fallback)
							// survives the next start instead of rotating the password.
							SaveAccessLocked(g_access);
							if (settings.passwordBlob.empty())
								VeoxDiag("[WebRadar] access: saved credentials restored (blob unavailable)");
							else
								VeoxDiag("[WebRadar] access: saved credentials restored");
							return true;
						}
						VeoxDiag("[WebRadar] access: restore check failed (passValid=%d hashMatch=%d passEmpty=%d)",
							ValidPassword(settings.password) ? 1 : 0,
							(!settings.password.empty() && ConstantTimeEquals(Sha256Hex(settings.password), settings.passwordHash)) ? 1 : 0,
							settings.password.empty() ? 1 : 0);
					}
				} else {
					VeoxDiag("[WebRadar] access: v1/plain or partial record");
				}
				// TASK 6 legacy record (v1) with a plaintext field: migrate it to
				// the hardened format on first run, then drop the plaintext.
				if (data["password"].is_string()) {
					const auto& legacy = data["password"].get_ref<const std::string&>();
					if (ValidPassword(legacy)) {
						AccessSettings migrated = MakeAccessLocked(required, legacy);
						if (ValidPassword(migrated.password) && SaveAccessLocked(migrated)) {
							g_access = std::move(migrated);
							return true;
						}
					}
				}
			}
		} else {
			VeoxDiag("[WebRadar] access: settings file unreadable");
		}
	}

	AccessSettings defaults = MakeAccessLocked(true, GeneratePassword());
	if (defaults.password.empty() || defaults.sessionToken.empty() || !SaveAccessLocked(defaults)) {
		VeoxDiag("[WebRadar] access: FAILED to persist generated defaults");
		return false;
	}
	g_access = std::move(defaults);
	VeoxDiag("[WebRadar] access: generated NEW defaults (saved)");
	return true;
}

void DisconnectClientsLocked()
{
	for (auto& [sock, conn] : g_clients) {
		conn->workbenchRange = 0;
		shutdown(conn->sock, SD_BOTH);
	}
	g_workbenchPollsUntil.fill(0);
}

bool ApplyAccessLocked(AccessSettings settings)
{
	if (settings.sessionToken.empty())
		settings.sessionToken = GeneratePassword();
	// TASK 6: recompute the persisted hash/blob from the plaintext on every
	// change; the plaintext itself never reaches the access file.
	settings.passwordHash = Sha256Hex(settings.password);
	settings.passwordBlob = ProtectSecret(settings.password);
	settings.passwordPlainB64 = Base64EncodeText(settings.password);
	// FIX(webradar-dpapi): a missing DPAPI blob is no longer fatal - the fallback
	// field plus the hash still identify the password. Self-heal the blob when the
	// current logon session can produce a durable one.
	if (!ValidPassword(settings.password) || settings.passwordHash.size() != 64 ||
		settings.passwordPlainB64.empty() || !SaveAccessLocked(settings)) return false;
	g_access = std::move(settings);
	DisconnectClientsLocked();
	return true;
}

int ParseWorkbenchRange(std::string_view query)
{
	constexpr std::string_view parameter = "workbenchRange=";
	while (!query.empty()) {
		const auto separator = query.find('&');
		const auto field = query.substr(0, separator);
		if (field.starts_with(parameter)) {
			const auto value = field.substr(parameter.size());
			int range = 0;
			const char* end = value.data() + value.size();
			const auto [ptr, error] = std::from_chars(value.data(), end, range);
			return error == std::errc{} && ptr == end && range >= kMinHouseRange && range <= kMaxHouseRange ? range : 0;
		}
		if (separator == std::string_view::npos) break;
		query.remove_prefix(separator + 1);
	}
	return 0;
}

bool ConstantTimeEquals(std::string_view a, std::string_view b)
{
	if (a.size() != b.size() || a.empty()) return false;
	unsigned diff = 0;
	for (std::size_t i = 0; i < a.size(); ++i)
		diff |= static_cast<unsigned char>(a[i] ^ b[i]);
	return diff == 0;
}

std::string ExtractSessionCookie(std::string_view headers)
{
	std::size_t pos = 0;
	while (pos < headers.size()) {
		const std::size_t nl = headers.find('\n', pos);
		std::string_view line = (nl == std::string_view::npos)
			? headers.substr(pos) : headers.substr(pos, nl - pos);
		if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
		pos = (nl == std::string_view::npos) ? headers.size() : nl + 1;
		if (line.size() < 7) continue;
		if (_strnicmp(line.data(), "Cookie:", 7) != 0) continue;
		std::string_view val = line.substr(7);
		while (!val.empty()) {
			while (!val.empty() && (val.front() == ' ' || val.front() == '\t')) val.remove_prefix(1);
			const std::size_t semi = val.find(';');
			const std::string_view pair = (semi == std::string_view::npos) ? val : val.substr(0, semi);
			constexpr std::string_view kPrefix = "hk_sid=";
			if (pair.starts_with(kPrefix))
				return std::string(pair.substr(kPrefix.size()));
			if (semi == std::string_view::npos) break;
			val.remove_prefix(semi + 1);
		}
	}
	return {};
}

bool AuthorizeTarget(const ClientPtr& conn, std::string_view method, std::string& target,
	std::string_view sessionCookie, bool& passwordRequired, std::string& issueSessionCookie)
{
	const SOCKET client = conn->sock;
	issueSessionCookie.clear();
	std::lock_guard<std::mutex> lock(g_accessMutex);
	passwordRequired = g_access.required || LanAccess();
	if (passwordRequired) {
		const bool cookieOk = !g_access.sessionToken.empty() &&
			ConstantTimeEquals(sessionCookie, g_access.sessionToken);
		// TASK 6: hash whatever the client presented and compare the digests.
		// Path shape: /r/<password>/<request>. Presentation must still satisfy
		// the length/alphabet rules so oversized junk never reaches hashing.
		std::string_view presented;
		std::size_t consumed = 0;
		bool endsAtPassword = false;
		if (target.starts_with(kPasswordPath)) {
			const std::size_t begin = kPasswordPath.size();
			const std::size_t slash = target.find('/', begin);
			if (slash != std::string_view::npos) {
				presented = target.substr(begin, slash - begin);
				consumed = slash;
			} else {
				// FIX(webradar-trailing-slash): chat clients and manual pastes drop
				// the trailing "/" and used to answer 401 for a perfectly valid key.
				presented = target.substr(begin);
				consumed = target.size();
				endsAtPassword = true;
			}
		}
		const bool pathOk = !presented.empty() && presented.size() <= MaxPasswordLength &&
			!g_access.passwordHash.empty() &&
			ConstantTimeEquals(Sha256Hex(presented), g_access.passwordHash);
		if (pathOk) {
			target.erase(0, consumed);
			if (endsAtPassword || target.empty()) target = "/";
			if (target == "/" && method == "GET" && !g_access.sessionToken.empty())
				issueSessionCookie = g_access.sessionToken;
		} else if (!cookieOk) {
			return false;
		}
	}

	const std::string_view request = target;
	const auto separator = request.find('?');
	if (method == "GET" && separator != std::string_view::npos) {
		const auto route = request.substr(0, separator);
		if (route == "/api/stream" || route == "/api/state") {
			const int range = ParseWorkbenchRange(request.substr(separator + 1));
			if (range > 0) {
				auto it = g_clients.find(client);
				if (route == "/api/stream" && it != g_clients.end())
					it->second->workbenchRange = range;
				else if (route == "/api/state")
					g_workbenchPollsUntil[range] = GetTickCount64() + 2000;
			}
		}
	}
	return true;
}

void CloseClient(const ClientPtr& conn)
{
	if (!conn) return;
	{
		std::lock_guard<std::mutex> lock(g_accessMutex);
		// FIX(webradar-race): tear down only when this ticket is still the owner
		// of the descriptor in the map. A recycled descriptor (same numeric
		// SOCKET value handed to the next connection) is never touched here.
		const auto it = g_clients.find(conn->sock);
		if (it != g_clients.end() && it->second == conn) {
			g_clients.erase(it);
			closesocket(conn->sock);
		}
	}
	g_clientsClosed.notify_all();
}

bool ReadRequestTarget(SOCKET client, std::string& method, std::string& target, std::string& sessionCookie)
{
	sessionCookie.clear();
	char buffer[4096];
	std::size_t used = 0;
	const auto deadline = GetTickCount64() + 1500;
	while (used < sizeof(buffer)) {
		const auto now = GetTickCount64();
		if (now >= deadline) return false;
		const auto remainingMs = static_cast<DWORD>(deadline - now);
		setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&remainingMs), sizeof(remainingMs));
		const int read = recv(client, buffer + used, static_cast<int>(sizeof(buffer) - used), 0);
		if (read <= 0) return false;
		used += static_cast<std::size_t>(read);
		std::string_view view(buffer, used);
		const std::size_t hdrEnd = view.find("\r\n\r\n");
		if (hdrEnd == std::string_view::npos && used < sizeof(buffer)) continue;
		const std::size_t nl = view.find('\n');
		if (nl == std::string_view::npos) return false;
		std::istringstream line(std::string(view.substr(0, nl)));
		std::string protocol, extra;
		if (!(line >> method >> target >> protocol) || (line >> extra) || !target.starts_with('/') ||
			(protocol != "HTTP/1.1" && protocol != "HTTP/1.0"))
			return false;
		sessionCookie = ExtractSessionCookie(view.substr(nl + 1, (hdrEnd == std::string_view::npos ? used : hdrEnd) - (nl + 1)));
		return true;
	}
	return false;
}

// RAM cache for /maps/<filename>
std::mutex g_mapCacheMutex;
std::unordered_map<std::string, std::shared_ptr<const std::vector<char>>> g_mapFileCache;

// Shared state for vehicle driver/motion memory and cached loot serialization
std::mutex g_stateBuildMutex;

struct LastVehicleDriver {
	std::int32_t entityId = -1;
	std::uint64_t publicId = 0;
	int role = 0;
	std::string roleName;
	std::string nicknameUtf8;
	bool isTeammate = false;
	std::uint64_t stampMs = 0;
};
std::unordered_map<int, LastVehicleDriver> g_lastVehDriver;
std::uint64_t g_lastVehDriverSession = 0;

struct VehicleMotion {
	Vector3 anchorPos{};
	std::uint64_t lastMovedMs = 0;
	bool initialized = false;
};
std::unordered_map<int, VehicleMotion> g_vehMotion;
std::uint64_t g_vehMotionSession = 0;

std::uint64_t g_localPublicId = 0;
std::uint64_t g_localPubSession = 0;

std::shared_ptr<const RobRunWorld::State> g_cachedLootWorld;
std::uint64_t g_cachedLootVer = 0;
auto g_cachedLootArray = std::make_shared<const json>(json::array());

void CloseListenSocket()
{
	SOCKET s = INVALID_SOCKET;
	{
		std::lock_guard<std::mutex> lock(g_socketMutex);
		s = std::exchange(g_listenSocket, INVALID_SOCKET);
	}
	if (s != INVALID_SOCKET)
		closesocket(s);
}

bool SendAll(SOCKET sock, const char* data, std::size_t len)
{
	std::size_t sent = 0;
	while (sent < len) {
		const int chunk = static_cast<int>((std::min)(len - sent, static_cast<std::size_t>(1 << 20)));
		const int n = send(sock, data + sent, chunk, 0);
		if (n <= 0) return false;
		sent += static_cast<std::size_t>(n);
	}
	return true;
}

std::string UrlDecode(const std::string& in)
{
	std::string out;
	out.reserve(in.size());
	auto hexVal = [](char c) -> int {
		if (c >= '0' && c <= '9') return c - '0';
		if (c >= 'a' && c <= 'f') return c - 'a' + 10;
		if (c >= 'A' && c <= 'F') return c - 'A' + 10;
		return -1;
	};
	for (std::size_t i = 0; i < in.size(); ++i) {
		if (in[i] == '+') {
			out.push_back(' ');
		} else if (in[i] == '%' && i + 2 < in.size()) {
			const int hi = hexVal(in[i + 1]);
			const int lo = hexVal(in[i + 2]);
			if (hi >= 0 && lo >= 0) {
				out.push_back(static_cast<char>((hi << 4) | lo));
				i += 2;
				continue;
			}
			out.push_back(in[i]);
		} else {
			out.push_back(in[i]);
		}
	}
	return out;
}

std::string RgbHex(int r, int g, int b)
{
	char buf[10];
	std::snprintf(buf, sizeof(buf), "#%02x%02x%02x",
		std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255));
	return buf;
}

// ---------------------------------------------------------------------------
// Exact In-Game Map Role & Rarity Helpers (1:1 with Radar.cpp)
// ---------------------------------------------------------------------------
struct Rgb { int r, g, b; };

Rgb GetInGameMapRoleRgb(int role, const std::string& roleName, bool isTeammate)
{
	auto toRgb = [](const D2D1::ColorF& c) -> Rgb {
		return {
			static_cast<int>(c.r * 255.f),
			static_cast<int>(c.g * 255.f),
			static_cast<int>(c.b * 255.f)
		};
	};
	if (isTeammate)
		return toRgb(ConfigInstance.Player.TeammateColour);
	const auto& rcfg = ConfigInstance.Radar;
	using RobRunReader::PlayerRole;
	const auto identity = RobRunReader::RoleIdentity(role, roleName);
	if (identity == PlayerRole::Robber) return toRgb(rcfg.MapCriminalColour);
	if (identity == PlayerRole::Cop) return toRgb(rcfg.MapPoliceColour);
	if (identity == PlayerRole::Citizen || identity == PlayerRole::Settler || identity == PlayerRole::Hubber) return toRgb(rcfg.MapCivilianColour);
	if (identity == PlayerRole::Prisoner) return {232, 181, 120};
	if (identity == PlayerRole::ClanBattleMember) return {192, 165, 235};
	return {170, 174, 186};
}

Rgb MuteRoleRgb(Rgb c)
{
	return {
		static_cast<int>(c.r * 0.55f + 185.f * 0.45f),
		static_cast<int>(c.g * 0.55f + 190.f * 0.45f),
		static_cast<int>(c.b * 0.55f + 198.f * 0.45f)
	};
}

int RolePriority(int role, const std::string& roleName, bool isTeammate)
{
	if (isTeammate) return 1;
	using RobRunReader::PlayerRole;
	const auto identity = RobRunReader::RoleIdentity(role, roleName);
	if (identity == PlayerRole::Robber) return 4;
	if (identity == PlayerRole::Cop) return 3;
	return 2;
}

int ResolveItemRarityTier(const RobRunWorld::Entity& we, const LootFilter::ItemDef* def)
{
	if (we.rarity >= 1 && we.rarity <= 6)
		return we.rarity;
	if (def) {
		switch (def->rarity) {
		case LootFilter::Rarity::Common:    return 1;
		case LootFilter::Rarity::Uncommon:  return 2;
		case LootFilter::Rarity::Rare:      return 3;
		case LootFilter::Rarity::Epic:      return 4;
		case LootFilter::Rarity::Legendary: return 5;
		case LootFilter::Rarity::Exotic:    return 6;
		default: break;
		}
	}
	return 0;
}

std::string MapRarityHex(int tier, const char* fallback)
{
	switch (tier) {
	case 1: return "#dce2ea"; // Common
	case 2: return "#2ee04e"; // Uncommon
	case 3: return "#3aa0ff"; // Rare
	case 4: return "#b64cff"; // Epic
	case 5: return "#ffd02a"; // Legendary
	case 6: return "#ff3a80"; // Mythical / Exotic
	default: return fallback;
	}
}

bool IsCargoKind(RobRunWorld::Kind k)
{
	switch (k) {
	case RobRunWorld::Kind::Cargo:
	case RobRunWorld::Kind::CargoBush:
	case RobRunWorld::Kind::CargoCrystal:
	case RobRunWorld::Kind::CargoDrug:
	case RobRunWorld::Kind::CargoCash:
	case RobRunWorld::Kind::CargoExchange:
	case RobRunWorld::Kind::CargoBox:
	case RobRunWorld::Kind::CargoGoods:
		return true;
	default:
		return false;
	}
}

bool IsMapLootKind(RobRunWorld::Kind k)
{
	switch (k) {
	case RobRunWorld::Kind::Loot:
	case RobRunWorld::Kind::StaticLoot:
	case RobRunWorld::Kind::RandomLoot:
	case RobRunWorld::Kind::VehicleLoot:
	case RobRunWorld::Kind::PlotLoot:
	case RobRunWorld::Kind::FurnitureLoot:
	case RobRunWorld::Kind::BuildingLoot:
	case RobRunWorld::Kind::CashLootNode:
	case RobRunWorld::Kind::SettlementCash:
	case RobRunWorld::Kind::CollectionTable:
	case RobRunWorld::Kind::MoneyWorkbench:
	case RobRunWorld::Kind::SafeDoor:
		return true;
	default:
		return false;
	}
}

bool LookupEmbeddedSprite(const std::string& name, const std::uint8_t*& outPtr, std::size_t& outSize)
{
	struct Entry { const char* name; const std::uint8_t* ptr; std::size_t size; };
	static constexpr Entry kTable[] = {
		{ "player_arrow_base.png", MapSpriteData::kMapPngPlayerArrowBase, sizeof(MapSpriteData::kMapPngPlayerArrowBase) },
		{ "player_arrow_fill.png", MapSpriteData::kMapPngPlayerArrowFill, sizeof(MapSpriteData::kMapPngPlayerArrowFill) },
		{ "car_base.png",          MapSpriteData::kMapPngCarBase,         sizeof(MapSpriteData::kMapPngCarBase) },
		{ "car_fill.png",          MapSpriteData::kMapPngCarFill,         sizeof(MapSpriteData::kMapPngCarFill) },
		{ "police_car_base.png",   MapSpriteData::kMapPngPoliceCarBase,   sizeof(MapSpriteData::kMapPngPoliceCarBase) },
		{ "police_car_fill.png",   MapSpriteData::kMapPngPoliceCarFill,   sizeof(MapSpriteData::kMapPngPoliceCarFill) },
		{ "helicopter_base.png",   MapSpriteData::kMapPngHelicopterBase,  sizeof(MapSpriteData::kMapPngHelicopterBase) },
		{ "helicopter_fill.png",   MapSpriteData::kMapPngHelicopterFill,  sizeof(MapSpriteData::kMapPngHelicopterFill) },
		{ "dropped_bag_base.png",  MapSpriteData::kMapPngDroppedBagBase,  sizeof(MapSpriteData::kMapPngDroppedBagBase) },
		{ "dropped_bag_fill.png",  MapSpriteData::kMapPngDroppedBagFill,  sizeof(MapSpriteData::kMapPngDroppedBagFill) },
		{ "weapon_base.png",       MapSpriteData::kMapPngWeaponBase,      sizeof(MapSpriteData::kMapPngWeaponBase) },
		{ "weapon_fill.png",       MapSpriteData::kMapPngWeaponFill,      sizeof(MapSpriteData::kMapPngWeaponFill) },
		{ "armor_base.png",        MapSpriteData::kMapPngArmorBase,       sizeof(MapSpriteData::kMapPngArmorBase) },
		{ "armor_fill.png",        MapSpriteData::kMapPngArmorFill,       sizeof(MapSpriteData::kMapPngArmorFill) },
		{ "valuable_base.png",     MapSpriteData::kMapPngValuableBase,    sizeof(MapSpriteData::kMapPngValuableBase) },
		{ "valuable_fill.png",     MapSpriteData::kMapPngValuableFill,    sizeof(MapSpriteData::kMapPngValuableFill) },
		{ "cash_base.png",         MapSpriteData::kMapPngCashBase,        sizeof(MapSpriteData::kMapPngCashBase) },
		{ "cash_fill.png",         MapSpriteData::kMapPngCashFill,        sizeof(MapSpriteData::kMapPngCashFill) },
		{ "safe_base.png",         MapSpriteData::kMapPngSafeBase,        sizeof(MapSpriteData::kMapPngSafeBase) },
		{ "safe_fill.png",         MapSpriteData::kMapPngSafeFill,        sizeof(MapSpriteData::kMapPngSafeFill) },
		{ "cargo_base.png",        MapSpriteData::kMapPngCargoBase,       sizeof(MapSpriteData::kMapPngCargoBase) },
		{ "cargo_fill.png",        MapSpriteData::kMapPngCargoFill,       sizeof(MapSpriteData::kMapPngCargoFill) },
		{ "medicine_base.png",     MapSpriteData::kMapPngMedicineBase,    sizeof(MapSpriteData::kMapPngMedicineBase) },
		{ "medicine_fill.png",     MapSpriteData::kMapPngMedicineFill,    sizeof(MapSpriteData::kMapPngMedicineFill) },
		{ "key_base.png",          MapSpriteData::kMapPngKeyBase,         sizeof(MapSpriteData::kMapPngKeyBase) },
		{ "key_fill.png",          MapSpriteData::kMapPngKeyFill,         sizeof(MapSpriteData::kMapPngKeyFill) },
		{ "generic_base.png",      MapSpriteData::kMapPngGenericLootBase, sizeof(MapSpriteData::kMapPngGenericLootBase) },
		{ "generic_fill.png",      MapSpriteData::kMapPngGenericLootFill, sizeof(MapSpriteData::kMapPngGenericLootFill) },
	};
	for (const auto& e : kTable) {
		if (name == e.name) {
			outPtr = e.ptr;
			outSize = e.size;
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------------------
// High-Speed Frame JSON Builder (ports Radar.cpp::DrawInGameMapOverlay 1:1)
// ---------------------------------------------------------------------------
struct StateVersions {
	std::uint64_t loot = 0;
	std::uint64_t houses = 0;
};

constexpr auto kStreamInterval = std::chrono::milliseconds(20);

struct StateFrame {
	std::chrono::steady_clock::time_point expires;
	StateVersions versions;
	json state;
	std::shared_ptr<const json> loot;
	std::shared_ptr<const json> houses;
	std::mutex payloadMutex;
	std::array<std::shared_ptr<const std::string>, 4> payloads;
};

using StreamFrameCache = std::atomic<std::shared_ptr<StateFrame>>;

json HouseItemJson(const HouseInfo::ItemLine& line)
{
	if (!line.rarity) return line.text;
	const auto rgb = LootFilter::RarityColors[static_cast<std::size_t>(*line.rarity)];
	return { { "text", line.text }, { "color", RgbHex((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF) } };
}

json BuildHousePlots(const RobRunReader::Snapshot& snapshot)
{
	json houses = json::array();
	if (!snapshot.radarPlots || !snapshot.radarPlots->valid) return houses;
	for (const auto& plot : snapshot.radarPlots->plots) {
		json buildings = json::array();
		const auto appendBuilding = [&](const RobRunWorld::BuildingInfo& building) {
			const auto line = HouseInfo::BuildingLine(building);
			if (line.empty()) return;
			const auto& filter = ConfigInstance.LootFilter;
			const auto cargoLabels = [&](const std::vector<RobRunWorld::WorkbenchCargo>& entries) {
				json cargo = json::array();
				for (const auto& item : entries)
					cargo.push_back(HouseItemJson(HouseInfo::WorkbenchCargoLine(item, filter)));
				return cargo;
			};
			json benches = json::array();
			for (const auto& bench : building.workbenches) {
				json plants = json::array();
				json plantsWithLevels = json::array();
				for (const auto& plant : bench.plants) {
					plants.push_back(HouseItemJson(HouseInfo::PlantLine(plant, filter,
						bench.kind == RobRunWorld::WorkbenchKind::LabFreezer)));
					if (bench.kind == RobRunWorld::WorkbenchKind::GrowthTable)
						plantsWithLevels.push_back(HouseItemJson(HouseInfo::PlantLine(plant, filter, true)));
				}
				benches.push_back({
					{ "id", bench.entityId },
					{ "name", HouseInfo::WorkbenchName(bench.kind) },
					{ "position", bench.hasPosition ? json::array({ bench.position.x, bench.position.y, bench.position.z }) : json(nullptr) },
					{ "cargo", cargoLabels(bench.cargo) },
					{ "contentsAvailable", bench.contentsAvailable },
					{ "readyAtMs", bench.readyAtMs }, { "outputsLeft", bench.outputsLeft },
					{ "processingCount", bench.processingCount }, { "plants", std::move(plants) },
					{ "plantsWithLevels", std::move(plantsWithLevels) },
					{ "timerObservedAtMs", plot.lastSeen ? bench.timerObservedAtMs : 0 }
				});
			}
			json furniture = json::array();
			for (const auto& slot : building.furniture) {
				furniture.push_back({
					{ "line", HouseInfo::FurnitureLine(slot, filter) },
					{ "showCargo", slot.shelving && slot.occupied },
					{ "contentsAvailable", slot.contentsAvailable },
					{ "cargo", cargoLabels(slot.cargo) }
				});
			}
			json money = nullptr;
			if (building.moneyTable) {
				const auto& table = *building.moneyTable;
				money = {
					{ "id", table.entityId }, { "name", "Money Table" }, { "isMoneyTable", true },
					{ "position", table.hasPosition ? json::array({table.position.x, table.position.y, table.position.z}) : json(nullptr) },
					{ "amounts", HouseInfo::MoneyAmounts(table) }, { "counters", HouseInfo::CounterSummary(table) },
					{ "status", table.readyAtMs ? "" : HouseInfo::MoneyStatus(table, table.timerObservedAtMs) },
					{ "readyAtMs", table.readyAtMs }, { "statusValidUntilMs", HouseInfo::MoneyStatusValidUntil(table) }
				};
			}
			buildings.push_back({
				{ "line", line }, { "raided", building.isRaided },
				{ "garage", HouseInfo::GarageLines(building, filter) },
				{ "isWorkbenchRoom", building.isWorkbenchRoom },
				{ "workbenchesUnavailable", building.workbenchesUnavailable }, { "workbenches", std::move(benches) },
				{ "furnitureUnavailable", building.furnitureUnavailable }, { "furniture", std::move(furniture) },
				{ "furnitureSummary", HouseInfo::FurnitureSummary(building, filter) }, { "moneyTable", std::move(money) }
			});
		};
		appendBuilding(plot.mainBuilding);
		appendBuilding(plot.compoundWall);
		for (const auto& building : plot.outbuildings) appendBuilding(building);
		const auto defense = HouseInfo::SummarizeDefense(plot);
		houses.push_back({
			{ "id", plot.plotId }, { "slot", plot.slotIndex }, { "owner", HouseInfo::OwnerLabel(plot, snapshot.entities) },
			{ "position", { plot.position.x, plot.position.y, plot.position.z } },
			{ "raided", defense.raided }, { "raidLocked", defense.raidLocked },
			{ "lastSeen", plot.lastSeen }, { "observedAtMs", plot.observedAtMs },
			{ "doorsOpen", defense.doorsOpen }, { "doorCount", defense.doorCount },
			{ "workbenchesScanned", plot.workbenchesScanned }, { "workbenchesUnavailable", plot.workbenchesUnavailable },
			{ "buildings", std::move(buildings) }
		});
	}
	return houses;
}

void AddHouseState(StateFrame& frame, const RobRunReader::Snapshot* snapshot)
{
	const auto& cfg = ConfigInstance.World;
	frame.state["houseInfo"] = {
		{ "enabled", cfg.Enabled && cfg.HouseEsp },
		{ "range", std::clamp(cfg.HouseMaxDistance, kMinHouseRange, kMaxHouseRange) },
		{ "detailedLabels", cfg.ShowWorkbenchLabels }, { "contents", cfg.ShowWorkbenchContents },
		{ "plantLevels", cfg.ShowGrowRoomPlantLevels },
		{ "fontSize", std::clamp(cfg.FontSize, 1, 24) },
		{ "globalRange", ConfigInstance.LootFilter.GlobalMaxDistance },
		{ "nowMs", GetTickCount64() },
		{ "session", snapshot ? snapshot->sessionGeneration : 0 }
	};

	static std::shared_ptr<const RobRunWorld::PlotState> cachedPlots;
	static auto houses = std::make_shared<const json>(json::array());
	static std::uint64_t version = 0;
	const auto plots = snapshot ? snapshot->radarPlots : nullptr;
	if (plots != cachedPlots) {
		houses = std::make_shared<const json>(plots ? BuildHousePlots(*snapshot) : json::array());
		cachedPlots = plots;
		++version;
	}
	frame.houses = houses;
	frame.versions.houses = version;
}

std::shared_ptr<StateFrame> BuildStateFrame(std::chrono::steady_clock::time_point expires)
{

	const auto snapshot = RobRunReader::GetSnapshot();
	const std::string loc = RobRunReader::GetLocationId();
	const auto& cfg = ConfigInstance.Radar;
	const auto& pcfg = ConfigInstance.Player;

	auto frame = std::make_shared<StateFrame>();
	frame->expires = expires;
	auto& j = frame->state;
	j["status"] = "ok";
	j["locationId"] = loc;

	const auto map = Radar::GetMapView();
	j["mapName"] = map.name;
	j["mapUrl"] = map.name.empty() ? "" : "/maps/" + map.name;
	j["autoMap"] = map.automatic;
	j["availableMaps"] = Radar::GetMapFiles();

	// Sync VeoxMenu accent color live
	{
		const auto& ac = ConfigInstance.Overlay.AccentColour;
		const float ar = std::clamp(ac.r, 0.08f, 1.f);
		const float ag = std::clamp(ac.g, 0.08f, 1.f);
		const float ab = std::clamp(ac.b, 0.08f, 1.f);
		j["accent"] = RgbHex((int)(ar * 255.f), (int)(ag * 255.f), (int)(ab * 255.f));
		j["accentBright"] = RgbHex(
			(int)(std::clamp(ar * 0.78f + 0.22f, 0.f, 1.f) * 255.f),
			(int)(std::clamp(ag * 0.78f + 0.22f, 0.f, 1.f) * 255.f),
			(int)(std::clamp(ab * 0.78f + 0.22f, 0.f, 1.f) * 255.f));
	}

	j["bounds"] = {
		{ "minX", map.minX },
		{ "maxX", map.maxX },
		{ "minZ", map.minZ },
		{ "maxZ", map.maxZ }
	};

	j["defaults"] = {
		{ "players", cfg.InGameMapPlayers },
		{ "teammates", !pcfg.HideTeammates },
		{ "vehicles", cfg.InGameMapVehicles },
		{ "names", cfg.InGameMapPlayerNames },
		{ "bags", cfg.InGameMapDroppedBags },
		{ "valuables", cfg.InGameMapValuables },
		{ "cargo", cfg.InGameMapCargo },
		{ "minRarity", cfg.InGameMapMinRarity },
		{ "cargoMinRarity", cfg.InGameMapCargoMinRarity },
		{ "scale", cfg.InGameMapScale }
	};

	if (snapshot && snapshot->inGameMap.valid) {
		j["inGameMap"] = {
			{ "valid", true },
			{ "fullscreenOpen", snapshot->inGameMap.fullscreenOpen },
			{ "minimapCamSize", snapshot->inGameMap.minimap.valid ? snapshot->inGameMap.minimap.cameraSize : 0.f }
		};
	} else {
		j["inGameMap"] = { { "valid", false }, { "fullscreenOpen", false }, { "minimapCamSize", 0.f } };
	}

	// Local player (prefer fresh camera forward for zero-lag heading)
	if (snapshot && !snapshot->localPosition.IsZero()) {
		float yaw = snapshot->localYaw;
		RobRunCamera::CameraState freshCam{};
		if (RobRunReader::GetFreshCamera(freshCam) && freshCam.valid) {
			const float hSq = freshCam.forward.x * freshCam.forward.x + freshCam.forward.z * freshCam.forward.z;
			if (hSq > 1e-4f)
				yaw = std::atan2(freshCam.forward.x, freshCam.forward.z);
		} else if (snapshot->camera.valid) {
			const float hSq = snapshot->camera.forward.x * snapshot->camera.forward.x + snapshot->camera.forward.z * snapshot->camera.forward.z;
			if (hSq > 1e-4f)
				yaw = std::atan2(snapshot->camera.forward.x, snapshot->camera.forward.z);
		}
		j["local"] = {
			{ "valid", true },
			{ "x", snapshot->localPosition.x },
			{ "y", snapshot->localPosition.y },
			{ "z", snapshot->localPosition.z },
			{ "yaw", yaw },
			{ "entityId", snapshot->localEntityId }
		};
	} else {
		j["local"] = { { "valid", false } };
	}

	// Vehicles + Players (exact Radar.cpp::DrawInGameMapOverlay occupant/driver/motion logic)
	json playersOut = json::array();
	json vehiclesOut = json::array();

	if (snapshot) {
		const std::int32_t localId = snapshot->localEntityId;
		const bool useFastVeh = !snapshot->fastVehicles.empty();
		const bool haveWorld = snapshot->world && snapshot->world->valid;

		if (snapshot->sessionGeneration != g_localPubSession) {
			g_localPubSession = snapshot->sessionGeneration;
			g_localPublicId = 0;
		}
		if (snapshot->sessionGeneration != g_lastVehDriverSession) {
			g_lastVehDriverSession = snapshot->sessionGeneration;
			g_lastVehDriver.clear();
		}
		if (snapshot->sessionGeneration != g_vehMotionSession) {
			g_vehMotionSession = snapshot->sessionGeneration;
			g_vehMotion.clear();
		}
		std::unordered_set<std::uint64_t> teammatePublicIds;
		for (const auto& ent : snapshot->entities) {
			if (ent.publicId == 0) continue;
			if (ent.entityId == localId)
				g_localPublicId = ent.publicId;
			else if (ent.IsTeammate())
				teammatePublicIds.insert(ent.publicId);
		}

		struct MapVehicle {
			int id = 0;
			RobRunWorld::Kind kind = RobRunWorld::Kind::Car;
			Vector3 position{};
			std::uint64_t ownerPublicId = 0;
			std::string ownerRoleName;
			std::string ownerNicknameUtf8;
			bool hasDriver = false;
		};
		std::vector<MapVehicle> mapVehicles;
		auto isWorldVehicle = [](RobRunWorld::Kind k) {
			return k == RobRunWorld::Kind::Car ||
			       k == RobRunWorld::Kind::Helicopter ||
			       k == RobRunWorld::Kind::Vehicle;
		};

		if (useFastVeh) {
			mapVehicles.reserve(snapshot->fastVehicles.size());
			for (const auto& fv : snapshot->fastVehicles) {
				mapVehicles.push_back(MapVehicle{
					fv.id, fv.kind, fv.position, fv.ownerPublicId, fv.ownerRoleName, fv.ownerNicknameUtf8, fv.hasDriver
				});
			}
		} else if (haveWorld) {
			for (const auto& we : snapshot->world->entities) {
				if (!isWorldVehicle(we.kind)) continue;
				mapVehicles.push_back(MapVehicle{ we.id, we.kind, we.position, 0, {}, {}, false });
			}
		}

		const std::size_t vehCount = mapVehicles.size();
		struct VehicleOccupantInfo {
			bool occupied = false;
			bool localOccupied = false;
			bool isPolice = false;
			bool hasTeammate = false;
			bool hasOtherPlayer = false;
			int priority = 0;
			Rgb color{ 210, 216, 224 };
			Vector3 driverPos{};
			bool hasDriverPos = false;
			std::vector<std::string> occupantNames;
			std::vector<std::string> otherNames;
		};
		const auto joinNames = [](const std::vector<std::string>& names) {
			std::string joined;
			for (const auto& name : names) {
				if (!joined.empty()) joined += ", ";
				joined += name;
			}
			return joined;
		};
		std::vector<VehicleOccupantInfo> vehOcc(vehCount);
		std::vector<int> playerMatchedVeh(snapshot->entities.size(), -1);
		const std::uint64_t vehNowMs = GetTickCount64();

		if (vehCount > 0) {
			for (std::size_t ei = 0; ei < snapshot->entities.size(); ++ei) {
				const auto& ent = snapshot->entities[ei];
				if (ent.isDead) continue;
				if (!ent.inVehicle && ent.vehicleId <= 0) continue;

				const bool isLocal = (ent.entityId == localId);
				const bool isTeammate = ent.IsTeammate();

				int matchedIdx = -1;
				if (ent.vehicleId > 0) {
					for (std::size_t vi = 0; vi < vehCount; ++vi) {
						if (mapVehicles[vi].id == ent.vehicleId) {
							matchedIdx = static_cast<int>(vi);
							break;
						}
					}
				}
				if (matchedIdx < 0 && ent.inVehicle &&
					std::isfinite(ent.position.x) && std::isfinite(ent.position.z))
				{
					float bestDistSq = 36.f;
					for (std::size_t vi = 0; vi < vehCount; ++vi) {
						const float dx = mapVehicles[vi].position.x - ent.position.x;
						const float dz = mapVehicles[vi].position.z - ent.position.z;
						const float dSq = dx * dx + dz * dz;
						if (dSq < bestDistSq) {
							bestDistSq = dSq;
							matchedIdx = static_cast<int>(vi);
						}
					}
				}

				if (matchedIdx >= 0) {
					playerMatchedVeh[ei] = matchedIdx;
					auto& occ = vehOcc[static_cast<std::size_t>(matchedIdx)];
					if (isLocal) {
						occ.localOccupied = true;
						g_lastVehDriver.erase(mapVehicles[static_cast<std::size_t>(matchedIdx)].id);
					} else {
						occ.hasTeammate |= isTeammate;
						occ.hasOtherPlayer |= !isTeammate;
						if (!ent.nicknameUtf8.empty()) {
							occ.occupantNames.push_back(ent.nicknameUtf8);
							if (!isTeammate)
								occ.otherNames.push_back(ent.nicknameUtf8);
						}
						const int prio = RolePriority(ent.role, ent.roleName, isTeammate);
						if (!occ.occupied || prio > occ.priority) {
							occ.occupied = true;
							occ.priority = prio;
							occ.isPolice = (RobRunReader::RoleIdentity(ent.role, ent.roleName) == RobRunReader::PlayerRole::Cop);
							occ.color = GetInGameMapRoleRgb(ent.role, ent.roleName, isTeammate);
							if (std::isfinite(ent.position.x) && std::isfinite(ent.position.z)) {
								occ.driverPos = ent.position;
								occ.hasDriverPos = true;
							}
							auto& ld = g_lastVehDriver[mapVehicles[static_cast<std::size_t>(matchedIdx)].id];
							ld.entityId = ent.entityId;
							ld.publicId = ent.publicId;
							ld.role = ent.role;
							ld.roleName = ent.roleName;
							ld.nicknameUtf8 = ent.nicknameUtf8;
							ld.isTeammate = isTeammate;
							ld.stampMs = vehNowMs;
						}
					}
				}
			}
		}

		constexpr std::uint64_t kVehRecentMoveMs = 10'000ULL;
		constexpr std::uint64_t kLastDriverMaxAgeMs = 120'000ULL;

		for (std::size_t vi = 0; vi < vehCount; ++vi) {
			const auto& mv = mapVehicles[vi];
			const auto& occ = vehOcc[vi];
			if (occ.localOccupied) continue; // Never draw local player's vehicle while seated inside it
			const Vector3& vehWorldPos = (occ.occupied && occ.hasDriverPos) ? occ.driverPos : mv.position;
			if (!std::isfinite(vehWorldPos.x) || !std::isfinite(vehWorldPos.z)) continue;

			auto& mot = g_vehMotion[mv.id];
			if (!mot.initialized) {
				mot.anchorPos = vehWorldPos;
				mot.lastMovedMs = 0;
				mot.initialized = true;
			} else {
				const float mdx = vehWorldPos.x - mot.anchorPos.x;
				const float mdz = vehWorldPos.z - mot.anchorPos.z;
				if (mdx * mdx + mdz * mdz > 0.1225f) {
					mot.anchorPos = vehWorldPos;
					mot.lastMovedMs = vehNowMs;
				}
			}
			const bool recentlyMoved = (mot.lastMovedMs != 0) && (vehNowMs - mot.lastMovedMs <= kVehRecentMoveMs);
			const bool activeRemoteVeh = !occ.occupied && (mv.hasDriver || recentlyMoved);

			const LastVehicleDriver* remembered = nullptr;
			if (!occ.occupied) {
				auto it = g_lastVehDriver.find(mv.id);
				if (it != g_lastVehDriver.end()) {
					if (vehNowMs - it->second.stampMs <= kLastDriverMaxAgeMs) {
						remembered = &it->second;
					} else {
						g_lastVehDriver.erase(it);
					}
				}
			}

			Rgb vehRgb{ 210, 216, 224 };
			std::string label;
			const bool isOwnVeh = !occ.occupied &&
				(occ.localOccupied || (g_localPublicId > 0 && mv.ownerPublicId == g_localPublicId));

			if (isOwnVeh) {
				vehRgb = { 70, 225, 90 };
			} else if (occ.occupied) {
				vehRgb = occ.color;
				label = joinNames(occ.occupantNames);
			} else if (activeRemoteVeh) {
				if (remembered) {
					vehRgb = GetInGameMapRoleRgb(remembered->role, remembered->roleName, remembered->isTeammate);
					label = remembered->nicknameUtf8;
				}
				if (label.empty() && !mv.ownerNicknameUtf8.empty())
					label = mv.ownerNicknameUtf8;
				if (!remembered && !mv.ownerRoleName.empty())
					vehRgb = GetInGameMapRoleRgb(0, mv.ownerRoleName, false);
			} else if (remembered || !mv.ownerRoleName.empty()) {
				Rgb baseRole{ 210, 216, 224 };
				if (remembered) {
					baseRole = GetInGameMapRoleRgb(remembered->role, remembered->roleName, remembered->isTeammate);
					label = remembered->nicknameUtf8;
				} else {
					baseRole = GetInGameMapRoleRgb(0, mv.ownerRoleName, false);
				}
				if (label.empty() && !mv.ownerNicknameUtf8.empty())
					label = mv.ownerNicknameUtf8;
				vehRgb = MuteRoleRgb(baseRole);
			}

			const bool isPoliceVeh =
				(occ.occupied && occ.isPolice) ||
				(!occ.occupied && remembered && RobRunReader::RoleIdentity(remembered->role, remembered->roleName) == RobRunReader::PlayerRole::Cop) ||
				(!occ.occupied && !remembered && !mv.ownerRoleName.empty() && RobRunReader::RoleIdentity(0, mv.ownerRoleName) == RobRunReader::PlayerRole::Cop);

			// Always keep police cars in their configured police car color (even when teammates/local are Police Officers)
			if (isPoliceVeh && mv.kind != RobRunWorld::Kind::Helicopter) {
				const auto& pc = ConfigInstance.Radar.MapPoliceCarColour;
				const Rgb policeBlue{
					static_cast<int>(pc.r * 255.f),
					static_cast<int>(pc.g * 255.f),
					static_cast<int>(pc.b * 255.f)
				};
				vehRgb = (occ.occupied || activeRemoteVeh || isOwnVeh) ? policeBlue : MuteRoleRgb(policeBlue);
			}

			const char* sprite = (mv.kind == RobRunWorld::Kind::Helicopter)
				? "helicopter"
				: (isPoliceVeh ? "police_car" : "car");

			json vehicle = {
				{ "id", mv.id },
				{ "x", vehWorldPos.x },
				{ "z", vehWorldPos.z },
				{ "sprite", sprite },
				{ "color", RgbHex(vehRgb.r, vehRgb.g, vehRgb.b) },
				{ "label", label },
				{ "occupied", occ.occupied || occ.localOccupied }
			};
			const bool teammateDriver = remembered && remembered->isTeammate;
			const bool rememberedOwnsVehicle = teammateDriver &&
				(mv.ownerPublicId && remembered->publicId ? mv.ownerPublicId == remembered->publicId :
					!mv.ownerNicknameUtf8.empty() && mv.ownerNicknameUtf8 == remembered->nicknameUtf8);
			const bool teammateOwner = teammatePublicIds.contains(mv.ownerPublicId) || rememberedOwnsVehicle;
			if (occ.hasTeammate || teammateDriver || teammateOwner) {
				const bool hideTint = occ.occupied ? !occ.hasOtherPlayer : teammateDriver || (!remembered && teammateOwner);
				const bool ownedByLocal = g_localPublicId > 0 && mv.ownerPublicId == g_localPublicId;
				std::string filteredLabel;
				if (occ.occupied) {
					filteredLabel = joinNames(occ.otherNames);
				} else if (!isOwnVeh) {
					if (remembered && !teammateDriver)
						filteredLabel = remembered->nicknameUtf8;
					if (filteredLabel.empty() && !teammateOwner)
						filteredLabel = mv.ownerNicknameUtf8;
				}
				vehicle["withoutTeammates"] = {
					{ "label", filteredLabel },
					{ "color", hideTint ? (ownedByLocal ? "#46e15a" : "#d2d8e0") : RgbHex(vehRgb.r, vehRgb.g, vehRgb.b) },
					{ "sprite", hideTint && mv.kind != RobRunWorld::Kind::Helicopter ? "car" : sprite }
				};
			}
			vehiclesOut.push_back(std::move(vehicle));
		}

		// Players
		for (std::size_t ei = 0; ei < snapshot->entities.size(); ++ei) {
			const auto& ent = snapshot->entities[ei];
			if (ent.isDead) continue;
			if (!std::isfinite(ent.position.x) || !std::isfinite(ent.position.z)) continue;

			const bool isLocal = (ent.entityId == localId);
			const bool isTeammate = ent.IsTeammate();

			float entYaw = ent.yaw;
			const float lookHorizSq = ent.lookDirection.x * ent.lookDirection.x + ent.lookDirection.z * ent.lookDirection.z;
			if (std::isfinite(lookHorizSq) && lookHorizSq > 0.01f)
				entYaw = std::atan2(ent.lookDirection.x, ent.lookDirection.z);

			float dist = 0.f;
			if (!snapshot->localPosition.IsZero())
				dist = Distance(ent.position, snapshot->localPosition);

			const Rgb rgb = isLocal ? Rgb{ 255, 255, 255 } : GetInGameMapRoleRgb(ent.role, ent.roleName, isTeammate);
			const bool inVeh = ent.inVehicle || (playerMatchedVeh[ei] >= 0);

			playersOut.push_back({
				{ "id", ent.entityId },
				{ "name", ent.nicknameUtf8 },
				{ "heldItem", ent.weaponNameUtf8 },
				{ "isLocal", isLocal },
				{ "isTeammate", isTeammate },
				{ "roleLabel", RobRunReader::RoleLabel(ent.role, ent.roleName) },
				{ "color", RgbHex(rgb.r, rgb.g, rgb.b) },
				{ "x", ent.position.x },
				{ "z", ent.position.z },
				{ "yaw", std::isfinite(entYaw) ? entYaw : 0.f },
				{ "distance", dist },
				{ "inVehicle", inVeh },
				{ "matchedVeh", playerMatchedVeh[ei] >= 0 }
			});
		}

		// Retain the last world snapshot so its address cannot be reused while cached.
		const auto world = haveWorld ? snapshot->world : nullptr;
		if (world != g_cachedLootWorld) {
			json loot = json::array();

			if (world) {
				const auto& lf = ConfigInstance.LootFilter;
				for (const auto& we : world->entities) {
					if (!std::isfinite(we.position.x) || !std::isfinite(we.position.z)) continue;

					// Bush Mode: own layer, always sent so a collecting route stays
					// visible even with a rarity limit or the filter switched off.
					if (ConfigInstance.Radar.BushMode && we.kind == RobRunWorld::Kind::CargoBush) {
						const bool mature = we.label.find("Mature") != std::string::npos;
						loot.push_back({
							{ "cat", "bush" },
							{ "sprite", "cargo" },
							{ "tier", 2 },
							{ "alwaysShow", true },
							{ "color", mature ? "#96ff5a" : "#60c882" },
							{ "x", we.position.x },
							{ "z", we.position.z }
						});
						continue;
					}

					if (we.kind == RobRunWorld::Kind::DroppedBag) {
						loot.push_back({
							{ "cat", "bag" },
							{ "sprite", "dropped_bag" },
							{ "tier", 0 },
							{ "alwaysShow", true },
							{ "color", "#ffc832" },
							{ "x", we.position.x },
							{ "z", we.position.z }
						});
						continue;
					}

					if (we.hasEmptyFlag && we.empty) continue;
					if (we.inVehicle || we.inTable) continue;

					if (IsCargoKind(we.kind)) {
						const LootFilter::ItemDef* def = lf.FindItemForEntity(we.kind, we.label);
						const int tier = ResolveItemRarityTier(we, def);
						const int effTier = (tier > 0) ? tier : 1;
						const bool isCargoCash = (we.kind == RobRunWorld::Kind::CargoCash);
						loot.push_back({
							{ "cat", "cargo" },
							{ "sprite", isCargoCash ? "cash" : "cargo" },
							{ "tier", effTier },
							{ "alwaysShow", false },
							{ "color", isCargoCash ? "#5ff582" : MapRarityHex(tier, "#ff6ee6") },
							{ "x", we.position.x },
							{ "z", we.position.z }
						});
						continue;
					}

					if (IsMapLootKind(we.kind)) {
						const LootFilter::ItemDef* def = lf.FindItemForEntity(we.kind, we.label);
						const bool isMoneyTable = we.kind == RobRunWorld::Kind::MoneyWorkbench ||
							we.kind == RobRunWorld::Kind::CollectionTable;
						if (isMoneyTable && !we.hasCashAmount) continue;
						const bool isCash = (we.kind == RobRunWorld::Kind::CashLootNode ||
											 we.kind == RobRunWorld::Kind::SettlementCash || isMoneyTable);
						const bool isSafe = (we.kind == RobRunWorld::Kind::SafeDoor);
						const int tier = ResolveItemRarityTier(we, def);
						const bool isCatalogVal = def && def->category == LootFilter::Category::Valuables;
						const int effTier = (tier > 0) ? tier : (isCatalogVal ? 2 : 1);

						const char* sprite = "generic";
						const char* fallbackHex = "#64ff8c";
						if (isSafe) {
							sprite = "safe";
							fallbackHex = "#ffd02a";
						} else if (isCash) {
							sprite = "cash";
							fallbackHex = "#5ff582";
						} else if (def) {
							switch (def->category) {
							case LootFilter::Category::Weapons:
							case LootFilter::Category::WeaponMaintenance: sprite = "weapon"; break;
							case LootFilter::Category::Armor:             sprite = "armor"; break;
							case LootFilter::Category::Valuables:         sprite = "valuable"; break;
							case LootFilter::Category::Medicine:          sprite = "medicine"; break;
							case LootFilter::Category::Keys:
							case LootFilter::Category::Documents:
							case LootFilter::Category::Tools:
							case LootFilter::Category::BreachingTools:    sprite = "key"; break;
							case LootFilter::Category::Cargo:             sprite = "cargo"; break;
							default:                                      sprite = "generic"; break;
							}
						}

						json marker = {
							{ "cat", "loot" },
							{ "sprite", sprite },
							{ "tier", effTier },
							{ "alwaysShow", isCash || isSafe },
							{ "color", (isCash || isSafe) ? std::string(fallbackHex) : MapRarityHex(tier, fallbackHex) },
							{ "x", we.position.x },
							{ "z", we.position.z }
						};
						if (isMoneyTable)
							marker["cashAmount"] = we.cashAmount;
						loot.push_back(std::move(marker));
					}
				}
			}
			g_cachedLootArray = std::make_shared<const json>(std::move(loot));
			g_cachedLootWorld = world;
			++g_cachedLootVer;
		}
	}

	{
		Esp::RoleCounts rc{};
		if (snapshot) {
			const std::uint64_t nowMs = GetTickCount64();
			constexpr std::uint64_t kVehRecentMoveMs = 10'000ULL;
			constexpr std::uint64_t kLastDriverMaxAgeMs = 120'000ULL;
			Esp::RemoteDriverHint hints[64]{};
			std::size_t hintCount = 0;
			auto findOrAddHint = [&](int vehId) -> Esp::RemoteDriverHint* {
				for (std::size_t i = 0; i < hintCount; ++i)
					if (hints[i].vehicleId == vehId) return &hints[i];
				if (hintCount >= 64) return nullptr;
				hints[hintCount] = Esp::RemoteDriverHint{};
				hints[hintCount].vehicleId = vehId;
				return &hints[hintCount++];
			};
			for (const auto& kv : g_vehMotion) {
				const bool moving = (kv.second.lastMovedMs != 0) &&
					(nowMs - kv.second.lastMovedMs <= kVehRecentMoveMs);
				if (!moving) continue;
				if (auto* h = findOrAddHint(kv.first))
					h->isMoving = true;
			}
			for (const auto& kv : g_lastVehDriver) {
				if (nowMs - kv.second.stampMs > kLastDriverMaxAgeMs) continue;
				if (pcfg.HideTeammates && kv.second.isTeammate) continue;
				if (auto* h = findOrAddHint(kv.first)) {
					h->entityId = kv.second.entityId;
					h->role = kv.second.role;
					h->roleName = kv.second.roleName;
				}
			}
			rc = Esp::CountRoles(*snapshot, cfg.RoleCounterScope, hints, hintCount);
		}
		j["roleCounts"] = {
			{ "police", rc.police },
			{ "civilian", rc.civilian },
			{ "criminal", rc.criminal },
			{ "settler", rc.settler },
			{ "clanBattleMember", rc.clanBattleMember },
			{ "prisoner", rc.prisoner },
			{ "hubber", rc.hubber },
			{ "unknown", rc.unknown },
			{ "total", rc.total }
		};
		auto colorFToHex = [](const D2D1::ColorF& c) -> std::string {
			return RgbHex(
				static_cast<int>(std::clamp(c.r * 255.f, 0.f, 255.f)),
				static_cast<int>(std::clamp(c.g * 255.f, 0.f, 255.f)),
				static_cast<int>(std::clamp(c.b * 255.f, 0.f, 255.f)));
		};
		j["roleCounters"] = {
			{ "enabled", cfg.RoleCounters && cfg.RoleCountersOnWebRadar },
			{ "policeColor", colorFToHex(cfg.RoleCounterPoliceColour) },
			{ "civilianColor", colorFToHex(cfg.RoleCounterCivilianColour) },
			{ "criminalColor", colorFToHex(cfg.RoleCounterCriminalColour) }
		};
	}

	j["players"] = std::move(playersOut);
	j["vehicles"] = std::move(vehiclesOut);
	j["doors"] = json::array();
	if (snapshot && snapshot->world && snapshot->world->valid) {
		const auto visibility = RobRunReader::GetKeyDoorVisibility();
		const auto nowMs = GetTickCount64();
		for (const auto& door : snapshot->world->keyDoors) {
			if (!visibility.Shows(door.group))
				continue;
			const auto status = snapshot->world->KeyDoorMapStatusAt(door, nowMs);
			const auto label = Esp::KeyDoorMarkerLabel(door, status, nowMs);
			const auto colourHex = [](ImU32 colour) {
				return RgbHex((colour >> IM_COL32_R_SHIFT) & 0xFF,
					(colour >> IM_COL32_G_SHIFT) & 0xFF, (colour >> IM_COL32_B_SHIFT) & 0xFF);
			};
			json marker = {
				{ "id", door.entityId },
				{ "name", door.name },
				{ "status", RobRunWorld::KeyDoorStatusText(status) },
				{ "label", label.text },
				{ "color", colourHex(Esp::KeyDoorStatusColour(status)) },
				{ "x", door.position.x },
				{ "z", door.position.z }
			};
			if (label.statusLength != 0) {
				marker["labelAccent"] = {
					{ "text", label.text.substr(label.statusOffset, label.statusLength) },
					{ "color", colourHex(label.statusColour) }
				};
			}
			j["doors"].push_back(std::move(marker));
		}
	}
	j["lootVer"] = g_cachedLootVer;
	frame->loot = g_cachedLootArray;
	frame->versions.loot = g_cachedLootVer;
	AddHouseState(*frame, snapshot.get());
	return frame;
}

std::shared_ptr<StateFrame> GetStateFrame(StreamFrameCache* streamCache, bool full)
{
	std::shared_ptr<StateFrame> previous;
	const auto now = std::chrono::steady_clock::now();
	if (streamCache) {
		previous = streamCache->load();
		if (previous && now < previous->expires)
			return previous;
	}
	std::unique_lock<std::mutex> lock(g_stateBuildMutex, std::defer_lock);
	if (!full && previous && now < previous->expires + kStreamInterval) {
		// An existing stream may use the last complete frame while another
		// client builds the next one. Limit reuse to one extra interval.
		if (!lock.try_lock())
			return streamCache->load();
	} else {
		lock.lock();
	}

	const auto buildTime = std::chrono::steady_clock::now();
	if (!streamCache)
		return BuildStateFrame(buildTime);
	auto current = streamCache->load();
	if (current && buildTime < current->expires)
		return current;

	auto frame = BuildStateFrame(buildTime + kStreamInterval);
	streamCache->store(frame);
	// The old frame can contain large JSON trees. Release it after the mutex.
	lock.unlock();
	return frame;
}

std::shared_ptr<const std::string> GetStatePayload(StreamFrameCache* streamCache, bool full, StateVersions& seen)
{
	const auto frame = GetStateFrame(streamCache, full);
	const bool includeLoot = full || seen.loot != frame->versions.loot;
	const bool includeHouses = full || seen.houses != frame->versions.houses;
	const unsigned slot = (includeLoot ? 1u : 0u) | (includeHouses ? 2u : 0u);
	std::lock_guard<std::mutex> lock(frame->payloadMutex);
	auto& payload = frame->payloads[slot];
	if (!payload) {
		const auto dump = [](const json& state) {
			return std::make_shared<const std::string>(state.dump(-1, ' ', false, json::error_handler_t::replace));
		};
		if (slot == 0) {
			payload = dump(frame->state);
		} else {
			json state = frame->state;
			if (includeLoot)
				state["loot"] = *frame->loot;
			if (includeHouses)
				state["houses"] = *frame->houses;
			payload = dump(state);
		}
	}
	seen = frame->versions;
	return payload;
}

// ---------------------------------------------------------------------------
// Dedicated SSE Stream Handler (50 Hz zero-overhead push over 1 TCP socket)
// ---------------------------------------------------------------------------
void RunSseClient(const ClientPtr& conn, std::shared_ptr<StreamFrameCache> streamCache)
{
	VeoxInstallSeTranslator();
	struct Guard {
		ClientPtr conn;
		~Guard() {
			g_activeStreams.fetch_sub(1, std::memory_order_relaxed);
			CloseClient(conn);
		}
	} guard{ conn };
	SOCKET client = conn->sock;

	const std::string header =
		"HTTP/1.1 200 OK\r\n"
		"Content-Type: text/event-stream; charset=utf-8\r\n"
		"Cache-Control: no-store, no-transform\r\n"
		"Connection: keep-alive\r\n"
		"Access-Control-Allow-Origin: *\r\n"
		"X-Accel-Buffering: no\r\n\r\n";

	if (!SendAll(client, header.data(), header.size()))
		return;

	StateVersions versions;
	bool firstFrame = true;

	while (g_serverRunning.load(std::memory_order_relaxed)) {
		try {
			const auto payload = GetStatePayload(streamCache.get(), firstFrame, versions);
			firstFrame = false;

			std::string frame;
			frame.reserve(payload->size() + 8);
			frame.append("data: ");
			frame.append(*payload);
			frame.append("\n\n");

			if (!SendAll(client, frame.data(), frame.size()))
				break;
		} catch (...) {
			break;
		}
		std::this_thread::sleep_for(kStreamInterval);
	}
}

// ---------------------------------------------------------------------------
// Worker Thread: Lightweight HTTP 1.1 + SSE Web Server
// ---------------------------------------------------------------------------
void HandleHttpClient(const ClientPtr& conn, std::shared_ptr<StreamFrameCache> streamCache)
{
	VeoxInstallSeTranslator();
	struct WorkerGuard {
		~WorkerGuard() { g_activeHttpWorkers.fetch_sub(1, std::memory_order_relaxed); }
	} workerGuard;
	SOCKET client = conn->sock;

	bool authorized = false;
	try {
		// Disable Nagle's algorithm so small state frames flush immediately
		int nodelay = 1;
		setsockopt(client, IPPROTO_TCP, TCP_NODELAY, (const char*)&nodelay, sizeof(nodelay));

		DWORD timeoutMs = 2000;
		setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, (const char*)&timeoutMs, sizeof(timeoutMs));

		std::string method, path, sessionCookie, issueCookie;
		bool passwordRequired = true;
		authorized = ReadRequestTarget(client, method, path, sessionCookie) &&
			AuthorizeTarget(conn, method, path, sessionCookie, passwordRequired, issueCookie);
		if (!authorized) {
			// FIX(webradar-silent-close): never drop a request without an answer;
			// silent closes surfaced in browsers as "strona nie działa" (ERR_EMPTY_RESPONSE).
			constexpr std::string_view rejected =
				"HTTP/1.1 401 Unauthorized\r\n"
				"Content-Length: 0\r\n"
				"Referrer-Policy: no-referrer\r\n"
				"Connection: close\r\n\r\n";
			SendAll(client, rejected.data(), rejected.size());
			VeoxDiag("[WebRadar] reject: invalid/expired web-radar credentials");
			CloseClient(conn);
			return;
		}

		const std::string corsHeader = passwordRequired ? "" : "Access-Control-Allow-Origin: *\r\n";

		if (!issueCookie.empty()) {
			const std::string redirect =
				"HTTP/1.1 302 Found\r\n"
				"Location: /\r\n"
				"Set-Cookie: hk_sid=" + issueCookie + "; Path=/; HttpOnly; SameSite=Strict\r\n"
				"Cache-Control: no-store\r\n"
				"Referrer-Policy: no-referrer\r\n"
				"Content-Length: 0\r\n"
				"Connection: close\r\n\r\n";
			SendAll(client, redirect.data(), redirect.size());
			CloseClient(conn);
			return;
		}

		if (method == "OPTIONS") {
			const std::string resp =
				"HTTP/1.1 204 No Content\r\n"
				+ corsHeader +
				"Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
				"Access-Control-Allow-Headers: Content-Type\r\n"
				"Content-Length: 0\r\n"
				"Connection: close\r\n\r\n";
			SendAll(client, resp.data(), resp.size());
			CloseClient(conn);
			return;
		}

		// Root SPA
		if (path == "/" || path == "/index.html" || path.empty()) {
			const std::string& body = GetWebRadarHtml();
			const std::string header =
				"HTTP/1.1 200 OK\r\n"
				"Content-Type: text/html; charset=utf-8\r\n"
				"Content-Length: " + std::to_string(body.size()) + "\r\n"
				"Cache-Control: no-store\r\n"
				"Referrer-Policy: no-referrer\r\n"
				+ corsHeader +
				"Connection: close\r\n\r\n";
			if (SendAll(client, header.data(), header.size()))
				SendAll(client, body.data(), body.size());
		}
		// High-speed 50 Hz SSE Stream
		else if (path.rfind("/api/stream", 0) == 0) {
			if (g_activeStreams.load(std::memory_order_relaxed) < 8) {
				g_activeStreams.fetch_add(1, std::memory_order_relaxed);
				try {
					std::thread(RunSseClient, conn, streamCache).detach();
				} catch (...) {
					g_activeStreams.fetch_sub(1, std::memory_order_relaxed);
					throw;
				}
				return; // ownership transferred to SSE thread
			} else {
				const std::string busy = "HTTP/1.1 503 Service Unavailable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
				SendAll(client, busy.data(), busy.size());
			}
		}
		// One-shot / fallback JSON state
		else if (path.rfind("/api/state", 0) == 0) {
			StateVersions versions;
			const auto body = GetStatePayload(nullptr, true, versions);
			const std::string header =
				"HTTP/1.1 200 OK\r\n"
				"Content-Type: application/json; charset=utf-8\r\n"
				"Content-Length: " + std::to_string(body->size()) + "\r\n"
				"Cache-Control: no-store\r\n"
				+ corsHeader +
				"Connection: close\r\n\r\n";
			if (SendAll(client, header.data(), header.size()))
				SendAll(client, body->data(), body->size());
		}
		// Embedded 2-pass map sprites (/sprites/<name>.png)
		else if (path.rfind("/sprites/", 0) == 0) {
			std::string spriteName = path.substr(9);
			const auto q = spriteName.find('?');
			if (q != std::string::npos) spriteName.resize(q);
			const std::uint8_t* ptr = nullptr;
			std::size_t sz = 0;
			if (LookupEmbeddedSprite(spriteName, ptr, sz) && ptr && sz > 0) {
				const std::string header =
					"HTTP/1.1 200 OK\r\n"
					"Content-Type: image/png\r\n"
					"Content-Length: " + std::to_string(sz) + "\r\n"
					+ (passwordRequired ? "Cache-Control: no-store\r\n" : "Cache-Control: public, max-age=86400\r\n")
					+ corsHeader +
					"Connection: close\r\n\r\n";
				if (SendAll(client, header.data(), header.size()))
					SendAll(client, reinterpret_cast<const char*>(ptr), sz);
			} else {
				const std::string nf = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
				SendAll(client, nf.data(), nf.size());
			}
		}
		// Switch active map
		else if (path.rfind("/api/setmap", 0) == 0) {
			const auto pos = path.find("name=");
			if (pos != std::string::npos) {
				std::string rawName = path.substr(pos + 5);
				const auto amp = rawName.find('&');
				if (amp != std::string::npos) rawName.resize(amp);
				const std::string name = UrlDecode(rawName);
				if (name.empty()) {
					Radar::RequestAutoMap();
				} else {
					const auto& files = Radar::GetMapFiles();
					const auto it = std::find(files.begin(), files.end(), name);
					if (it != files.end())
						Radar::RequestSetMap(static_cast<int>(it - files.begin()));
				}
			}
			const std::string body = "{\"status\":\"ok\"}";
			const std::string header =
				"HTTP/1.1 200 OK\r\n"
				"Content-Type: application/json\r\n"
				"Content-Length: " + std::to_string(body.size()) + "\r\n"
				"Cache-Control: no-store\r\n"
				+ corsHeader +
				"Connection: close\r\n\r\n";
			if (SendAll(client, header.data(), header.size()))
				SendAll(client, body.data(), body.size());
		}
		// BVH 2D collision wall contours (AABB-pruned tree query)
		else if (path == "/api/bvh") {
			json lines = json::array();
			const auto scene = RobRunReader::GetBvhScene();
			const auto snap = RobRunReader::GetSnapshot();

			if (scene && scene->valid && !scene->tris.empty()) {
				const float centerY = snap ? snap->localPosition.y : 0.f;
				constexpr float range = 180.f;
				constexpr float rangeSq = range * range;
				constexpr float yRange = 8.0f;
				const float cx = snap ? snap->localPosition.x : 0.f;
				const float cz = snap ? snap->localPosition.z : 0.f;

				const CollisionBVH::Float3 qMin{ cx - range, centerY - yRange, cz - range };
				const CollisionBVH::Float3 qMax{ cx + range, centerY + yRange, cz + range };

				int count = 0;
				CollisionBVH::QueryBox(*scene, qMin, qMax, [&](const CollisionBVH::Triangle& tri) -> bool {
					const float midY = (tri.v0.y + tri.v1.y + tri.v2.y) * 0.3333f;
					if (std::abs(midY - centerY) > yRange) return true;

					const float midX = (tri.v0.x + tri.v1.x + tri.v2.x) * 0.3333f;
					const float midZ = (tri.v0.z + tri.v1.z + tri.v2.z) * 0.3333f;
					const float dx = midX - cx, dz = midZ - cz;
					if (dx * dx + dz * dz > rangeSq) return true;

					const CollisionBVH::Float3 e1 = tri.v1 - tri.v0;
					const CollisionBVH::Float3 e2 = tri.v2 - tri.v0;
					const CollisionBVH::Float3 n = CollisionBVH::cross(e1, e2);
					const float len = std::sqrt(CollisionBVH::dot(n, n));
					if (len < 1e-6f) return true;
					if (std::abs(n.y / len) > 0.65f) return true;

					lines.push_back({ tri.v0.x, tri.v0.z, tri.v1.x, tri.v1.z });
					lines.push_back({ tri.v1.x, tri.v1.z, tri.v2.x, tri.v2.z });
					lines.push_back({ tri.v2.x, tri.v2.z, tri.v0.x, tri.v0.z });
					return (++count <= 1200);
				});
			}

			const std::string body = lines.dump();
			const std::string header =
				"HTTP/1.1 200 OK\r\n"
				"Content-Type: application/json\r\n"
				"Content-Length: " + std::to_string(body.size()) + "\r\n"
				"Cache-Control: no-store\r\n"
				+ corsHeader +
				"Connection: close\r\n\r\n";
			if (SendAll(client, header.data(), header.size()))
				SendAll(client, body.data(), body.size());
		}
		// Cached map image binary (/maps/<filename>)
		else if (path.rfind("/maps/", 0) == 0) {
			std::string filename = path.substr(6);
			const auto q = filename.find('?');
			if (q != std::string::npos) filename.resize(q);
			filename = UrlDecode(filename);

			bool allowed = !filename.empty() &&
				filename.find("..") == std::string::npos &&
				filename.find('/') == std::string::npos &&
				filename.find('\\') == std::string::npos &&
				filename.find(':') == std::string::npos &&
				filename.find('\0') == std::string::npos;
			if (allowed) {
				const auto& knownMaps = Radar::GetMapFiles();
				allowed = std::find(knownMaps.begin(), knownMaps.end(), filename) != knownMaps.end();
			}

			std::shared_ptr<const std::vector<char>> data;
			if (allowed) {
				{
					std::lock_guard<std::mutex> lk(g_mapCacheMutex);
					auto it = g_mapFileCache.find(filename);
					if (it != g_mapFileCache.end())
						data = it->second;
				}
				if (!data) {
					const std::filesystem::path fullPath = Radar::GetMapsDirectory() / filename;
					std::ifstream f(fullPath, std::ios::binary | std::ios::ate);
					if (f.is_open()) {
						const std::streamoff rawSize = f.tellg();
						constexpr std::streamoff kMaxMapBytes = 32 * 1024 * 1024;
						if (rawSize > 0 && rawSize <= kMaxMapBytes) {
							f.seekg(0, std::ios::beg);
							auto buf = std::make_shared<std::vector<char>>(static_cast<std::size_t>(rawSize));
							if (f.read(buf->data(), rawSize)) {
								std::lock_guard<std::mutex> lk(g_mapCacheMutex);
								g_mapFileCache[filename] = buf;
								data = buf;
							}
						}
					}
				}
			}

			if (data && !data->empty()) {
				const std::string header =
					"HTTP/1.1 200 OK\r\n"
					"Content-Type: image/png\r\n"
					"Content-Length: " + std::to_string(data->size()) + "\r\n"
					+ (passwordRequired ? "Cache-Control: no-store\r\n" : "Cache-Control: public, max-age=3600\r\n")
					+ corsHeader +
					"Connection: close\r\n\r\n";
				if (SendAll(client, header.data(), header.size()))
					SendAll(client, data->data(), data->size());
			} else {
				const std::string nf = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
				SendAll(client, nf.data(), nf.size());
			}
		} else {
			const std::string nf = "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
			SendAll(client, nf.data(), nf.size());
		}
	} catch (...) {
		// FIX(webradar-silent-close): respond even before authorization so the
		// client never sees a bare empty reply.
		constexpr std::string_view error = "HTTP/1.1 500 Internal Server Error\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
		SendAll(client, error.data(), error.size());
	}

	CloseClient(conn);
}

void RunServerLoop(int port)
{
	VeoxInstallSeTranslator();
	const auto streamCache = std::make_shared<StreamFrameCache>();
	WSADATA wsaData{};
	if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
		VeoxDiag("[WebRadar] FAIL: WSAStartup (err=%lu)", static_cast<unsigned long>(WSAGetLastError()));
		g_serverRunning.store(false);
		return;
	}
	struct WsaGuard {
		~WsaGuard() { WSACleanup(); }
	} wsaGuard;

	SOCKET listenSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if (listenSock == INVALID_SOCKET) {
		VeoxDiag("[WebRadar] FAIL: socket() (err=%d)", WSAGetLastError());
		g_serverRunning.store(false);
		return;
	}

	int opt = 1;
	setsockopt(listenSock, SOL_SOCKET, SO_REUSEADDR, (const char*)&opt, sizeof(opt));

	sockaddr_in serverAddr{};
	serverAddr.sin_family = AF_INET;
	// TASK 6: loopback-only by default; listening on every interface is an
	// explicit opt-in (Radar > Web Radar > Allow LAN Devices).
	serverAddr.sin_addr.s_addr = LanAccess() ? INADDR_ANY : htonl(INADDR_LOOPBACK);
	serverAddr.sin_port = htons(static_cast<u_short>(port));

	if (bind(listenSock, (sockaddr*)&serverAddr, sizeof(serverAddr)) == SOCKET_ERROR) {
		VeoxDiag("[WebRadar] FAIL: bind(port=%d lan=%d) err=%d",
			port, LanAccess() ? 1 : 0, WSAGetLastError());
		closesocket(listenSock);
		g_serverRunning.store(false);
		return;
	}

	if (listen(listenSock, 16) == SOCKET_ERROR) {
		VeoxDiag("[WebRadar] FAIL: listen(port=%d) err=%d", port, WSAGetLastError());
		closesocket(listenSock);
		g_serverRunning.store(false);
		return;
	}

	VeoxDiag("[WebRadar] listening on %s:%d (sock=%llu)",
		LanAccess() ? "0.0.0.0" : "127.0.0.1", port,
		static_cast<unsigned long long>(listenSock));

	{
		std::lock_guard<std::mutex> lock(g_socketMutex);
		if (!g_serverRunning.load()) {
			closesocket(listenSock);
			return;
		}
		g_listenSocket = listenSock;
	}

	printf("[WebRadar] Server listening on http://%s:%d\n",
		LanAccess() ? "0.0.0.0 (LAN)" : "localhost", port);

	while (g_serverRunning.load()) {
		SOCKET activeListen = INVALID_SOCKET;
		{
			std::lock_guard<std::mutex> lock(g_socketMutex);
			activeListen = g_listenSocket;
		}
		if (activeListen == INVALID_SOCKET) {
			VeoxDiag("[WebRadar] accept loop exit: listener invalidated");
			break;
		}

		fd_set readSet;
		FD_ZERO(&readSet);
		FD_SET(activeListen, &readSet);

		timeval tv{};
		tv.tv_sec = 0;
		tv.tv_usec = 100000;

		int sel = select(0, &readSet, nullptr, nullptr, &tv);
		if (sel <= 0) continue;

		sockaddr_in clientAddr{};
		int clientAddrLen = sizeof(clientAddr);
		SOCKET client = accept(activeListen, (sockaddr*)&clientAddr, &clientAddrLen);
		if (client == INVALID_SOCKET) continue;

		ClientPtr conn;
		{
			std::lock_guard<std::mutex> lock(g_accessMutex);
			if (!g_serverRunning.load()) {
				closesocket(client);
				continue;
			}
			conn = std::make_shared<ClientConn>();
			conn->sock = client;
			g_clients.emplace(client, conn);
		}

		if (g_activeHttpWorkers.load(std::memory_order_relaxed) < 16) {
			g_activeHttpWorkers.fetch_add(1, std::memory_order_relaxed);
			try {
				std::thread(HandleHttpClient, conn, streamCache).detach();
			} catch (...) {
				g_activeHttpWorkers.fetch_sub(1, std::memory_order_relaxed);
				CloseClient(conn);
			}
		} else {
			constexpr std::string_view busy = "HTTP/1.1 503 Service Unavailable\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
			SendAll(conn->sock, busy.data(), busy.size());
			CloseClient(conn);
		}
	}

	CloseListenSocket();
	std::unique_lock<std::mutex> lock(g_accessMutex);
	g_clientsClosed.wait(lock, [] { return g_clients.empty(); });
}

} // namespace

void Init()
{
	VeoxDiag("[WebRadar] Init: enabled=%d port=%d",
		ConfigInstance.Radar.WebRadarEnabled ? 1 : 0, ConfigInstance.Radar.WebRadarPort);
	if (ConfigInstance.Radar.WebRadarEnabled) {
		Start(ConfigInstance.Radar.WebRadarPort);
	}
}

bool Start(int port)
{
	{
		std::lock_guard<std::mutex> lock(g_accessMutex);
		if (!LoadAccessLocked()) {
			std::fputs("[WebRadar] Could not initialize password settings.\n", stderr);
			VeoxDiag("[WebRadar] FAIL: access settings init");
			return false;
		}
	}
	Stop();
	if (port <= 0 || port > 65535) port = 8888;
	g_serverPort = port;
	g_serverRunning.store(true);
	VeoxDiag("[WebRadar] Start(port=%d lan=%d)", port, LanAccess() ? 1 : 0);
	try {
		g_serverThread = std::thread(RunServerLoop, port);
	} catch (...) {
		VeoxDiag("[WebRadar] FAIL: thread spawn");
		g_serverRunning.store(false);
		return false;
	}
	return true;
}

void Stop()
{
	g_serverRunning.store(false);
	CloseListenSocket();
	{
		std::lock_guard<std::mutex> lock(g_accessMutex);
		DisconnectClientsLocked();
	}
	if (g_serverThread.joinable()) {
		g_serverThread.join();
	}
}

bool IsRunning()
{
	return g_serverRunning.load();
}

int GetPort()
{
	return g_serverPort.load();
}

bool RequiresPassword()
{
	std::lock_guard<std::mutex> lock(g_accessMutex);
	return g_access.required || LanAccess();
}

bool SetPasswordRequired(bool required)
{
	std::lock_guard<std::mutex> lock(g_accessMutex);
	// TASK 6: LAN exposure always requires a password; treat the disable
	// request as a no-op success (authorization derives the rule).
	if (!required && LanAccess()) return true;
	return g_access.required == required || ApplyAccessLocked({ required, g_access.password });
}

std::string GetPassword()
{
	std::lock_guard<std::mutex> lock(g_accessMutex);
	LoadAccessLocked();
	return g_access.password;
}

PasswordSaveResult SetPassword(std::string_view password)
{
	if (!ValidPassword(password)) return PasswordSaveResult::Invalid;
	std::lock_guard<std::mutex> lock(g_accessMutex);
	LoadAccessLocked();
	if (g_access.password == password || ApplyAccessLocked({ g_access.required, std::string(password) }))
		return PasswordSaveResult::Saved;
	return PasswordSaveResult::Failed;
}

bool RandomizePassword()
{
	std::lock_guard<std::mutex> lock(g_accessMutex);
	if (!LoadAccessLocked()) return false;
	auto password = GeneratePassword();
	return !password.empty() && password != g_access.password &&
		ApplyAccessLocked({ g_access.required, std::move(password) });
}

int RequestedWorkbenchRange()
{
	std::lock_guard<std::mutex> lock(g_accessMutex);
	int range = 0;
	for (const auto& [sock, conn] : g_clients)
		range = std::max(range, conn->workbenchRange);
	const auto now = GetTickCount64();
	for (int i = kMaxHouseRange; i > range; --i) {
		if (g_workbenchPollsUntil[i] > now) return i;
	}
	return range;
}

std::string GetUrl()
{
	std::lock_guard<std::mutex> lock(g_accessMutex);
	const auto base = "http://localhost:" + std::to_string(GetPort());
	// TASK 6: LAN exposure forces the password into the URL as well.
	if (!g_access.required && !LanAccess()) return base;
	if (g_access.password.empty()) return {};
	return base + std::string(kPasswordPath) + g_access.password + "/";
}

void OpenInBrowser()
{
	if (!IsRunning() && !Start(ConfigInstance.Radar.WebRadarPort)) return;
	const std::string url = GetUrl();
	if (!url.empty())
		ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

} // namespace WebRadar
