# TODO

## v2 - Internet relay (Cloudflare Workers Free + SQLite Durable Objects)
Plan: ~/.claude/plans/some-times-client-and-nested-ullman.md

- [ ] Verify Cloudflare Free plan limits (requests/day, WS message ratio and size, duration)
- [ ] Relay repository: Worker + Room Durable Object + tests
- [ ] Client: protocol-aware wss URL, room/secret from URL fragment, drawmove batching, heartbeat, host_offline UI
- [ ] Server: accept batched drawmove in handleMessage
- [ ] Host: RelayClient (outbound TLS WebSocket) and reply sink interface
- [ ] GUI/CLI: relay option, room id + secret, QR with relay URL, strings ES/EN
- [ ] Image size check against the WS message limit (JPEG/WebP or downscale if needed)
- [ ] Docs: readme section, HISTORY.md
- [ ] Test across two networks
