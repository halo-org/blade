#pragma once
#include "blade_gpu.h"

/* The broker constructs this record from the verified module and its own
 * live allocation table, never from the client's request. Pin the device,
 * exact grid, module, generation and disjoint binding extents before submit.
 * Keep the lease exclusive. A driver callback must not retain packet pointers.
 */
struct blade_gpu_lease {
    uint8_t launch[256];
    uint64_t fence;
    bool complete;
    bool quarantined;
    void *driver;
    uint64_t (*submit)(void *driver);
    bool (*wait)(void *driver, uint64_t fence);
};

/* A fresh lease starts with a zero fence and both flags clear. Return a
 * nonzero, unique fence from vkQueueSubmit / cuLaunchKernel integration.
 * Release pins only after a successful wait. On timeout or loss, quarantine
 * the whole lease until independent confirmation that no device access remains.
 */
static inline bool blade_gpu_dispatch(struct blade_gpu_lease *lease,
                                      const uint8_t *packet, size_t size,
                                      uint8_t reply[264]) {
    if (lease->complete || lease->quarantined ||
        !blade_gpu_match(packet, size, lease->launch, sizeof lease->launch,
                         lease->fence))
        return false;
    if (lease->fence == 0) {
        lease->fence = lease->submit(lease->driver);
        lease->quarantined = lease->fence == 0;
    } else {
        lease->complete = lease->wait(lease->driver, lease->fence);
        lease->quarantined = !lease->complete;
    }
    return !lease->quarantined &&
           blade_gpu_reply(packet, size, lease->fence, reply, 264);
}
