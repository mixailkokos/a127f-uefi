function platform_build_kernel(){
    local fv_dir="${WORKSPACE}/Build/${DEVICE}/${_MODE}_${TOOLCHAIN}/FV"
    local fd
    fd="$(find "${fv_dir}" -maxdepth 1 -type f -name '*_UEFI.fd' -print -quit 2>/dev/null)"
    if [ -z "${fd}" ]; then
        echo "UEFI FD not found in ${fv_dir}" >&2
        return 1
    fi
    cat \
        "${ROOTDIR}/tools/BootShim/BootShim.bin" \
        "${fd}" \
        > "${WORKSPACE}/uefi-${DEVICE}-kernel" \
        || return "$?"
}

function platform_build_bootimg(){
    python3 "${ROOTDIR}/tools/mkbootimg.py" \
        --tags_offset 0x00000100 \
        --second_offset 0xf0000000 \
        --ramdisk_offset 0x01000000 \
        --pagesize 2048 \
        --os_version "${BOOTIMG_OS_VERSION}" \
        --os_patch_level "${BOOTIMG_OS_PATCH_LEVEL}" \
        --kernel_offset 0x00008000 \
        --header_version "${BOOTIMG_HEADER_VERSION}" \
        --dtb_offset 0x00000000 \
        --cmdline "androidboot.hardware=exynos850 buildvariant=userdebug" \
        --board "SRPUE06B013" \
        --base 0x10000000 \
        --ramdisk "Platform/Samsung/exynos850/dummyramdisk" \
        --dtb "Platform/Samsung/exynos850/FdtBlob_compat/${DEVICE}.dtb" \
        --kernel "${WORKSPACE}/uefi-${DEVICE}-kernel" \
        -o "${WORKSPACE}/boot.img" \
        || return "$?"

    cd "${WORKSPACE}"
    tar -c \
        boot.img \
        -f "boot-${DEVICE}.tar" \
        || return "$?"
}
