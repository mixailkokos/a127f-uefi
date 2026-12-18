# edk2 UEFI for Samsung Galaxy A12 (SM-A127F / a12s)

Experimental EDK2 UEFI firmware with the SimpleInit graphical menu for the
Samsung Galaxy A12 (SM-A127F, Exynos 850 / S5E3830, ARM64, 720x1600).

**This is not a bootloader for the Odin BL slot.** Samsung's BL slot only
accepts a Samsung-signed `sboot.bin`; no custom UEFI can be flashed there.
The artifact is an Android boot image, so it goes into Odin's **AP** slot on
a phone whose bootloader is already unlocked. Flashing it on a locked phone
will fail signature verification.

## Artifacts

Built by GitHub Actions (`.github/workflows/build.yml`):

| File | Purpose |
| --- | --- |
| `boot-a127f.tar` | Odin AP package containing `boot.img` |
| `boot.img` | Same image, for manual flashing |
| `uefi-a127f-kernel` | BootShim + UEFI FD |
| `exynos850_UEFI.fd` | Raw EDK2 firmware volume |

The boot image keeps the stock A127F header values (`base 0x10000000`,
`kernel_offset 0x8000`, `ramdisk_offset 0x1000000`, `dtb_offset 0`,
`header_version 2`, OS 13.0.0 / patch 2024-10) and uses the stock A127F DTB,
so S-Boot treats it like the stock boot image.

## Flashing

1. Unlock the bootloader and confirm the phone boots.
2. Put the phone into Download mode.
3. In Odin select `boot-a127f.tar` in **AP** (not BL) and flash.
4. If the phone refuses the image, re-flash the stock AP/boot first.

Keep a copy of the stock firmware; this build has not been tested on real
A127F hardware. Display bring-up and the synthetic key mapping are based on
the Exynos 850 register map and may need adjustment.

## Controls

- Volume Down / Volume Up: move in the menu
- Both volume keys together: Enter / select (the real power key is on the
  PMIC, not a GPIO, so it cannot be read by the keypad driver)
- Long press both volume keys: Enter
- USB keyboard and USB mouse are supported by EDK2

## Building

GitHub Actions does everything. For a local Linux build:

```bash
./scripts/fetch-deps.sh
./build.sh --device a127f
```

Requirements: `clang`, `lld`, `llvm`, `iasl`, `nasm`, `gcc-aarch64-linux-gnu`,
`uuid-dev`, `python3`, `python3-distutils`, `gettext`, `git`, `make`.

The build clones these pinned trees:

- `tianocore/edk2` @ `5801910013757bd626f67ed77eea6c16a176eebf`
- `tianocore/edk2-platforms` @ `d8232e8816fafb875a3656dda788b6681bc25149`
- `edk2-porting/edk2-msm-binary` (LinuxSimpleMassStorage)
- `BigfootACA/simple-init` (GUI, with submodules)

## Layout

- `Platform/Samsung/exynos850/` — A127F/A04s platform description, FDF, DTB
- `Silicon/Samsung/Exynos850Pkg/` — Exynos 850 libraries (memory map,
  DECON framebuffer, GPIO keypad, SMBIOS)
- `Silicon/Samsung/ExynosPkg/` — shared Exynos EDK2 drivers
- `configs/devices/a127f.conf` — device build configuration
- `configs/exynos850.conf` — FD base/size

## Credits

Based on the Exynos EDK2 work by the Renegade Project, BigfootACA's
SimpleInit, and the Exynos 850 mainline Linux device trees. The A127F port,
memory map and keypad changes are experimental.

## License

BSD-2-Clause-Patent for EDK2 code; GPL drivers under `GPLDrivers/` keep their
GPLv2 license.
