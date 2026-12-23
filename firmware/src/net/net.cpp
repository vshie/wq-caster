#include "net.h"

#include <Arduino.h>
#include <DNSServer.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_http_server.h>

#include <atomic>

#include "page_data.h"

namespace net {

const char* const kAddress = "192.168.4.1";

namespace {

constexpr int kMaxBody = 4096;
constexpr int kChunk = 32768;
constexpr uint32_t kRenameDelayMs = 1500;  // lets the reply to a new name get out

core::ApiHost* g_host;
std::function<bool()> g_wanted;
std::atomic<bool> g_up{false};
httpd_handle_t g_server = nullptr;
DNSServer g_dns;
char* g_chunk = nullptr;  // only the server's single task uses it

std::string header(httpd_req_t* r, const char* name) {
  const size_t n = httpd_req_get_hdr_value_len(r, name);
  if (!n) return "";
  std::string v(n + 1, '\0');
  if (httpd_req_get_hdr_value_str(r, name, v.data(), v.size()) != ESP_OK) return "";
  v.resize(n);
  return v;
}

const char* statusLine(int code) {
  switch (code) {
    case 200: return "200 OK";
    case 206: return "206 Partial Content";
    case 400: return "400 Bad Request";
    case 404: return "404 Not Found";
    case 405: return "405 Method Not Allowed";
    case 413: return "413 Content Too Large";
    case 415: return "415 Unsupported Media Type";
    case 416: return "416 Range Not Satisfiable";
    case 421: return "421 Misdirected Request";
    case 503: return "503 Service Unavailable";
    case 507: return "507 Insufficient Storage";
    default: return "500 Internal Server Error";
  }
}

esp_err_t sendJson(httpd_req_t* r, int code, const std::string& body) {
  httpd_resp_set_status(r, statusLine(code));
  httpd_resp_set_type(r, "application/json");
  httpd_resp_set_hdr(r, "Cache-Control", "no-store");
  return httpd_resp_send(r, body.data(), body.size());
}

// Reads part of a file. It is opened afresh each time, so the card is never held
// while waiting for a slow phone, and pulling it out leaves nothing dangling.
int readPart(const std::string& path, int64_t at, char* out, int n) {
  int got = -1;
  if (g_host->lockStore()) {
    if (FILE* f = fopen(path.c_str(), "rb")) {
      if (fseek(f, static_cast<long>(at), SEEK_SET) == 0) got = fread(out, 1, n, f);
      fclose(f);
    }
  }
  g_host->unlockStore();
  return got;
}

int64_t fileSize(const std::string& path) {
  int64_t size = -1;
  if (g_host->lockStore()) {
    if (FILE* f = fopen(path.c_str(), "rb")) {
      if (fseek(f, 0, SEEK_END) == 0) size = ftell(f);
      fclose(f);
    }
  }
  g_host->unlockStore();
  return size;
}

bool sendAll(httpd_req_t* r, const char* data, int n) {
  while (n > 0) {
    const int sent = httpd_send(r, data, n);
    if (sent <= 0) return false;
    data += sent;
    n -= sent;
  }
  return true;
}

// Written straight to the socket: the server's own helper cannot send a
// Content-Length with a file larger than memory, and browsers need it to show
// progress and to notice a download that was cut short.
esp_err_t sendFile(httpd_req_t* r, const core::ApiResponse& a) {
  const int64_t size = fileSize(a.filePath);
  if (size < 0) return sendJson(r, 500, R"({"error":"read_failed","message":"The file could not be read"})");
  int64_t first = 0, last = size - 1;
  bool satisfiable = true;
  const bool part = core::parseRange(header(r, "Range"), size, first, last, satisfiable);
  std::string h = std::string("HTTP/1.1 ") + statusLine(!satisfiable ? 416 : part ? 206 : 200) + "\r\n";
  if (!satisfiable) {
    first = 0;
    last = -1;
    h += "Content-Range: bytes */" + std::to_string(size) + "\r\n";
  } else if (part) {
    h += "Content-Range: bytes " + std::to_string(first) + "-" + std::to_string(last) + "/" +
         std::to_string(size) + "\r\n";
  }
  h += "Content-Type: text/csv\r\nAccept-Ranges: bytes\r\nCache-Control: no-store\r\n"
       "Content-Disposition: attachment; filename=\"" + a.downloadName + "\"\r\n"
       "Content-Length: " + std::to_string(last - first + 1) + "\r\n\r\n";
  if (!sendAll(r, h.data(), h.size())) return ESP_FAIL;
  for (int64_t at = first; at <= last;) {
    if (!g_wanted()) return ESP_FAIL;  // a cast has started
    const int n = readPart(a.filePath, at, g_chunk, std::min<int64_t>(kChunk, last - at + 1));
    if (n <= 0 || !sendAll(r, g_chunk, n)) return ESP_FAIL;
    at += n;
  }
  return ESP_OK;
}

esp_err_t handle(httpd_req_t* r) {
  core::ApiRequest q;
  const std::string uri = r->uri;
  const size_t mark = uri.find('?');
  q.path = uri.substr(0, mark);
  if (mark != std::string::npos) q.query = uri.substr(mark + 1);
  const bool api = q.path.rfind("/api/", 0) == 0;

  // Every name resolves to the caster, so phones asking for any other site land
  // here and are sent to the page. API calls must use the address itself: a page
  // from elsewhere could otherwise reach the API under its own name.
  std::string host = header(r, "Host");
  if (host.size() > 3 && host.compare(host.size() - 3, 3, ":80") == 0) host.resize(host.size() - 3);
  const bool ours = host.empty() || host == kAddress;
  if (api && !ours) {
    return sendJson(r, 421, R"({"error":"wrong_host","message":"Use http://192.168.4.1"})");
  }
  if (!api) {
    if (ours && q.path == "/" && r->method == HTTP_GET) {
      httpd_resp_set_type(r, "text/html; charset=utf-8");
      httpd_resp_set_hdr(r, "Content-Encoding", "gzip");
      httpd_resp_set_hdr(r, "Cache-Control", "no-store");
      return httpd_resp_send(r, reinterpret_cast<const char*>(kPageGz), sizeof(kPageGz));
    }
    httpd_resp_set_status(r, "302 Found");
    httpd_resp_set_hdr(r, "Location", "http://192.168.4.1/");
    httpd_resp_set_hdr(r, "Cache-Control", "no-store");
    // iOS ignores a redirect without a body.
    return httpd_resp_sendstr(r, "WQ Caster");
  }

  q.method = http_method_str(static_cast<http_method>(r->method));
  q.contentType = header(r, "Content-Type");
  if (r->content_len > kMaxBody) {
    sendJson(r, 413, R"({"error":"too_large","message":"The request is too large"})");
    return ESP_FAIL;  // closes the connection rather than reading the rest
  }
  q.body.resize(r->content_len);
  for (size_t got = 0; got < q.body.size();) {
    const int n = httpd_req_recv(r, q.body.data() + got, q.body.size() - got);
    if (n <= 0) return ESP_FAIL;
    got += n;
  }
  const core::ApiResponse a = core::handleApi(*g_host, q);
  return a.filePath.empty() ? sendJson(r, a.status, a.body) : sendFile(r, a);
}

bool startServer() {
  httpd_config_t c = HTTPD_DEFAULT_CONFIG();
  c.stack_size = 12288;
  c.task_priority = 3;  // below the card writer
  c.core_id = 0;
  c.max_open_sockets = 9;
  c.max_req_hdr_len = 4096;  // phones may send long cookies for the sites they check
  c.lru_purge_enable = true;
  c.uri_match_fn = httpd_uri_match_wildcard;
  if (httpd_start(&g_server, &c) != ESP_OK) {
    g_server = nullptr;
    return false;
  }
  for (httpd_method_t m : {HTTP_GET, HTTP_POST, HTTP_PUT, HTTP_DELETE}) {
    const httpd_uri_t u = {.uri = "/*", .method = m, .handler = handle, .user_ctx = nullptr};
    httpd_register_uri_handler(g_server, &u);
  }
  return true;
}

void stop() {
  g_up = false;
  g_dns.stop();
  if (g_server) httpd_stop(g_server);  // waits for the current request to end
  g_server = nullptr;
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
}

bool start(const std::string& ssid) {
  const IPAddress ip(192, 168, 4, 1);
  WiFi.persistent(false);
  if (!WiFi.mode(WIFI_AP) || !WiFi.softAPConfig(ip, ip, IPAddress(255, 255, 255, 0)) ||
      !WiFi.softAP(ssid.c_str(), nullptr, 1, 0, 4) || !startServer()) {
    stop();
    return false;
  }
  g_dns.start(53, "*", ip);
  g_up = true;
  return true;
}

void netTask(void*) {
  std::string ssid;
  uint32_t lastTry = 0, renamedAt = 0;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(200));
    const bool want = g_wanted();
    if (g_up && !want) {
      stop();
    } else if (!g_up && want && (!lastTry || millis() - lastTry > 5000)) {
      ssid = g_host->status().ssid;
      lastTry = start(ssid) ? 0 : max<uint32_t>(1, millis());
      renamedAt = 0;
    } else if (g_up) {
      if (g_host->status().ssid == ssid) renamedAt = 0;
      else if (!renamedAt) renamedAt = max<uint32_t>(1, millis());
      else if (millis() - renamedAt > kRenameDelayMs) stop();  // starts again with the new name
    }
  }
}

}  // namespace

bool up() { return g_up; }

void begin(core::ApiHost& host, std::function<bool()> wanted) {
  g_host = &host;
  g_wanted = std::move(wanted);
  g_chunk = static_cast<char*>(heap_caps_malloc(kChunk, MALLOC_CAP_SPIRAM));
  if (g_chunk) xTaskCreatePinnedToCore(netTask, "net", 8192, nullptr, 2, nullptr, 0);
}

}  // namespace net
