# TSD Improvement Candidates

This document combines the previous `IMPROVE_ARCHITECTURE_IDEAS.md` and
`IMPROVE_DESIGN.md` notes into one coherent list of candidate improvements for
the TSD project.

These are not accepted designs yet. Each item should be explored before
implementation.

## Notes

- No `CONTEXT.md` or ADR directory was found under `tsd/` during the original
  architecture pass.
- Domain vocabulary follows the repository's existing language: `Scene`,
  `Layer`, `RenderIndex`, `ImagePipeline`, camera path, ANARI device, and
  offline render sequence.
- Architectural vocabulary follows the original pass: module, interface,
  implementation, seam, adapter, leverage, and locality.

## 1. Deepen Render Workflows Into Render Sessions And Pipeline Recipes

**Files**

- `src/tsd/app/renderAnimationSequence.cpp`
- `src/tsd/rendering/pipeline/ImagePipeline.h`
- `src/tsd/ui/imgui/windows/CameraPoses.cpp`
- `src/tsd/ui/imgui/windows/Viewport.cpp`
- `src/tsd/ui/imgui/windows/MultiDeviceViewport.cpp`
- `apps/tools/tsdRender.cpp`
- `apps/interactive/network/server/RenderServer.cpp`
- `apps/interactive/network/mpiServer/DistributedRenderServer.cpp`
- `src/tsd/app/ANARIDeviceManager.*`

**Problem**

Many adapters repeat the same render setup and teardown lifecycle:

- load an ANARI device
- acquire a `RenderIndex`
- create a camera
- create a renderer
- wire an `ImagePipeline`
- enable AOV channels
- assemble pass sequences
- keep raw pass pointers for later state sync
- release everything in the correct order

The `ImagePipeline` module is useful, but high-level rendering workflows still
live in callers. Viewports, offline rendering, animation sequence rendering,
multi-device rendering, and network rendering all need overlapping setup
knowledge.

**Solution**

Introduce a deeper render workflow module centered on render-session ownership
and named pipeline recipes.

The render-session side should own the lifecycle of:

- ANARI device
- `RenderIndex`
- renderer
- camera
- `ImagePipeline`

The recipe side should capture known pass configurations for:

- interactive viewport rendering
- offline rendering
- remote frame display
- multi-device rendering
- animation sequence rendering

Keep custom pass assembly available for experiments, but route common workflows
through the deeper module.

**Benefits**

- Render lifecycle bugs move into one place.
- Callers learn a smaller interface.
- Repeated pass ordering, required buffers, AOV selection, output passes, and
  timing behavior become easier to reuse.
- Lifecycle and pipeline composition can be tested directly without booting a
  whole viewer.

## 2. Deepen `Context` From Public Data Bag Into Workflow Modules

**Files**

- `src/tsd/app/Context.h`
- `src/tsd/app/Context.cpp`
- `src/tsd/ui/imgui/windows/LayerTree.cpp`
- `src/tsd/ui/imgui/windows/Viewport.cpp`
- `src/tsd/ui/imgui/windows/CameraPoses.cpp`
- `src/tsd/ui/imgui/windows/BaseViewport.cpp`
- `src/tsd/ui/imgui/windows/DatabaseEditor.cpp`
- `src/tsd/ui/imgui/windows/ObjectEditor.cpp`
- `src/tsd/ui/imgui/modals/AppSettingsDialog.cpp`

**Problem**

`Context` exposes most of its implementation directly through nested public
state:

- `commandLine`
- `tsd`
- `anari`
- `view`
- `offline`

Many adapters reach through this seam and mutate nested state directly. That
makes the interface shallow and spreads invariants across UI code.

**Solution**

Keep `Context` as a composition module, but move behavior behind deeper modules
aligned with existing workflows:

- selection
- camera poses and camera paths
- offline render settings and offline render sequences
- scene loading and import state

Let UI windows act as adapters over those workflow modules rather than over raw
nested state.

**Benefits**

- Selection and camera-path rules stop leaking across windows.
- Callers no longer need to learn the full application state layout.
- Headless tests can target workflow interfaces directly.

## 3. Deepen ANARI Object-Type Dispatch Into An Object-Kind Module

**Files**

- `src/tsd/scene/Scene.cpp`
- `src/tsd/scene/Object.cpp`
- `src/tsd/scene/AnariHandleCache.cpp`
- `src/tsd/io/serialization/serialization_datatree.cpp`

**Problem**

The same ANARI object-type switch matrix appears in multiple implementations:

- object creation
- object lookup
- object removal
- object counting
- clone destination selection
- handle caching
- serialization

A change to object-kind handling currently requires edits across several
modules.

**Solution**

Introduce a deep internal module that owns type-to-pool knowledge and common
traversal logic across object kinds. Make `Scene`, `AnariHandleCache`, and
serialization use that module rather than carrying their own switch matrices.

**Benefits**

- Object-kind behavior is updated in one place.
- Shared logic pays back across cleanup, cloning, serialization, and handle
  caching.
- One test surface can verify the object-kind matrix more completely.

## 4. Deepen Scene Mutation Signaling Into Scene-Change Interfaces

**Files**

- `src/tsd/scene/UpdateDelegate.hpp`
- `src/tsd/scene/UpdateDelegate.cpp`
- `src/tsd/scene/Scene.cpp`
- `src/tsd/scene/Object.cpp`
- `src/tsd/rendering/index/RenderIndex*.{hpp,cpp}`
- `apps/interactive/network/client/NetworkUpdateDelegate.*`
- `src/tsd/ui/imgui/windows/MultiDeviceViewport.*`

**Problem**

`BaseUpdateDelegate` has a wide interface with many scene mutation signals. Some
adapters need the full surface, but others implement many no-op or warning-only
methods.

Ordering, batching, and support-level knowledge are spread across emitters and
consumers. Adding a scene event can create false coupling across rendering,
networking, UI, and tests.

**Solution**

Replace or wrap the wide signal matrix with deeper scene-change interfaces based
on event groups, capabilities, or change records.

Possible concerns include:

- object edits
- parameter edits
- array data
- layer edits
- filtering
- cache invalidation

Keep fanout behavior, but let adapters opt into the event surface they actually
use. Rendering and networking should remain adapters at this seam.

**Benefits**

- Batching and ordering semantics live in one implementation.
- Each adapter learns a smaller interface.
- Tests can target each update concern without implementing a full delegate.

## 5. Deepen Scene Import Into An Import-Plan Module

**Files**

- `src/tsd/app/Context.cpp`
- `src/tsd/app/Context.h`
- `src/tsd/io/importers.hpp`
- `src/tsd/io/importers/import_file.cpp`
- callers in `apps/interactive/*`
- `apps/tools/tsdOffline.cpp`

**Problem**

Import behavior is spread across app and IO code. Current responsibilities
include:

- importer type parsing
- importer dispatch
- layer targeting
- layer-name packing
- animation sequence grouping
- VTU property handling
- MPI rank dispatch
- default transfer-function setup
- state-file fallback

`Context::parseCommandLine()` is a long flag-driven implementation with
implicit state transitions. `ImportFile` is a pair with a semicolon-encoded
string, so the interface leaks implementation details to callers through values
such as `file;layer;property`.

**Solution**

Introduce a deeper import-plan module that parses inputs into explicit import
requests.

Keep command-line parsing, UI import, MPI distribution, default
transfer-function policy, importer dispatch, and animation grouping behind that
seam. Let `Context` act as an adapter that applies the plan to `Scene` and
`AnimationManager`.

**Benefits**

- CLI and import rules live in one place.
- CLI, UI, scripting, MPI, and tests can share one import path.
- Parser behavior can be tested directly without booting a full app or needing
  real files for every importer.

## 6. Deepen Network Scene Synchronization

**Files**

- `src/tsd/network/Message.hpp`
- `src/tsd/network/messages/ParameterChange.cpp`
- `src/tsd/network/messages/TransferScene.cpp`
- `apps/interactive/network/client/NetworkUpdateDelegate.cpp`

**Problem**

Wire messages, scene serialization, execution against a scene, and
update-delegate behavior are mixed across many small message modules. Deleting
those modules would push DataTree keys, object lookup rules, and partial-sync
decisions back into callers, so the seam is real but not deep enough.

This overlaps with scene-change signaling, but has enough protocol-specific
behavior to remain a separate candidate.

**Solution**

Concentrate scene sync behavior behind a module that owns encoding, decoding,
applicability checks, and execution policy for full-scene and incremental
updates.

**Benefits**

- Protocol changes are localized.
- Unsupported scene events have one clear handling point.
- Tests can run message round-trips against small scenes without standing up
  Boost.Asio channels.

## Suggested Next Step

The strongest first candidate is the render workflow module. It has the
clearest deletion-test win, touches many call sites, and should improve
testability and navigability quickly.
