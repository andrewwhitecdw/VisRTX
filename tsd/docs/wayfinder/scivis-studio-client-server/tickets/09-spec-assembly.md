---
name: spec-assembly
title: Assemble the design spec and ADRs
label: wayfinder:task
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
    07-app-and-library-structure.md,
    08-deferred-modes-fit-check.md,
  ]
---

## Question

Consolidate every closed ticket's resolution into the destination artifacts:

- A design doc (e.g. `docs/scivis-studio-client-server.md`) covering architecture,
  protocol, state sync, file access, frame delivery, the staged implementation plan,
  and the deferred-modes fit sketch from the fit-check ticket.
- ADRs in `docs/adr/` (continuing the 00NN numbering) for the load-bearing decisions —
  at minimum backend-owns-project, the state-mirror model, and the protocol design;
  split per decision as `/domain-modeling` guidance dictates.
- A staged implementation plan whose milestones are safe, independently landable steps
  (library extraction first, protocol next, apps last — exact staging comes from the
  app-structure ticket's resolution).

This is AFK task work — nothing left to decide; if a real gap surfaces while writing,
that's a new ticket, not a silent decision. Resolving this ticket closes the map.
