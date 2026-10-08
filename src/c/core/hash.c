// SPDX-License-Identifier: LGPL-3.0-or-later
// Copyright (C) 2024-2026 Pavel Khusainov

#include <sys/random.h>
#include <unistd.h>

#include "core/hash.h"
#include "core/simd.h"

#if !defined(__clang__)
#   pragma GCC push_options
#   pragma GCC optimize ("O3")
#endif

#   define XXH_STATIC_LINKING_ONLY
#   define XXH_IMPLEMENTATION
#   include "dep/xxhash.h"
#   include "dep/xxhash.h"

#if !defined(__clang__)
#   pragma GCC pop_options
#endif

u128 HashSeed; 

static void __attribute__(( constructor (200) )) init() {
    getentropy(&HashSeed, sizeof(HashSeed));
}

u128 PURE Hash(Bytes b, u128 chain) {
    XXH128_hash_t result = XXH3_128bits_withSeed(b.a, b.len, chain.high);
    return HashCombine(chain, (u128){ result.low64, result.high64 });
}

u128 PURE Hash64(u64 x, u128 chain) {
    u64 toHash[3] = { chain.low, chain.high, x, };
    XXH128_hash_t result = XXH3_128bits(&toHash, sizeof(x));
    return (u128){ result.low64, result.high64 };
}

u128 PURE Hash128(u128 x, u128 chain) {
    u128 toHash[2] = { chain, x };
    XXH128_hash_t result = XXH3_128bits((void *)toHash, sizeof(toHash));
    return (u128){ result.low64, result.high64 };
}

#if defined(__x86_64__)
#   include <wmmintrin.h>
    u128 PURE HashCombine(u128 a, u128 b) {
        u8x16 va = u128Cast_u8x16(a);
        u8x16 vb = u128Cast_u8x16(b);
        u8x16 vc = _mm_aesenc_si128(va, vb);
        vc = _mm_aesenc_si128(vc, va);
        vc = _mm_aesenc_si128(vc, vb);
        return u8x16Cast_u128(vc);
    }
#else
#   define CASTAGNOLI 0x1EDC6F41
    u128 PURE HashCombine(u128 a, u128 b) {
        u32x4 va = u128Cast_u32x4(a);
        u32x4 vb = u128Cast_u32x4(b);
        u32x4 out = {{
            __builtin_crc32_data32(va.a[0], vb.a[1], CASTAGNOLI) ^ va.a[1] ^ vb.a[2],
            __builtin_crc32_data32(va.a[1], vb.a[2], CASTAGNOLI) ^ va.a[2] ^ vb.a[3],
            __builtin_crc32_data32(va.a[2], vb.a[3], CASTAGNOLI) ^ va.a[3] ^ vb.a[0],
            __builtin_crc32_data32(va.a[3], vb.a[0], CASTAGNOLI) ^ va.a[0] ^ vb.a[1],
        }};
        return u32x4Cast_u128(out);
    }
#endif

/*
 * Stream hashing
 */
DirectWriter MkHashWriter(Hasher *p, u128 chain) {
    XXH3_state_t *state = (void *)p;
    XXH3_INITSTATE(state);
    XXH3_128bits_reset(state);
    XXH3_128bits_update(state, &chain, sizeof(chain));
    return MkIface(HashDirectWriter, p);
}

static Error hashWrite(void *p, Bytes data, isize *written) {
    XXH3_128bits_update(p, data.a, data.len);
    if (written) {
        *written += data.len;
    }
    return NoError;
}

u128 HasherDigest(Hasher *p) {
    XXH128_hash_t result = XXH3_128bits_digest((void *)p);
    return (u128){ result.low64, result.high64 };
}

static_assert(sizeof(Hasher) == sizeof(XXH3_state_t));
static_assert(alignof(Hasher) == alignof(XXH3_state_t));
IMPLEMENT_CUSTOM(DirectWriter, HashDirectWriter, Hasher)
    .Write = hashWrite,
END_IMPLEMENT


