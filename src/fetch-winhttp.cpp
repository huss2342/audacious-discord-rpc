/**
 * @file fetch-winhttp.cpp
 * @brief HTTP fetcher for Audacious Discord RPC using WinHTTP.
 * @license MIT
 */

#include "fetch.hpp"

#include <windows.h>
#include <winerror.h>
#include <winhttp.h>

#include <limits>
#include <memory>
#include <new>
#include <string>

namespace {

class InternetHandle {
   public:
     explicit InternetHandle(HINTERNET handle) : handle(handle) {}
     ~InternetHandle() {
          if (handle) WinHttpCloseHandle(handle);
     }
     InternetHandle(const InternetHandle&) = delete;
     InternetHandle& operator=(const InternetHandle&) = delete;

     HINTERNET get() const { return handle; }
     explicit operator bool() const { return handle != nullptr; }

   private:
     HINTERNET handle;
};

bool wstringify(const std::string& input, std::wstring& output) {
     output.clear();
     if (input.empty()) return true;
     if (input.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()))
          return false;

     const int input_size = static_cast<int>(input.size());
     const int output_size = MultiByteToWideChar(
         CP_UTF8, MB_ERR_INVALID_CHARS, input.data(), input_size, nullptr, 0);
     if (output_size <= 0) return false;

     output.resize(static_cast<std::size_t>(output_size));
     return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, input.data(),
                                input_size, output.data(), output_size)
            == output_size;
}

const std::wstring& user_agent() {
     static const std::wstring value = [] {
          std::wstring converted;
          wstringify(UA, converted);
          return converted;
     }();
     return value;
}

bool is_content_type(const std::string& name) {
     constexpr char expected[] = "content-type";
     if (name.size() != sizeof(expected) - 1) return false;
     for (std::size_t i = 0; i < name.size(); ++i) {
          const unsigned char c = static_cast<unsigned char>(name[i]);
          const char lower = (c >= 'A' && c <= 'Z')
                                 ? static_cast<char>(c - 'A' + 'a')
                                 : static_cast<char>(c);
          if (lower != expected[i]) return false;
     }
     return true;
}

}  // namespace

FetchRes fetch(const std::string& url, const Headers& headers,
               const std::string& method, const std::string& body,
               const std::stop_token& stopper) {
     if (stopper.stop_requested())
          return {.status_exe = ERROR_OPERATION_ABORTED};

     std::wstring wide_url;
     std::wstring wide_method;
     if (!wstringify(url, wide_url) || !wstringify(method, wide_method))
          return {.status_exe = ERROR_NO_UNICODE_TRANSLATION};

     URL_COMPONENTS parts{};
     parts.dwStructSize = sizeof(parts);
     // WinHttpCrackUrl requires writable buffers for the parsed components.
     // A URL cannot contain a component longer than the complete URL.
     std::wstring host_buffer(wide_url.size() + 1, L'\0');
     std::wstring path_buffer(wide_url.size() + 1, L'\0');
     std::wstring extra_buffer(wide_url.size() + 1, L'\0');
     parts.lpszHostName = host_buffer.data();
     parts.dwHostNameLength = static_cast<DWORD>(host_buffer.size());
     parts.lpszUrlPath = path_buffer.data();
     parts.dwUrlPathLength = static_cast<DWORD>(path_buffer.size());
     parts.lpszExtraInfo = extra_buffer.data();
     parts.dwExtraInfoLength = static_cast<DWORD>(extra_buffer.size());
     if (!WinHttpCrackUrl(wide_url.c_str(), 0, 0, &parts))
          return {.status_exe = GetLastError()};
     if (parts.nScheme != INTERNET_SCHEME_HTTP
         && parts.nScheme != INTERNET_SCHEME_HTTPS)
          return {.status_exe = ERROR_WINHTTP_UNRECOGNIZED_SCHEME};

     const std::wstring host(host_buffer.data(), parts.dwHostNameLength);
     std::wstring path = parts.dwUrlPathLength
                             ? std::wstring(path_buffer.data(),
                                            parts.dwUrlPathLength)
                             : L"/";
     if (parts.dwExtraInfoLength)
          path.append(extra_buffer.data(), parts.dwExtraInfoLength);

     InternetHandle session(WinHttpOpen(
         user_agent().c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
         WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
     if (!session) return {.status_exe = GetLastError()};

     constexpr DWORD timeout = static_cast<DWORD>(FETCH_TIMEO);
     if (!WinHttpSetTimeouts(session.get(), timeout, timeout, timeout, timeout))
          return {.status_exe = GetLastError()};

     InternetHandle connection(
         WinHttpConnect(session.get(), host.c_str(), parts.nPort, 0));
     if (!connection) return {.status_exe = GetLastError()};

     const DWORD request_flags = (parts.nScheme == INTERNET_SCHEME_HTTPS)
                                     ? WINHTTP_FLAG_SECURE
                                     : 0;
     InternetHandle request(WinHttpOpenRequest(
         connection.get(), wide_method.c_str(), path.c_str(), nullptr,
         WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, request_flags));
     if (!request) return {.status_exe = GetLastError()};

     std::wstring header_block;
     bool has_content_type = false;
     for (const auto& [name, value] : headers) {
          std::wstring wide_header;
          if (!wstringify(name + ": " + value, wide_header))
               return {.status_exe = ERROR_NO_UNICODE_TRANSLATION};
          header_block += wide_header;
          header_block += L"\r\n";
          has_content_type = has_content_type || is_content_type(name);
     }
     if (!has_content_type && (method == "POST" || method == "PUT"))
          header_block += L"Content-Type: application/x-www-form-urlencoded\r\n";

     if (body.size() > std::numeric_limits<DWORD>::max()
         || header_block.size() > std::numeric_limits<DWORD>::max())
          return {.status_exe = ERROR_FILE_TOO_LARGE};

     const DWORD body_size = static_cast<DWORD>(body.size());
     const DWORD header_size = static_cast<DWORD>(header_block.size());
     const LPCWSTR header_data = header_block.empty()
                                     ? WINHTTP_NO_ADDITIONAL_HEADERS
                                     : header_block.c_str();
     const LPVOID body_data = body.empty()
                                  ? WINHTTP_NO_REQUEST_DATA
                                  : const_cast<char*>(body.data());
     if (!WinHttpSendRequest(request.get(), header_data, header_size, body_data,
                             body_size, body_size, 0))
          return {.status_exe = GetLastError()};
     if (!WinHttpReceiveResponse(request.get(), nullptr))
          return {.status_exe = GetLastError()};

     std::string data;
     for (;;) {
          if (stopper.stop_requested())
               return {.status_exe = ERROR_OPERATION_ABORTED};

          DWORD available = 0;
          if (!WinHttpQueryDataAvailable(request.get(), &available))
               return {.status_exe = GetLastError()};
          if (available == 0) break;
          if (available > FETCH_MAX_RESPONSE_BYTES - data.size())
               return {.status_exe = ERROR_FILE_TOO_LARGE};

          std::unique_ptr<char[]> buffer(new (std::nothrow) char[available]);
          if (!buffer) return {.status_exe = ERROR_NOT_ENOUGH_MEMORY};

          DWORD bytes_read = 0;
          if (!WinHttpReadData(request.get(), buffer.get(), available,
                               &bytes_read))
               return {.status_exe = GetLastError()};
          if (bytes_read == 0) break;
          if (bytes_read > FETCH_MAX_RESPONSE_BYTES - data.size())
               return {.status_exe = ERROR_FILE_TOO_LARGE};
          try {
               data.append(buffer.get(), bytes_read);
          } catch (const std::bad_alloc&) {
               return {.status_exe = ERROR_NOT_ENOUGH_MEMORY};
          }
     }

     DWORD status = 0;
     DWORD status_size = sizeof(status);
     if (!WinHttpQueryHeaders(request.get(),
                              WINHTTP_QUERY_STATUS_CODE
                                  | WINHTTP_QUERY_FLAG_NUMBER,
                              WINHTTP_HEADER_NAME_BY_INDEX, &status,
                              &status_size, WINHTTP_NO_HEADER_INDEX))
          return {.status_exe = GetLastError()};

     return {.status_http = status, .status_exe = 0, .data = std::move(data)};
}
