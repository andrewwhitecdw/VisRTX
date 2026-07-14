---
name: transport-and-session-model
title: Decide transport, session, and server lifecycle model
label: wayfinder:grilling
status: open
assignee:
blocked-by: []
---

## Question

What are the transport, session, and server lifecycle semantics for the Studio
client/server pair?

The existing `tsd_network` layer (Boost.Asio TCP, `{uint8 type, uint32 length}` framed
messages, `StructuredMessage` over `DataTree`, default port 12345) supports exactly one
client per server with no reconnect story. The standing constraint is to build on this
transport — this ticket decides what session semantics sit on top.

Sub-questions to resolve:
- Single client per server confirmed for v1? Is multi-client ruled out of scope or left
  as fog?
- Connect/disconnect/reconnect semantics — can a client reattach to a running server
  and recover state (re-bootstrap from the server's authoritative Project/Scene)?
- Server lifecycle: who launches the server, how is it configured (port, ANARI library,
  project to open), does it outlive the client?
- Protocol versioning / handshake so client and server can reject mismatches.
- Does the deferred local-loopback mode constrain anything here (e.g. same-process
  shortcut vs. always-a-socket)?

Key code: `src/tsd/network/`, `apps/interactive/network/RenderSession.hpp`,
`apps/interactive/network/server/RenderServer.*`, `mpiServer/DistributedRenderServer.hpp`
(rank-0 gateway pattern that must not be precluded).
