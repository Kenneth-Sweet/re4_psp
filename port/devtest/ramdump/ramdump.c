/* Test helper: after a crash the PSP still answers over psplink, but its savemem ends at 0x0A000000. This writes the whole user
 * memory of a PSP-2000 (0x08800000 to 0x0C000000) to host0:/run/ramdump.bin. ldstart host0:/ramdump.prx, 2 to 20 s. */
#include <pspkernel.h>
PSP_MODULE_INFO("ramdump", PSP_MODULE_KERNEL, 1, 0);
static int dump(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    int f = sceIoOpen("host0:/run/ramdump.bin", PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    for (unsigned a = 0x08800000; f >= 0 && a < 0x0C000000; a += 0x10000) {
        sceIoWrite(f, (void *)a, 0x10000);
    }
    sceIoClose(f);
    Kprintf("ramdump: done %08x\n", f);
    return 0;
}
int module_start(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    SceUID t = sceKernelCreateThread("ramdump", dump, 0x18, 0x2000, 0, 0);
    return sceKernelStartThread(t, 0, 0) < 0;
}
