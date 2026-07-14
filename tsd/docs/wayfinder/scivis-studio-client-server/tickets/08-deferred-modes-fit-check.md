---
name: deferred-modes-fit-check
title: Check decisions against MPI and local-loopback modes
label: wayfinder:grilling
status: open
assignee:
blocked-by:
  [
    01-frontend-state-mirror.md,
    02-file-and-data-access-model.md,
    03-transport-and-session-model.md,
    04-frame-delivery.md,
    05-project-operation-protocol.md,
    06-offline-shot-rendering.md,
  ]
---

## Question

Walk every locked decision against the two deferred modes and write the "how these fit
later" sketch the spec must end with:

- **MPI-distributed server** — rank 0 as network gateway (per
  `apps/interactive/network/mpiServer`), control state replicated via
  `ReplicatedObject`/`MPI_Bcast`, scene ops routed per rank. Does anything in the
  protocol, project-ownership, file-access, or frame-delivery decisions assume a
  single-rank server in a way that would need rework?
- **Local-loopback mode** — the local SciVis Studio app implemented as the frontend
  connecting to a local server. Does anything assume remoteness (file paths, latency,
  separate processes) that makes loopback awkward, and is the intended endgame
  same-process, child-process, or user-launched?

Output: a fit-sketch section (becomes part of the spec) plus, if a decision fails the
check, reopen or amend the offending ticket before this one closes.
