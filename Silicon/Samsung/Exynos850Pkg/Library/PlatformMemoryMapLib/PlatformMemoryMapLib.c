#include <Library/BaseLib.h>
#include <Library/PlatformMemoryMapLib.h>

/*
 * Exynos 850 (S5E3830) / Galaxy A12 memory map.
 *
 * Low 4 GB DDR windows are the ones used by Samsung's Exynos 850 firmware
 * (same layout as SM-A217F / Galaxy A21s):
 *   0x80000000 - 0xBC900000
 *   0xC0000000 - 0xE0000000
 *   0xE0D00000 - 0x100000000
 * Some RAM on 3 GB and larger devices also lives above 4 GB; UEFI only needs
 * the low windows below.
 *
 * The region 0xF9800000 - 0xFBBD2000 covers S-Boot's bootloader framebuffer
 * (the visible framebuffer is at 0xFA000000, 720x1600x4). It is marked
 * reserved so DXE never allocates over the display buffer.
 * 0xF0000000 - 0xF1B18000 is the debug-snapshot/ramoops area.
 */
static ARM_MEMORY_REGION_DESCRIPTOR_EX gDeviceMemoryDescriptorEx[] = {
/*                                                    EFI_RESOURCE_ EFI_RESOURCE_ATTRIBUTE_ EFI_MEMORY_TYPE ARM_REGION_ATTRIBUTE_
     MemLabel(32 Char.),  MemBase,    MemSize, BuildHob, ResourceType, ResourceAttribute, MemoryType, CacheAttributes
--------------------- Register ---------------------*/
    {"Periphs",           0x00000000, 0x80000000,  AddMem, MEM_RES, UNCACHEABLE,  RtCode,   NS_DEVICE},

//--------------------- DDR --------------------- */

    {"HLOS 0",            0x80000000, 0x00C00000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},
    {"UEFI Stack",        0x80C00000, 0x00040000, AddMem, SYS_MEM, SYS_MEM_CAP,  BsData, WRITE_BACK},
    {"CPU Vectors",       0x80C40000, 0x00010000, AddMem, SYS_MEM, SYS_MEM_CAP,  BsCode, WRITE_BACK},
    {"HLOS 1",            0x80C50000, 0x0F3B0000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK},
    {"UEFI FD",           0x90000000, 0x00700000, AddMem, SYS_MEM, SYS_MEM_CAP, BsCode, WRITE_BACK},
    {"HLOS 1.5",          0x90700000, 0x2C200000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK},
    {"HLOS 2",            0xC0000000, 0x20000000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK},
    {"HLOS 2.5",          0xE0D00000, 0x0F300000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK},
    {"Debug Snapshot",    0xF0000000, 0x01B18000, AddMem, MEM_RES, SYS_MEM_CAP, Reserv, WRITE_THROUGH_XN},
    {"HLOS 3",            0xF1B18000, 0x07CE8000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK},
    {"Display Reserved",  0xF9800000, 0x023D2000, AddMem, MEM_RES, SYS_MEM_CAP, Reserv, WRITE_THROUGH_XN},
    {"HLOS 4",            0xFBBD2000, 0x0442E000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK},

//------------------- Terminator for MMU ---------------------
{"Terminator", 0, 0, 0, 0, 0, 0, 0}};

ARM_MEMORY_REGION_DESCRIPTOR_EX *GetPlatformMemoryMap()
{
  return gDeviceMemoryDescriptorEx;
}
