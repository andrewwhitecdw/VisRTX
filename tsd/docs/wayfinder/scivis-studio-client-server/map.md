---
name: scivis-studio-client-server
title: SciVis Studio client-server split
label: wayfinder:map
status: open
---

# SciVis Studio client-server split

## Destination

A locked design spec — a design doc plus ADRs in `docs/adr/` — for splitting SciVis Studio
(`apps/interactive/scivisStudio`) into a headless **backend server** that owns the
`ProjectContext`, the `tsd::scene::Scene`, and all ANARI rendering, and a **UI frontend
client**. The spec resolves the network protocol, state synchronization, file access,
frame delivery, and a staged implementation plan. It must not preclude a future
MPI-distributed server or a local-loopback mode (local app = frontend + local server),
and ends with a short "how these fit later" sketch. Implementation happens after this
map, outside it.

## Notes

- **Tracker conventions (local markdown):** tickets live in `tickets/` beside this file.
  Each ticket's frontmatter carries `label: wayfinder:<type>`, `status: open|closed`,
  `assignee:` (a non-empty assignee on an open ticket IS the claim), and `blocked-by:`
  (list of ticket file names — the blocking convention, since there is no native
  tracker). The **frontier** = open tickets with empty `assignee` whose `blocked-by`
  entries are all `status: closed`. Resolutions are appended to the ticket body under
  `## Resolution`, then `status: closed`.
- **Standing constraints (decided while charting, 2026-07-13):**
  - The **backend owns project logic** — ProjectContext (Project/Dataset/Shot/Rig CRUD,
    residency, persistence) moves server-side; the frontend is a thin UI.
  - Build on the existing `src/tsd/network` transport (Boost.Asio, `StructuredMessage`
    over `DataTree`) and the `RenderServer` / `NetworkUpdateDelegate` machinery from
    `apps/interactive/network`, defining a **new Studio message set** rather than
    reinventing transport.
  - Deferred modes (MPI-distributed server per `mpiServer`'s rank-0 gateway pattern;
    local-loopback) must be checked against every decision but are not designed here.
- **Skills:** use `/grilling` and `/domain-modeling` for decision tickets. Studio
  ubiquitous language is in `apps/interactive/scivisStudio/CONTEXT.md`; bounded contexts
  in `CONTEXT-MAP.md`; serialization vocabulary in `src/tsd/io/CONTEXT.md` and ADRs
  0010–0012.

## Decisions so far

<!-- one line per closed ticket: gist + link -->

## Not yet specified

- Animation/timeline sync semantics — who advances time during playback, how the
  AnimationManager and file-animation frames behave across the wire. Sharpens after
  the frontend-state-mirror and project-protocol decisions.
- Interactive picking, outline/AOV passes, and transfer-function editing over the wire —
  today these are local `ImagePipeline` passes in the Viewport; unclear what moves
  server-side. Hangs on the frontend-state-mirror decision.
- Error handling & robustness — server crash/restart, partial state, long-running
  import feedback. Hangs on the transport/session decision.
- Security/authentication for remote connections — may reduce to "trusted network only"
  for v1; revisit once the session model is decided.
- Multi-client / collaboration — possibly out of scope entirely; decide when the
  transport & session ticket resolves.

## Out of scope

- Detailed design of the MPI-distributed server (only the fit-check sketch is in scope).
- Detailed design of the local-loopback mode (only the fit-check sketch is in scope).
- Implementation of the split itself — this map ends at a locked spec.
