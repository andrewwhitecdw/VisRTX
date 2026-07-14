---
name: frontend-state-mirror
title: Decide what scene/project state the frontend mirrors
label: wayfinder:grilling
status: open
assignee:
blocked-by: []
---

## Question

With the backend owning ProjectContext and the Scene, what state does the frontend hold
locally so its editors can function, and how is it kept in sync?

Studio's windows (stock `LayerTree`, `ObjectEditor`, `TransferFunctionEditor` plus
studio-specific `DatasetEditor`, `ShotEditor`, `CameraRigEditor`, `LightRigEditor`,
`ProjectWindow`) currently mutate a local `tsd::scene::Scene` and `ProjectContext`
directly. The existing network example keeps a *full mirrored Scene* on the client
(bootstrap via `TransferScene`, then incremental edits through `NetworkUpdateDelegate`)
— but Studio adds project-level state (Project/Dataset/Shot/Rig, residency, dirty
tracking) with no network representation.

Sub-questions to resolve:
- Full Scene mirror on the client (as today's example) vs. a trimmed/metadata-only
  mirror (e.g. no large arrays — `TransferArrayData` only on demand)?
- Is there a mirrored read-only Project model on the client, and what is its shape?
- Which direction is authoritative for each piece of state, and how are conflicts /
  echoes avoided (client edit → server apply → broadcast back)?
- Do the stock editor windows keep working unmodified against the mirror, or do some
  need remote-aware variants?

Key code: `apps/interactive/network/client/NetworkUpdateDelegate.{hpp,cpp}`,
`src/tsd/scene/UpdateDelegate.hpp` (`MultiUpdateDelegate`),
`apps/interactive/scivisStudio/ProjectContext.h`, ADR 0010.
