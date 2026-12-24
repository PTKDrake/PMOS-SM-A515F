// Video through the phone's codec (it knows H.264, HEVC, VP8 and VP9).
// AV1 is not in the chip: without it sites send something that is.
pref("media.av1.enabled", false);
// Firefox ESR 153 uses the chip for one format per session only, the first
// one it meets. Let streaming sites send H.264 always. Fixed in later
// versions (InitV4L2Decoder without mAcceleratedFormats): drop this then.
pref("media.mediasource.vp9.enabled", false);
