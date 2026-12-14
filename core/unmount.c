/* API 1.7 (ticket 0244): on_unmount, as on the 4G's core. Disk mode waits while any file on the data volume is
 * open, so before it unmounts, each extension that asked closes what it holds, in load order. */

typedef unsigned int u32;

#define MAX_UNMOUNT 16
static void (*unmount_fns[MAX_UNMOUNT])(void);
static u32 n_unmount;

int core_on_unmount(void (*fn)(void))
{
    if (!fn || n_unmount == MAX_UNMOUNT)
        return -1;
    unmount_fns[n_unmount++] = fn;
    return 0;
}

/* Called from hook_unmount, in the interface task. The core keeps no file open between events. */
void core_unmount(void)
{
    for (u32 i = 0; i < n_unmount; i++)
        unmount_fns[i]();
}
