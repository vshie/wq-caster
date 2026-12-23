// Serves the real page and API from this computer, with pretend casts, at
// http://127.0.0.1:8080. For checking the page in a browser. One request at a time.
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>

#include "fake_host.h"

int main(int argc, char** argv) {
  using namespace core;
  FakeHost host;
  host.addCast(41, 1, "old", 95000, 6.2f);
  host.addCast(42, 1, "now", 200000, 12.4f);
  host.addCast(42, 2, "now", 700000, 20.1f);
  const std::string pagePath = argc > 1 ? argv[1] : "web/index.html";

  const int server = socket(AF_INET, SOCK_STREAM, 0);
  const int yes = 1;
  setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(8080);
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (bind(server, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) || listen(server, 16)) return 1;
  for (;;) {
    const int c = accept(server, nullptr, nullptr);
    std::string in;
    char b[4096];
    size_t head = std::string::npos, need = 0;
    const auto header = [&](std::string name) {
      std::string lower = in.substr(0, head);
      std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
      const size_t at = lower.find("\r\n" + name + ": ");
      if (at == std::string::npos) return std::string();
      const size_t from = at + name.size() + 4;
      return in.substr(from, in.find("\r\n", from) - from);
    };
    while (head == std::string::npos || in.size() < head + 4 + need) {
      const ssize_t n = read(c, b, sizeof(b));
      if (n <= 0) break;
      in.append(b, n);
      if (head == std::string::npos && (head = in.find("\r\n\r\n")) != std::string::npos)
        need = std::atoi(header("content-length").c_str());
    }
    if (head == std::string::npos) { close(c); continue; }
    ApiRequest q;
    const size_t s1 = in.find(' '), s2 = in.find(' ', s1 + 1);
    q.method = in.substr(0, s1);
    const std::string url = in.substr(s1 + 1, s2 - s1 - 1);
    q.path = url.substr(0, url.find('?'));
    if (url.find('?') != std::string::npos) q.query = url.substr(url.find('?') + 1);
    q.contentType = header("content-type");
    q.body = in.substr(head + 4);
    ApiResponse r;
    std::string type = "application/json", extra;
    if (q.path == "/") {
      readFile(pagePath, r.body);
      type = "text/html; charset=utf-8";
    } else {
      r = handleApi(host, q);
      if (!r.filePath.empty()) {
        readFile(r.filePath, r.body);
        type = "text/csv";
        extra = "Content-Disposition: attachment; filename=\"" + r.downloadName + "\"\r\n";
      }
    }
    const std::string out = "HTTP/1.1 " + std::to_string(r.status) + " X\r\nContent-Type: " + type +
                            "\r\nContent-Length: " + std::to_string(r.body.size()) +
                            "\r\nConnection: close\r\n" + extra + "\r\n" + r.body;
    for (size_t sent = 0; sent < out.size();) {
      const ssize_t n = write(c, out.data() + sent, out.size() - sent);
      if (n <= 0) break;
      sent += n;
    }
    close(c);
  }
}
