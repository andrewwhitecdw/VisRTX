---
name: frame-delivery
title: Research frame delivery options (encoding, streaming)
label: wayfinder:research
status: open
assignee:
blocked-by: []
---

## Question

Today's frame path is uncompressed RGBA `vector<uint8>` over TCP with one in-flight
frame (`RenderServer::send_FrameBuffer` → `CLIENT_RECEIVE_FRAME_BUFFER_COLOR` →
`RemoteViewport`). Is that acceptable to spec for Studio, or does the spec need
compression/streaming?

Research to produce a linked markdown summary covering:
- Bandwidth math for realistic viewport sizes and frame rates (e.g. 1080p–4K at
  10–60 fps) over LAN vs. remote links, against the raw-RGBA baseline.
- Candidate encodings and their trade-offs for interactive scientific visualization:
  lossless (LZ4/zstd), JPEG/turbojpeg, and hardware video encode (NVENC/H.264/HEVC —
  the server is NVIDIA-GPU-adjacent by nature of VisRTX).
- Latency/quality implications for interactive camera manipulation, and depth/AOV
  channels if picking or compositing later needs them.
- What prior art does (e.g. ParaView/IceT, OmniVerse, VNC-style streaming, NVIDIA
  CloudXR) at a survey level.
- A recommendation: what v1 should spec, and what the protocol must leave room for.

The decision itself (what v1 uses) is recorded here on resolution; the summary is the
linked asset.
