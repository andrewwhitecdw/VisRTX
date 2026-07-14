---
name: project-operation-protocol
title: Design the project-level message protocol
label: wayfinder:grilling
status: open
assignee:
blocked-by: [01-frontend-state-mirror.md]
---

## Question

What is the Studio message set — the project-level operations the client sends and the
state/notifications the server returns?

The existing protocol (`RenderSession.hpp` `MessageType`) only covers raw Scene edits,
camera/renderer/time, and frame delivery. With the backend owning ProjectContext, the
protocol needs project-level operations. Blocked by the frontend-state-mirror decision,
which determines what flows back to the client.

Sub-questions to resolve:
- Message inventory: dataset CRUD/import, residency load/unload, shot/rig CRUD and
  bindings, active-shot application, project open/save, color maps.
- Granularity: mirror `ProjectContext`'s API one-to-one, or coarser transactional
  operations (e.g. `ProjectAssetTransaction`-shaped)?
- Encoding: reuse `StructuredMessage`/`DataTree` (same serialization as archives, per
  ADR 0011)?
- Which existing scene-level messages are kept, which are superseded by project-level
  ones, and which are forbidden (client must not bypass the project layer)?
- Notification model: how the server announces project mutations (from the client's own
  request or future other sources) so the mirror stays consistent.

Key code: `apps/interactive/scivisStudio/ProjectContext.h`,
`ProjectAssetTransaction.h`, `apps/interactive/network/RenderSession.hpp`,
`src/tsd/network/messages/`.
