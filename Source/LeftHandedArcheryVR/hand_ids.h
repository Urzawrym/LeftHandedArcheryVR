#ifndef LHA_HAND_IDS_H
#define LHA_HAND_IDS_H
#include <stdint.h>
#include <stdbool.h>
enum { HandLeft=0,HandRight=1 };
typedef struct { uint32_t id[2]; } HandIds;
/* OpenVR tracked device index 0 is the HMD, valid controllers 1..63.
 * Reject missing/duplicate roles and any event not from physical right. */
static inline bool hand_valid(const HandIds *h) {
    return h->id[0]>0 && h->id[0]<64 && h->id[1]>0 && h->id[1]<64 &&
           h->id[0]!=h->id[1];
}
static inline bool hand_redirect(const HandIds *h,uint32_t original,uint32_t *target) {
    if(!hand_valid(h) || original!=h->id[HandRight]) return false;
    *target=h->id[HandLeft];return true;
}
#endif
