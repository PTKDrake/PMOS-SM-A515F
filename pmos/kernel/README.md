# Kernel config

`a51.config` holds the options of the A51. The aport's config
(`config-postmarketos-exynos9611.aarch64`) is a full distribution config with
this fragment on top:

```
cp BASE OUT/base.config
scripts/kconfig/merge_config.sh -m -O OUT OUT/base.config pmos/kernel/a51.config
make O=OUT ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- olddefconfig
```

run in the kernel tree. To change an option, change it here, merge again with
the aport's current config as BASE, and export with
`scripts/kernel-export --src TREE --config OUT/.config BRANCH`.
