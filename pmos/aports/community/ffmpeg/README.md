# ffmpeg with zero-copy V4L2 decoders

Alpine's `community/ffmpeg` (9.1-r1) and four patches. Firefox decodes with
the phone's video codec only through FFmpeg's `*_v4l2m2m` decoders, and only
when they return DRM PRIME frames, which upstream FFmpeg cannot do.

- `v4l2-drmprime.patch`, `v4l2-h264-profile.patch`, `v4l2-drain.patch`:
  from LibreELEC (`packages/multimedia/ffmpeg/patches`), unchanged.
- `v4l2-browser.patch`: ours, see its header.

`pkgrel` is Alpine's plus 100, so this build wins over Alpine's of the same
version. When Alpine moves to a newer FFmpeg, theirs wins: everything keeps
working, but video goes back to the CPU until this copy is updated (take the
new APKBUILD, add the four patches, `scripts/aport-checksum`).
