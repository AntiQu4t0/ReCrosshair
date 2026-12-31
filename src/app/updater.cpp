#include "app/updater.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <winhttp.h>

#include <shlobj.h>

#include <algorithm>
#include <string>
#include <vector>

namespace updater {
namespace {

constexpr wchar_t kOwner[] = L"AntiQu4t0";
constexpr wchar_t kRepo[] = L"ReCrosshair";
constexpr wchar_t kUserAgent[] = L"ReCrosshair-Updater/1.0";
constexpr int kTimeoutMs = 8000;
// Limite per le risposte JSON/HTML (API GitHub e redirect).
constexpr size_t kMaxBodyBytes = 8u * 1024u * 1024u;
// Limite per il download dell'exe: la build statica pesa circa 18 MB.
constexpr size_t kMaxDownloadBytes = 512u * 1024u * 1024u;

std::wstring RepoUrl(const wchar_t* suffix) {
    std::wstring url = L"https://";
    url += suffix;
    url += L"/";
    url += kOwner;
    url += L"/";
    url += kRepo;
    return url;
}

std::wstring ApiUrl() {
    return RepoUrl(L"api.github.com/repos") + L"/releases/latest";
}

std::wstring ReleasesPageUrl() {
    return RepoUrl(L"github.com") + L"/releases/latest";
}

std::wstring LatestDownloadUrl() {
    return RepoUrl(L"github.com") + L"/releases/latest/download/ReCrosshair.exe";
}

std::wstring Win32ErrorText(DWORD code) {
    wchar_t* buffer = nullptr;
    const DWORD size = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                                          FORMAT_MESSAGE_IGNORE_INSERTS,
                                      nullptr, code, 0, reinterpret_cast<LPWSTR>(&buffer), 0,
                                      nullptr);
    std::wstring text = size && buffer ? std::wstring(buffer, size) : std::wstring();
    if (buffer) {
        LocalFree(buffer);
    }
    while (!text.empty() && (text.back() == L'\n' || text.back() == L'\r' || text.back() == L' ')) {
        text.pop_back();
    }
    return text;
}

std::wstring Utf8ToWide(const std::string& text) {
    if (text.empty()) {
        return {};
    }
    const int size = MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0);
    if (size <= 0) {
        return {};
    }
    std::wstring result(size_t(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), result.data(), size);
    return result;
}

struct Handle {
    HINTERNET value = nullptr;
    Handle() = default;
    explicit Handle(HINTERNET handle) : value(handle) {}
    ~Handle() {
        if (value) {
            WinHttpCloseHandle(value);
        }
    }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
};

bool CrackUrl(const std::wstring& url, std::wstring* host, std::wstring* path, INTERNET_PORT* port,
              bool* secure) {
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    parts.dwHostNameLength = DWORD(-1);
    parts.dwUrlPathLength = DWORD(-1);
    parts.dwExtraInfoLength = DWORD(-1);
    if (!WinHttpCrackUrl(url.c_str(), UINT(url.size()), 0, &parts)) {
        return false;
    }
    *host = std::wstring(parts.lpszHostName, parts.dwHostNameLength);
    *path = std::wstring(parts.lpszUrlPath, parts.dwUrlPathLength);
    if (parts.dwExtraInfoLength > 0) {
        path->append(parts.lpszExtraInfo, parts.dwExtraInfoLength);
    }
    *port = parts.nPort;
    *secure = parts.nScheme == INTERNET_SCHEME_HTTPS;
    return true;
}

// GET in HTTPS. Scrive il corpo in `body` oppure nel file `file`.
bool HttpTransfer(const std::wstring& url, const wchar_t* accept, HANDLE file, std::string* body,
                  size_t maxBytes, std::wstring* error) {
    std::wstring host;
    std::wstring path;
    INTERNET_PORT port = 0;
    bool secure = true;
    if (!CrackUrl(url, &host, &path, &port, &secure) || host.empty()) {
        *error = L"Invalid URL.";
        return false;
    }

    Handle session(WinHttpOpen(kUserAgent, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                               WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session.value) {
        *error = L"WinHTTP is not available (" + Win32ErrorText(GetLastError()) + L").";
        return false;
    }
    WinHttpSetTimeouts(session.value, kTimeoutMs, kTimeoutMs, kTimeoutMs * 2, kTimeoutMs * 4);
    DWORD decompress = WINHTTP_DECOMPRESSION_FLAG_ALL;
    WinHttpSetOption(session.value, WINHTTP_OPTION_DECOMPRESSION, &decompress, sizeof(decompress));

    Handle connect(WinHttpConnect(session.value, host.c_str(), port, 0));
    if (!connect.value) {
        *error = L"Connection failed: " + Win32ErrorText(GetLastError());
        return false;
    }

    Handle request(WinHttpOpenRequest(connect.value, L"GET", path.c_str(), nullptr,
                                      WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                      secure ? WINHTTP_FLAG_SECURE : 0));
    if (!request.value) {
        *error = L"Request failed: " + Win32ErrorText(GetLastError());
        return false;
    }

    std::wstring headers = L"Accept: ";
    headers += accept;
    headers += L"\r\nCache-Control: no-cache\r\n";
    if (!WinHttpSendRequest(request.value, headers.c_str(), DWORD(-1), WINHTTP_NO_REQUEST_DATA, 0, 0,
                            0)) {
        *error = L"Send failed: " + Win32ErrorText(GetLastError());
        return false;
    }
    if (!WinHttpReceiveResponse(request.value, nullptr)) {
        *error = L"No response from the server: " + Win32ErrorText(GetLastError());
        return false;
    }

    DWORD status = 0;
    DWORD statusSize = sizeof(status);
    if (!WinHttpQueryHeaders(request.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize,
                             WINHTTP_NO_HEADER_INDEX)) {
        *error = L"Invalid response: " + Win32ErrorText(GetLastError());
        return false;
    }
    if (status != 200) {
        if (status == 404) {
            *error = L"Release not found on GitHub.";
        } else if (status == 403) {
            *error = L"GitHub rejected the request (too many calls or private repository).";
        } else {
            *error = L"The server returned " + std::to_wstring(status) + L".";
        }
        return false;
    }

    std::vector<char> buffer(64 * 1024);
    size_t total = 0;
    for (;;) {
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request.value, &available)) {
            *error = L"Read failed: " + Win32ErrorText(GetLastError());
            return false;
        }
        if (available == 0) {
            break;
        }
        while (available > 0) {
            const DWORD capacity = DWORD(buffer.size());
            const DWORD chunk = available < capacity ? available : capacity;
            DWORD read = 0;
            if (!WinHttpReadData(request.value, buffer.data(), chunk, &read)) {
                *error = L"Read failed: " + Win32ErrorText(GetLastError());
                return false;
            }
            if (read == 0) {
                available = 0;
                break;
            }
            total += read;
            if (total > maxBytes) {
                *error = file ? L"The update file is too large." : L"Response too large.";
                return false;
            }
            if (file) {
                DWORD written = 0;
                if (!WriteFile(file, buffer.data(), read, &written, nullptr) || written != read) {
                    *error = L"Write failed: " + Win32ErrorText(GetLastError());
                    return false;
                }
            } else if (body) {
                body->append(buffer.data(), size_t(read));
            }
            available -= read;
        }
    }
    if (total == 0) {
        *error = L"Empty response.";
        return false;
    }
    return true;
}

// Legge una stringa JSON che inizia alla virgoletta `quotePos`.
bool ReadJsonString(const std::string& json, size_t quotePos, std::string* out) {
    out->clear();
    for (size_t i = quotePos + 1; i < json.size(); ++i) {
        const char c = json[i];
        if (c == '\\' && i + 1 < json.size()) {
            const char next = json[++i];
            switch (next) {
                case 'n': out->push_back('\n'); break;
                case 'r': out->push_back('\r'); break;
                case 't': out->push_back('\t'); break;
                case '"': out->push_back('"'); break;
                case '\\': out->push_back('\\'); break;
                case '/': out->push_back('/'); break;
                case 'u':
                    if (i + 4 < json.size()) {
                        i += 4;  // le sequenze \uXXXX sono rare: si saltano
                    }
                    break;
                default: out->push_back(next); break;
            }
            continue;
        }
        if (c == '"') {
            return true;
        }
        out->push_back(c);
    }
    return false;
}

bool JsonFindString(const std::string& json, const std::string& key, std::string* value) {
    const std::string pattern = "\"" + key + "\"";
    const size_t keyPos = json.find(pattern);
    if (keyPos == std::string::npos) {
        return false;
    }
    const size_t colon = json.find(':', keyPos + pattern.size());
    if (colon == std::string::npos) {
        return false;
    }
    const size_t quote = json.find('"', colon + 1);
    if (quote == std::string::npos) {
        return false;
    }
    return ReadJsonString(json, quote, value);
}

std::string ToLower(std::string text) {
    for (char& c : text) {
        if (c >= 'A' && c <= 'Z') {
            c = char(c - 'A' + 'a');
        }
    }
    return text;
}

// Cerca l'asset con l'exe: prima l'app completa (ReCrosshair-win64.exe),
// poi il loader storico (ReCrosshair.exe), poi qualsiasi .exe.
std::string FindExeAssetUrl(const std::string& json) {
    std::string loader;
    std::string fallback;
    size_t pos = 0;
    while ((pos = json.find("\"browser_download_url\"", pos)) != std::string::npos) {
        const size_t colon = json.find(':', pos);
        if (colon == std::string::npos) {
            break;
        }
        const size_t quote = json.find('"', colon + 1);
        if (quote == std::string::npos) {
            break;
        }
        std::string url;
        if (ReadJsonString(json, quote, &url)) {
            const std::string lower = ToLower(url);
            const std::string app = "recrosshair-win64.exe";
            if (lower.size() > app.size() &&
                lower.compare(lower.size() - app.size(), app.size(), app) == 0) {
                return url;
            }
            const std::string legacy = "recrosshair.exe";
            if (loader.empty() && lower.size() > legacy.size() &&
                lower.compare(lower.size() - legacy.size(), legacy.size(), legacy) == 0) {
                loader = url;
            }
            if (fallback.empty() && lower.size() > 4 &&
                lower.compare(lower.size() - 4, 4, ".exe") == 0) {
                fallback = url;
            }
        }
        pos = quote + 1;
    }
    return !loader.empty() ? loader : fallback;
}

// Legge il tag dell'ultima release dal redirect di github.com/releases/latest.
// Non usa l'API: nessun limite di 60 richieste all'ora.
bool LatestTagFromRedirect(std::wstring* version, std::wstring* error) {
    const std::wstring url = ReleasesPageUrl();
    std::wstring host;
    std::wstring path;
    INTERNET_PORT port = 0;
    bool secure = true;
    if (!CrackUrl(url, &host, &path, &port, &secure)) {
        *error = L"Invalid URL.";
        return false;
    }

    Handle session(WinHttpOpen(kUserAgent, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME,
                               WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session.value) {
        *error = L"WinHTTP is not available.";
        return false;
    }
    WinHttpSetTimeouts(session.value, kTimeoutMs, kTimeoutMs, kTimeoutMs * 2, kTimeoutMs * 4);

    Handle connect(WinHttpConnect(session.value, host.c_str(), port, 0));
    if (!connect.value) {
        *error = L"Connection failed: " + Win32ErrorText(GetLastError());
        return false;
    }
    Handle request(WinHttpOpenRequest(connect.value, L"GET", path.c_str(), nullptr,
                                      WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                      secure ? WINHTTP_FLAG_SECURE : 0));
    if (!request.value) {
        *error = L"Request failed: " + Win32ErrorText(GetLastError());
        return false;
    }

    DWORD disable = WINHTTP_DISABLE_REDIRECTS;
    WinHttpSetOption(request.value, WINHTTP_OPTION_DISABLE_FEATURE, &disable, sizeof(disable));
    if (!WinHttpSendRequest(request.value, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA,
                            0, 0, 0)) {
        *error = L"Send failed: " + Win32ErrorText(GetLastError());
        return false;
    }
    if (!WinHttpReceiveResponse(request.value, nullptr)) {
        *error = L"No response from the server: " + Win32ErrorText(GetLastError());
        return false;
    }

    DWORD status = 0;
    DWORD statusSize = sizeof(status);
    if (!WinHttpQueryHeaders(request.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize,
                             WINHTTP_NO_HEADER_INDEX)) {
        *error = L"Invalid response: " + Win32ErrorText(GetLastError());
        return false;
    }
    if (status < 300 || status >= 400) {
        *error = L"No release published (HTTP " + std::to_wstring(status) + L").";
        return false;
    }

    wchar_t location[1024] = {};
    DWORD size = sizeof(location);
    if (!WinHttpQueryHeaders(request.value, WINHTTP_QUERY_LOCATION,
                             WINHTTP_HEADER_NAME_BY_INDEX, location, &size,
                             WINHTTP_NO_HEADER_INDEX)) {
        *error = L"Redirect without address: " + Win32ErrorText(GetLastError());
        return false;
    }

    std::wstring tag(location);
    const std::wstring marker = L"/releases/tag/";
    const size_t markerPos = tag.find(marker);
    if (markerPos == std::wstring::npos) {
        *error = L"Invalid GitHub response.";
        return false;
    }
    tag = tag.substr(markerPos + marker.size());
    const size_t end = tag.find_first_of(L"?#");
    if (end != std::wstring::npos) {
        tag.resize(end);
    }
    if (!tag.empty() && (tag.front() == L'v' || tag.front() == L'V')) {
        tag.erase(0, 1);
    }
    if (tag.empty()) {
        *error = L"Empty release tag.";
        return false;
    }
    *version = tag;
    return true;
}

// Prove l'API (note incluse); se l'API è bloccata o limitata usa il redirect.
bool FetchLatestRelease(ReleaseInfo* info, std::wstring* error) {
    std::string body;
    std::wstring apiError;
    if (HttpTransfer(ApiUrl(), L"application/vnd.github+json", nullptr, &body, kMaxBodyBytes,
                     &apiError)) {
        std::string tag;
        std::string name;
        std::string notes;
        if (!JsonFindString(body, "tag_name", &tag)) {
            *error = L"Invalid GitHub response.";
            return false;
        }
        JsonFindString(body, "name", &name);
        JsonFindString(body, "body", &notes);
        info->version = Utf8ToWide(tag);
        info->name = Utf8ToWide(name);
        info->notes = Utf8ToWide(notes);
        info->url = Utf8ToWide(FindExeAssetUrl(body));
        if (!info->version.empty() &&
            (info->version.front() == L'v' || info->version.front() == L'V')) {
            info->version.erase(0, 1);
        }
        return true;
    }

    std::wstring redirectError;
    if (!LatestTagFromRedirect(&info->version, &redirectError)) {
        *error = apiError;
        return false;
    }
    info->url = LatestDownloadUrl();
    return true;
}

std::vector<int> VersionParts(const std::wstring& text) {
    std::vector<int> parts;
    size_t index = 0;
    if (!text.empty() && (text[0] == L'v' || text[0] == L'V')) {
        index = 1;
    }
    std::wstring current;
    for (; index < text.size(); ++index) {
        const wchar_t c = text[index];
        if (c >= L'0' && c <= L'9') {
            current.push_back(c);
        } else if (c == L'.') {
            parts.push_back(current.empty() ? 0 : _wtoi(current.c_str()));
            current.clear();
        } else {
            break;  // "-beta", "+build": si ignorano
        }
    }
    parts.push_back(current.empty() ? 0 : _wtoi(current.c_str()));
    return parts;
}

void EnsureDirectory(const std::wstring& path) {
    std::wstring current;
    for (const wchar_t c : path) {
        current.push_back(c);
        if (c == L'\\' || c == L'/') {
            CreateDirectoryW(current.c_str(), nullptr);
        }
    }
    CreateDirectoryW(path.c_str(), nullptr);
}

}  // namespace

int CompareVersions(const std::wstring& left, const std::wstring& right) {
    const std::vector<int> a = VersionParts(left);
    const std::vector<int> b = VersionParts(right);
    const size_t count = std::max(a.size(), b.size());
    for (size_t i = 0; i < count; ++i) {
        const int valueA = i < a.size() ? a[i] : 0;
        const int valueB = i < b.size() ? b[i] : 0;
        if (valueA != valueB) {
            return valueA < valueB ? -1 : 1;
        }
    }
    return 0;
}

std::wstring UpdateDirectory() {
    PWSTR localAppData = nullptr;
    std::wstring base;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, nullptr,
                                       &localAppData))) {
        base.assign(localAppData);
    }
    if (localAppData) {
        CoTaskMemFree(localAppData);
    }
    if (base.empty()) {
        wchar_t temp[MAX_PATH] = {};
        if (GetTempPathW(MAX_PATH, temp) > 0) {
            base = temp;
        }
    }
    while (!base.empty() && base.back() == L'\\') {
        base.pop_back();
    }
    return base + L"\\ReCrosshair\\updates";
}

CheckResult CheckLatest(const std::wstring& currentVersion) {
    CheckResult result;
    ReleaseInfo info;
    if (!FetchLatestRelease(&info, &result.error)) {
        return result;
    }
    if (info.url.empty()) {
        info.url = LatestDownloadUrl();
    }
    info.available = CompareVersions(info.version, currentVersion) > 0;
    result.ok = true;
    result.info = info;
    return result;
}

bool DownloadAsset(const std::wstring& url, const std::wstring& targetPath, std::wstring* error) {
    const std::wstring directory = UpdateDirectory();
    EnsureDirectory(directory);

    HANDLE file = CreateFileW(targetPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        *error = L"Unable to create the update file (error " +
                 std::to_wstring(GetLastError()) + L").";
        return false;
    }
    const bool transferred =
        HttpTransfer(url, L"application/octet-stream", file, nullptr, kMaxDownloadBytes, error);
    CloseHandle(file);
    if (!transferred) {
        DeleteFileW(targetPath.c_str());
        return false;
    }

    HANDLE check = CreateFileW(targetPath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                               OPEN_EXISTING, 0, nullptr);
    if (check == INVALID_HANDLE_VALUE) {
        *error = L"The downloaded file cannot be read.";
        return false;
    }
    char signature[2] = {};
    DWORD read = 0;
    const bool valid = ReadFile(check, signature, 2, &read, nullptr) && read == 2 &&
                       signature[0] == 'M' && signature[1] == 'Z';
    CloseHandle(check);
    if (!valid) {
        DeleteFileW(targetPath.c_str());
        *error = L"The downloaded file is not a valid executable.";
        return false;
    }
    return true;
}

bool ApplyUpdateAndRestart(const std::wstring& downloadedExe, std::wstring* error) {
    wchar_t modulePath[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, modulePath, MAX_PATH) == 0) {
        *error = L"App path not found.";
        return false;
    }
    const std::wstring target(modulePath);
    const std::wstring backup = target + L".old";

    DeleteFileW(backup.c_str());
    if (!MoveFileExW(target.c_str(), backup.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        *error = L"Unable to rename ReCrosshair.exe (error " +
                 std::to_wstring(GetLastError()) +
                 L"). If the app is in Program Files, run it as administrator or download the "
                 L"new version from the Releases page.";
        return false;
    }
    if (!CopyFileW(downloadedExe.c_str(), target.c_str(), FALSE)) {
        const DWORD code = GetLastError();
        MoveFileExW(backup.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING);
        *error = L"Unable to copy the new version (error " + std::to_wstring(code) + L").";
        return false;
    }

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    std::wstring command = L"\"" + target + L"\"";
    if (!CreateProcessW(target.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr,
                        nullptr, &startup, &process)) {
        *error = L"New version installed, but it did not start (error " +
                 std::to_wstring(GetLastError()) +
                 L"). Start ReCrosshair.exe manually: the previous version is in "
                 L"ReCrosshair.exe.old.";
        return false;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}

void CleanupPreviousVersion() {
    wchar_t modulePath[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, modulePath, MAX_PATH) > 0) {
        const std::wstring target(modulePath);
        DeleteFileW((target + L".old").c_str());
        DeleteFileW((target + L".new").c_str());
    }

    const std::wstring directory = UpdateDirectory();
    const std::wstring pattern = directory + L"\\ReCrosshair-*.exe";
    WIN32_FIND_DATAW data{};
    HANDLE find = FindFirstFileW(pattern.c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) {
        return;
    }
    do {
        DeleteFileW((directory + L"\\" + data.cFileName).c_str());
    } while (FindNextFileW(find, &data));
    FindClose(find);
}

}  // namespace updater
