#include "mina_power_policy.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    assert(!mina_idle_expired(100, 101));
    assert(!mina_idle_expired(100 + MINA_IDLE_SLEEP_US - 1, 100));
    assert(mina_idle_expired(100 + MINA_IDLE_SLEEP_US, 100));
    assert(!mina_idle_expired(MINA_IDLE_SLEEP_US, MINA_IDLE_SLEEP_US));
    assert(mina_accept_wake(true, 100000, 500000));
    assert(!mina_accept_wake(false, 100000, 500000));
    assert(!mina_accept_wake(true, 500000, 500000));
    assert(!mina_accept_wake(true, -1, 500000));
    puts("Mina standby policy tests: PASS");
    return 0;
}
