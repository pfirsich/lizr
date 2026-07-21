#include <lizr.h>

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
