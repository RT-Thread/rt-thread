/* SPDX-License-Identifier: Apache-2.0 */
#include <stdint.h>

/* Imported from the utest, which exports both with RTM_EXPORT(). The entry
 * signal makes the start of module_init() observable, and the gate keeps the
 * first load inside module_init() until the test explicitly releases it, so
 * the test never has to guess a delay. */
extern void dlmodule_utest_init_enter(void);
extern void dlmodule_utest_init_wait(void);

static uint32_t results[2];

void module_init(void *module)
{
    (void)module;

    /* Observable entry signal first, then the explicit gate that keeps the
     * loading thread inside dlmodule_load() until the test deletes it or lets
     * it go. Every later load passes straight through, because the test opens
     * the gate before it starts them. */
    dlmodule_utest_init_enter();
    dlmodule_utest_init_wait();
}

uint32_t *probe(void)
{
    results[0] = 0x5a5a5a5a;
    results[1] = 0xa5a5a5a5;
    return results;
}
