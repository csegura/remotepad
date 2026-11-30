# TODO

## v2 - Internet relay (Cloudflare Workers Free + SQLite Durable Objects)
Plan: ~/.claude/plans/some-times-client-and-nested-ullman.md

- [x] Verify Cloudflare Free plan limits: 100k requests/day, 20:1 incoming WS ratio, 13k GB-s/day, 32 MiB max WS message (since 2025-10-25), SQLite DO only
- [x] Relay repository (../remotepad-relay): Worker + Room Durable Object + tests (7 passing); not deployed yet
- [x] Client: protocol-aware wss URL, room/secret from URL fragment, drawmove batching, heartbeat, host_offline UI (host_offline UI and heartbeat still pending)
- [x] Server: accept batched drawmove (event drawmovebatch) in handleMessage
- [x] Reply sink interface (ClientChannel, message_handler)
- [ ] Host: RelayClient (outbound TLS WebSocket) with IXWebSocket v13.0.0 + mbedTLS 3.6.8 via FetchContent
  - Prototype OK on Linux: wss connects, expired certificate is rejected
  - mbedTLS has no system CA store: caFile=SYSTEM fails, so a PEM CA bundle must be embedded (vendor curl cacert.pem in third_party/, refresh it from time to time)
  - FetchContent needs EXCLUDE_FROM_ALL, CMAKE_SKIP_INSTALL_RULES=ON, USE_ZLIB=OFF, MBEDTLS_FOUND preset + IXWEBSOCKET_USE_MBED_TLS_MIN_VERSION_3
  - Makefile (Linux) does not use CMake: decide how it gets IXWebSocket + mbedTLS (deps/ clone vs CMake for the Linux build)
- [ ] GUI/CLI: relay option, room id + secret, QR with relay URL, strings ES/EN
- [ ] Image size check against the WS message limit (JPEG/WebP or downscale if needed)
- [ ] Docs: readme section, HISTORY.md
- [ ] Test across two networks
