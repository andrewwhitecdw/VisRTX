# Improve Design Notes

These are candidate deepening opportunities found during a lightweight
architecture pass. They are not accepted designs yet; each should be explored
before implementation.

## 1. Deepen Scene Import Dispatch

**Files**

- `src/tsd/io/importers.hpp`
- `src/tsd/io/importers/import_file.cpp`
- `src/tsd/app/Context.cpp`

**Problem**

Importer type parsing, layer-name packing, VTU property packing, MPI rank
dispatch, default transfer-function setup, and importer dispatch are spread
across app and IO code. `ImportFile` is a pair with a semicolon-encoded string,
so the interface leaks implementation details to callers.

**Solution**

Make scene import a deeper module centered on an import request/plan concept.
Keep command-line parsing, UI import, MPI distribution, default
transfer-function policy, and importer dispatch behind one seam.

**Benefits**

This would improve locality for adding or changing import formats, and provide
more leverage from one import path used by CLI, UI, scripting, and tests. Tests
could exercise import planning without needing real files for every importer.

## 2. Split Scene Update Notifications By Concern

**Files**

- `src/tsd/scene/UpdateDelegate.hpp`
- `apps/interactive/network/client/NetworkUpdateDelegate.cpp`
- `src/tsd/rendering/index/RenderIndex.hpp`

**Problem**

`BaseUpdateDelegate` requires every adapter to understand every scene mutation
signal. Some adapters genuinely need all signals, but others no-op or warn for
unsupported ones. That makes the interface wide and shallow for partial
observers.

**Solution**

Deepen the scene update module around event groups or capabilities: object
edits, parameter edits, array data, layer edits, filtering, and cache
invalidation. Keep fanout behavior, but make adapters opt into the event surface
they actually use.

**Benefits**

This would improve locality when adding a scene event and reduce false coupling
across rendering, networking, UI, and tests. Tests could target each update
concern without implementing a full delegate.

## 3. Deepen Network Scene Synchronization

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

**Solution**

Concentrate scene sync behavior behind a module that owns encoding, decoding,
applicability checks, and execution policy for full-scene and incremental
updates.

**Benefits**

This would improve locality for protocol changes and unsupported scene events.
Tests could run message round-trips against small scenes without standing up
Boost.Asio channels.

## 4. Add Render Pipeline Recipes

**Files**

- `src/tsd/rendering/pipeline/ImagePipeline.h`
- `src/tsd/ui/imgui/windows/Viewport.cpp`
- `src/tsd/app/renderAnimationSequence.cpp`
- `apps/tools/tsdRender.cpp`

**Problem**

Callers manually assemble pass sequences and keep raw pass pointers for later
state sync. The `ImagePipeline` module is useful, but the high-level rendering
workflows live in callers.

**Solution**

Deepen rendering around named pipeline recipes for interactive viewport,
offline render, remote frame display, multi-device render, and animation
sequence render. Keep custom pass assembly available for experiments.

**Benefits**

This would provide more leverage for repeated pass ordering, required buffers,
AOV selection, output passes, and timing. Tests could validate pipeline
composition and pass enabling without booting a whole viewer.
