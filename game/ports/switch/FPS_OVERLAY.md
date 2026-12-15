# Optional SaltyNX FPS display bridge

`FpsOverlayBridge` publishes the Switch application's own successful SDL GL
swaps into one SaltySD shared-memory slot. It is intended only for external
FPS display through FPSLocker or Status Monitor. It does not control the swap
interval, target FPS, display refresh rate, buffering, or application clocks.

## ABI and publication

The bridge pins the packed 310-byte `NxFpsSharedBlock` from SaltyNX 2.1.3
(`saltysd_core/source/NX-FPS-Common.hpp`, tag commit
`a3fee3fbe05c494d5246f9fe61066c429c09528`). EGL is API value 2. It publishes
the magic, integer FPS, smoothed FPS, 10 frame-tick samples, monotonically
increasing frame count, and `pluginActive` after actual frames have been
presented. Tick frequency is 19,200,000 Hz. FPSLocker and Status Monitor look
for magic `0x00465053` in the first 0x1000 bytes of SaltySD shared memory and
consume this data. Their mirrored block sizes differ (Status Monitor's copy is
174 bytes), so the bridge publishes the complete 2.1.3 layout and only relies
on common prefix fields for display.

The only allocation path is the public SaltySD IPC service: connect to
`SaltySD`, dispatch command 6 with `in_send_pid=true` to obtain a reserved
offset, dispatch command 7 for a copied shared-memory handle, then map it with
libnx `shmemLoadRemote`/`shmemMap`. The offset must be 4-byte aligned, at least
4, and contain the entire block within the first 0x1000 bytes. The bridge first
scans that region and refuses to publish if any NX-FPS magic is already present;
it repeats the check after allocation to avoid clobbering a concurrently
published owner. No process address, private SaltyNX core pointer, or existing
block is modified. Because installed libnx does not expose
`smAtmosphereHasService`, it uses libnx `svcConnectToNamedPort` and follows the
official client helper's bounded 200 attempts with 1 ms sleeps, but retries
only `KernelError_OutOfResource` and `KernelError_ConnectionRefused`; other
connection errors fail immediately.

SaltyNX 2.1.3 command 6 monotonically advances `reservedSharedMemory`; there is
no corresponding deallocation command. Therefore the bridge makes at most one
allocation per application process, disables itself permanently after any
initialization failure, and should be owned by the application for its full
lifetime. On Close it clears `pluginActive` and its magic only when the marker
still matches its own slice, then unmaps. The reserved bytes remain consumed
until SaltyNX resets the shared-memory arena; restarting the NRO is the retry
boundary. If a different NX-FPS block is present, the bridge reports
`ExistingBlock` and does not write to it.
After initialization it sends SaltySD command 0 with the caller PID, matching
the overlays' `SaltySD_Term` helper, and closes the service session. The mapped
shared-memory handle alone stays open until bridge teardown.

The public `SaltySD_CheckIfSharedMemoryAvailable`/`SaltySD_GetSharedMemoryHandle`
helpers are copied by FPSLocker and Status Monitor in their own
`include/SaltyNX.h`; libnx provides the service/IPC and shared-memory mapping
primitives used by this bridge. This is not a documented homebrew FPS publisher
ABI: the block layout is an internal SaltyNX 2.1.3 contract and must be checked
against installed overlay/plugin versions. A positive `Ready` status only
means the block was published locally. Device verification must confirm that
the selected overlay reports NX-FPS running and displays a value consistent
with the bridge's `presented_frames`, `fps`, and `fps_average` fields.

`Status()` exposes state, allocation offset, presented count, API number,
connection stage/attempt count, current FPS, average FPS, and `plugin_active` so the application can include
the integration in its own diagnostic status. `WriteReport()` emits those
fields plus the last libnx/SaltySD result as a JSON object. The bridge does not claim FPS
locking or a per-NRO title/config identity; FPSLocker title/build-ID patch
management remains tied to the foreground application's program ID.
