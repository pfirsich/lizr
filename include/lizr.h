#pragma once

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Whether we read from or write into the buffer
typedef enum lizr_mode {
    LIZR_MODE_READ,
    LIZR_MODE_WRITE,
} lizr_mode;

typedef enum lizr_error {
    LIZR_ERROR_NONE = 0,
    LIZR_ERROR_INPUT_EXHAUSTED,
    LIZR_ERROR_OUTPUT_FULL,
    LIZR_ERROR_INVALID_VALUE,
    LIZR_ERROR_MALFORMED_DATA,
} lizr_error;

typedef struct lizr_buffer {
    union {
        uint8_t* output; // WRITE
        const uint8_t* input; // READ
    } data;

    size_t capacity_bits;
    size_t cursor_bits;
    lizr_mode mode;
    lizr_error error;
} lizr_buffer;

lizr_buffer lizr_writer(void* data, size_t size);
lizr_buffer lizr_reader(const void* data, size_t size);

// data_size exists mainly so data can be zeroed. If you read e.g. 20 bits into a 32 bit integer
// one byte will be untouched and this will help you zero it out properly.
bool lizr_bits(lizr_buffer* buf, void* data, size_t data_size, size_t num_bits);
bool lizr_align_byte(lizr_buffer* buf);
bool lizr_f32_range(lizr_buffer* buf, float* v, float min, float max, uint32_t num_bits);
bool lizr_u64_range(lizr_buffer* buf, uint64_t* v, uint64_t min, uint64_t max);
bool lizr_i64_range(lizr_buffer* buf, int64_t* v, int64_t min, int64_t max);
// This writes the size, aligns to full bytes and then does a memcpy.
// This is much more efficient for large binary data.
// max_size is used to size the data_size.
bool lizr_bytes(lizr_buffer* buf, void* data, size_t* data_size, size_t max_size);

// Everything below this line is just wrappers and helpers

// clang-format off
static inline bool lizr_bool(lizr_buffer* b, bool* v) { return lizr_bits(b, v, sizeof(*v), 1); }
static inline bool lizr_u8(lizr_buffer* b, uint8_t* v) { return lizr_bits(b, v, sizeof(*v), 8); }
static inline bool lizr_u16(lizr_buffer* b, uint16_t* v) { return lizr_bits(b, v, sizeof(*v), 16); }
static inline bool lizr_u32(lizr_buffer* b, uint32_t* v) { return lizr_bits(b, v, sizeof(*v), 32); }
static inline bool lizr_u64(lizr_buffer* b, uint64_t* v) { return lizr_bits(b, v, sizeof(*v), 64); }
static inline bool lizr_i8(lizr_buffer* b, int8_t* v) { return lizr_bits(b, v, sizeof(*v), 8); }
static inline bool lizr_i16(lizr_buffer* b, int16_t* v) { return lizr_bits(b, v, sizeof(*v), 16); }
static inline bool lizr_i32(lizr_buffer* b, int32_t* v) { return lizr_bits(b, v, sizeof(*v), 32); }
static inline bool lizr_i64(lizr_buffer* b, int64_t* v) { return lizr_bits(b, v, sizeof(*v), 64); }
static inline bool lizr_f32(lizr_buffer* b, float* v) { return lizr_bits(b, v, sizeof(*v), 32); }
// clang-format on

#define lizr_val(b, pv)                                                                            \
    _Generic((pv),                                                                                 \
        bool*: lizr_bool,                                                                          \
        uint8_t*: lizr_u8,                                                                         \
        uint16_t*: lizr_u16,                                                                       \
        uint32_t*: lizr_u32,                                                                       \
        uint64_t*: lizr_u64,                                                                       \
        int8_t*: lizr_i8,                                                                          \
        int16_t*: lizr_i16,                                                                        \
        int32_t*: lizr_i32,                                                                        \
        int64_t*: lizr_i64,                                                                        \
        float*: lizr_f32)(b, pv)

#ifdef __cplusplus
}

namespace lizr {
// clang-format off
inline bool val(lizr_buffer& buf, bool& v) { return lizr_bool(&buf, &v); }
inline bool val(lizr_buffer& buf, uint8_t& v) { return lizr_u8(&buf, &v); }
inline bool val(lizr_buffer& buf, uint16_t& v) { return lizr_u16(&buf, &v); }
inline bool val(lizr_buffer& buf, uint32_t& v) { return lizr_u32(&buf, &v); }
inline bool val(lizr_buffer& buf, uint64_t& v) { return lizr_u64(&buf, &v); }
inline bool val(lizr_buffer& buf, int8_t& v) { return lizr_i8(&buf, &v); }
inline bool val(lizr_buffer& buf, int16_t& v) { return lizr_i16(&buf, &v); }
inline bool val(lizr_buffer& buf, int32_t& v) { return lizr_i32(&buf, &v); }
inline bool val(lizr_buffer& buf, int64_t& v) { return lizr_i64(&buf, &v); }
inline bool val(lizr_buffer& buf, float& v) { return lizr_f32(&buf, &v); }
// clang-format on

inline bool val(lizr_buffer& buf, float& v, float min, float max, uint32_t num_bits)
{
    return lizr_f32_range(&buf, &v, min, max, num_bits);
}

inline bool val(lizr_buffer& buf, int64_t& v, int64_t min, int64_t max)
{
    return lizr_i64_range(&buf, &v, min, max);
}

inline bool val(lizr_buffer& buf, uint64_t& v, uint64_t min, uint64_t max)
{
    return lizr_u64_range(&buf, &v, min, max);
}

// builtins to avoid <type_traits> include
template <typename E>
    requires(__is_enum(E))
bool val(lizr_buffer& buf, E& e, E max)
{
    using U = __underlying_type(E);
    auto tmp = (uint64_t)(U)e;
    const auto ok = lizr_u64_range(&buf, &tmp, 0, (uint64_t)(U)max);
    e = (E)(U)tmp;
    return ok;
}

template <typename E>
    requires(__is_enum(E))
bool val(lizr_buffer& buf, E& e)
{
    using U = __underlying_type(E);
    auto tmp = (U)e;
    const auto ok = val(buf, tmp);
    e = (E)tmp;
    return ok;
}

// ADL trampoline for user structs
template <typename T>
    requires requires(lizr_buffer& buf, T& v) { serialize(buf, v); }
bool val(lizr_buffer& buf, T& v)
{
    return serialize(buf, v);
}

// max_count used for sizing count-field as well
template <typename T>
bool val(lizr_buffer& buf, T* elements, size_t* count, size_t max_count)
{
    uint64_t n = *count;
    if (!lizr_u64_range(&buf, &n, 0, max_count)) {
        return false;
    }
    *count = (size_t)n;
    for (size_t i = 0; i < *count; ++i) {
        if (!val(buf, elements[i])) {
            return false;
        }
    }
    return true;
}
}
#endif
