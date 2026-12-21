#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Free bytes include multiple regions. Check for a usable block as well.
// Keep B40's internal reserve. Rendering a cover is always optional.
static inline bool muse_lms_budget(bool artwork, size_t ram, size_t block,
                                   size_t external, size_t ext_block) {
    return ram > 24u*1024 && block >= 4096 &&
           external > (artwork ? 832u : 256u)*1024 &&
           ext_block >= (artwork ? 128u*1024 : 12u*1024+1);
}
static inline unsigned muse_outside_largest(size_t ram, size_t block) {
    return ram && block < ram ? (unsigned)(((ram-block)*100u)/ram) : 0;
}
#ifdef __cplusplus
struct LmsCoverRetry {
    uint32_t due=0;
    unsigned attempts=0;
    bool pending=false;
    bool ready(uint32_t now) const { return pending && int32_t(now-due)>=0; }
    void defer(uint32_t now) { due=now+4500; pending=true; }
    void failed(uint32_t now) {
        ++attempts;
        pending=attempts<4;
        due=now+(attempts==1 ? 4500 : attempts==2 ? 15000 : 60000);
    }
};
#endif
