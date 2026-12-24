# ffmpeg with zero-copy V4L2 decoders

Alpine's `community/ffmpeg` (9.1-r1), built with our cross compiler, and these
patches. Firefox decodes with
the phone's video codec only through FFmpeg's `*_v4l2m2m` decoders, and only
when they return DRM PRIME frames, which upstream FFmpeg cannot do.

- `v4l2-drmprime.patch`, `v4l2-h264-profile.patch`, `v4l2-drain.patch`:
  from LibreELEC (`packages/multimedia/ffmpeg/patches`), unchanged.
- `v4l2-browser.patch`, `v4l2-flush.patch`: ours, see their headers.
- `vulkan-headers.patch`: ours, for headers newer than this FFmpeg.

Only three Vulkan encoders (`apv_vulkan`, `ffv1_vulkan` and the ProRes one) are missing against
Alpine's build.

`pkgrel` is Alpine's plus 100, so this build wins over Alpine's of the same
version. When Alpine moves to a newer FFmpeg, theirs wins: everything keeps
working, but video goes back to the CPU until this copy is updated (take the
new APKBUILD, add the patches and the cross-build lines, `scripts/aport-checksum`).
