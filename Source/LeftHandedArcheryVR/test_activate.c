#include <assert.h>
#include "activation_policy.h"
int main(void) {
    assert(!activation_reject(false,false));
    assert(!activation_reject(false,true));
    assert(activation_reject(true,false));
    assert(!activation_reject(true,true));
    return 0;
}
