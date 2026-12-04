# Camera world LINE query

The camera static-world query uses the original BSP sectors and collision trees.
The world iterator passes each leaf's line parameter interval into its collision
tree; sectors without a collision tree are skipped. Candidate triangle tests use
the SDK scalar LINE macro. The game chooses the first strictly smaller fraction
and reconstructs the point from the original segment. A nonempty flattened scene
without original BSP data is rejected; an empty scene has no static collision.
The original `WorldForAllTriIntsecLine` checks the sector collision plugin at
`0x7A4863` and advances to the next sector on null at `0x7A486A`.

`../ports/tools/bsp_source_probe/line_oracle.cpp` is an independent Win32 diagnostic.
It links the hash-verified matching D3D9 `rpcollis` and `rtintsec` archives with
the SDK null device, without a window. SDK traversal and callback results are
compared with the portable traversal on the same copied SDK topology and geometry.
`line_fixture.py` generates synthetic Q01 lines from a saved camera pose and
original world bounds. It does not claim to capture camera probe segments.
Configure the isolated project with `cmake -S tools/portable/bsp_source_probe/line_oracle_build -B BUILD_DIR -A Win32`.
The oracle accepts `ORIGINAL_BSP RAY_WORDS NEW_REPORT` and refuses to overwrite
the output. Each input line contains six decimal IEEE-754 word values.

For the original Q01/Q01 BSP, 514 synthetic lines yielded 752 visited sectors,
1,710 candidate entries and 17 callbacks. SDK and portable sector ordering,
clipped ranges, maps, callback identities and fraction bits matched on all 514
lines in Win32 PC24 mode. Direct sector iterators differed from world-clipped
sector ranges in 30 of 752 visits; interval propagation is required. Artifacts:
`H:/PAL4/builds/camera-line-oracle-20261111/comparison.jsonl` and `rays.txt`.
An expanded corpus adds 512 short segments through actual Q01 triangle interiors
in both directions: all 1,026 queries, 2,520 visited sectors and 397 callbacks
match exactly. Its inputs and report are `rays-extended.txt` and
`comparison-extended.jsonl` in the same directory. Validate either report with
`python tools/portable/bsp_source_probe/compare_line_report.py REPORT`.

Build and run the independent camera integration check with
`cmake --build H:/PAL4/builds/camera-line-oracle-20261111 --config Release --target pal4_camera_line_contract`
then `H:/PAL4/builds/camera-line-oracle-20261111/Release/pal4_camera_line_contract.exe`.
It verifies a BSP wall hit, the reported raw segment words, and rejection of a
nonempty world that has no BSP source.

This is not an original EXE same-frame capture, a Switch timing result, or a
cross-platform floating-point parity claim. The full camera report exposes the
last stored MainCamera environment segment words for subsequent device capture;
the stored segments are not evidence that an environment query ran that frame.
