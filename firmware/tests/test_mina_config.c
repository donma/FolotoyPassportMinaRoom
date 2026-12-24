#include "mina_config_validation.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    assert(mina_valid_name("當麻"));
    assert(mina_valid_name("abcdef"));
    assert(!mina_valid_name("abcdefg"));
    assert(!mina_valid_name(""));
    assert(!mina_valid_name("\xc0\x80"));
    assert(!mina_valid_name("\xed\xa0\x80"));
    assert(!mina_valid_name("\xe4\xb8"));
    assert(!mina_valid_name("a\nb"));
    assert(mina_valid_wifi("Home", "12345678"));
    assert(mina_valid_wifi("Open", ""));
    assert(mina_valid_wifi("", ""));
    assert(!mina_valid_wifi("Home", "short"));
    assert(!mina_valid_wifi("", "12345678"));
    assert(!mina_valid_wifi("123456789012345678901234567890123", ""));
    char hex[673];
    uint8_t bitmap[336];
    memset(hex, '0', 672); hex[672] = 0;
    assert(!mina_decode_bitmap(hex, bitmap));
    hex[0] = 'F'; hex[1] = 'a';
    assert(mina_decode_bitmap(hex, bitmap) && bitmap[0] == 0xfa);
    hex[4] = 'z';
    assert(!mina_decode_bitmap(hex, bitmap));
    assert(!mina_decode_bitmap("ff", bitmap));
    puts("Mina configuration validation passed");
    return 0;
}
