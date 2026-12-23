#!/usr/bin/env bash
# Linux / WSL. Run the production TCP client against a loopback socket only.
set -eu
src="$(cd "$(dirname "$0")/../../third_party/cspot/cspot" && pwd)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
cat > "$tmp/BellLogger.h" <<'EOF'
#pragma once
namespace bell {
struct TestLogger {
  template<typename... T> void debug(T...) {}
  template<typename... T> void error(T...) {}
  template<typename... T> void info(T...) {}
};
inline TestLogger logger;
inline TestLogger* bellGlobalLogger = &logger;
}
EOF
cat > "$tmp/test.cpp" <<'EOF'
#include "PlainConnection.h"
#include <netinet/in.h>
#include <unistd.h>
#include <cassert>
#include <filesystem>
#include <string>

int sockets() {
  int n = 0;
  for ([[maybe_unused]] const auto& entry : std::filesystem::directory_iterator("/proc/self/fd"))
    ++n;
  return n;
}
int main() {
  cspot::PlainConnection client;
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  assert(fd >= 0);
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  socklen_t len = sizeof(addr);
  assert(bind(fd, reinterpret_cast<sockaddr*>(&addr), len) == 0);
  assert(getsockname(fd, reinterpret_cast<sockaddr*>(&addr), &len) == 0);
  auto target = "127.0.0.1:" + std::to_string(ntohs(addr.sin_port));
  int initial = sockets();
  assert(!client.tryConnect(""));
  assert(!client.tryConnect("127.0.0.1"));
  assert(!client.tryConnect("127.0.0.1:"));
  assert(!client.tryConnect("127.0.0.1:invalid-test-service"));
  // A bound socket without listen() refuses connections.
  for (int i = 0; i < 100; ++i) assert(!client.tryConnect(target));
  assert(sockets() == initial);
  assert(listen(fd, 1) == 0);
  assert(client.tryConnect(target));
  client.close();
  assert(sockets() == initial);
  close(fd);
}
EOF
c++ -std=c++17 -Wall -I"$tmp" -I"$src/include" "$src/src/PlainConnection.cpp" "$tmp/test.cpp" -o "$tmp/test"
"$tmp/test"
echo 'PASS Spotify connection refusal, descriptor cleanup and successful reconnect'
