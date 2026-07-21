#include "lizr.h"

#include <bit>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <span>

static_assert(std::endian::native == std::endian::little, "lizr requires a little endian platform");

#if defined(WIN32)
#define EXPORT extern "C" __declspec(dllexport)
#else
#define EXPORT extern "C"
#endif

EXPORT lizr_buffer lizr_writer(void* data, size_t size)
{
    return lizr_buffer {
        .data = { .output = (uint8_t*)data },
        .capacity_bits = size * 8,
        .mode = LIZR_MODE_WRITE,
    };
}

EXPORT lizr_buffer lizr_reader(const void* data, size_t size)
{
    return lizr_buffer {
        .data = { .input = (const uint8_t*)data },
        .capacity_bits = size * 8,
        .mode = LIZR_MODE_READ,
    };
}

static constexpr uint64_t ones(uint64_t num_bits)
{
    if (num_bits == 64) {
        return 0xFFFF'FFFF'FFFF'FFFF;
    }
    return ((uint64_t)1 << num_bits) - 1;
}

// We read at most one byte's worth of bits (i.e. <= 8) from one to two bytes (depending on bit
// index)
static uint8_t read_bits(
    std::span<const uint8_t> data, size_t byte_idx, size_t bit_idx, size_t num_bits)
{
    assert(bit_idx < 8);
    assert(num_bits <= 8);
    assert(byte_idx * 8 + bit_idx + num_bits <= data.size() * 8);
    // If we read e.g. num_bits=4 bits from bit_idx=6, then that means
    // we should already have read 6 bits from the first byte, so we shift those away.
    // then we take the remaining 2 upper bits.
    // and 2 are left from the next byte, which we have to shift up.
    const uint64_t bits_left = 8 - bit_idx;
    // We shift away the bits we do not want, but we might have extra bits we didn't ask for
    // (num_bits < bits_left). If (num_bits < bits_left), the branch below is not taken and the
    // final mask in the return statement will get rid of these bits.
    uint64_t v = data[byte_idx] >> bit_idx;
    if (num_bits > bits_left) {
        // We don't need to mask data here, because all the extra bits we do not want are masked
        // away in the return statement as well.
        v |= (uint64_t)data[byte_idx + 1] << bits_left;
    }
    return (uint8_t)(v & ones(num_bits));
}

static void write_bits(
    std::span<uint8_t> data, size_t byte_idx, size_t bit_idx, uint8_t v, size_t num_bits)
{
    assert(num_bits <= 8);
    assert(byte_idx * 8 + bit_idx + num_bits <= data.size() * 8);
    const uint64_t v_bits = v & ones(num_bits);
    if (bit_idx == 0) {
        data[byte_idx] = (uint8_t)v_bits;
    } else {
        const auto bits_left = 8 - bit_idx;
        // There is a similar situation going on as in read_bits. Either we only write to a single
        // byte in which case num_bits <= bits_left and we already masked num_bits of v.
        // In this case we do not have to mask away anything of v because there should not be any
        // extra bits in there.
        // If num_bits > bits_left, the extra bits will not fit into a u8 and will be truncated by
        // the cast to uint8_t.
        data[byte_idx] |= (uint8_t)(v_bits << bit_idx);
        if (num_bits > bits_left) {
            data[byte_idx + 1] = (uint8_t)(v_bits >> bits_left);
        }
    }
}

static constexpr size_t cur_byte(lizr_buffer* buf)
{
    return buf->cursor_bits / 8;
}

static constexpr size_t cur_bit(lizr_buffer* buf)
{
    return buf->cursor_bits % 8;
}

std::span<const uint8_t> input(lizr_buffer* buf)
{
    return { buf->data.input, buf->capacity_bits / 8 };
}

std::span<uint8_t> output(lizr_buffer* buf)
{
    return { buf->data.output, buf->capacity_bits / 8 };
}

EXPORT bool lizr_bits(lizr_buffer* buf, void* data, size_t data_size, size_t num_bits)
{
    if (buf->error) {
        return false;
    }
    assert((num_bits + 7) / 8 <= data_size);
    if (buf->mode == LIZR_MODE_READ) {
        if (num_bits > buf->capacity_bits - buf->cursor_bits) {
            buf->error = LIZR_ERROR_INPUT_EXHAUSTED;
            return false;
        }

        auto dst = (uint8_t*)data;
        const auto num_bytes = num_bits / 8;

        // First try a fast path (memcpy) if we are on bit 0 in src and dst
        if (cur_bit(buf) == 0 && num_bits / 8 > 0) {
            memcpy(dst, buf->data.input + cur_byte(buf), num_bytes);
            buf->cursor_bits += num_bytes * 8;
        } else if (num_bits / 8 > 0) {
            const auto num_bytes = num_bits / 8;
            for (size_t i = 0; i < num_bytes; ++i) {
                dst[i] = read_bits(input(buf), cur_byte(buf), cur_bit(buf), 8);
                buf->cursor_bits += 8;
            }
        }
        num_bits -= num_bytes * 8;

        // Then copy the remaining bits
        if (num_bits > 0) {
            assert(num_bits < 8);
            dst[num_bytes] = read_bits(input(buf), cur_byte(buf), cur_bit(buf), num_bits);
            buf->cursor_bits += num_bits;
        }

        // Like we promised in the header, we need to zero out the remaining bytes of data
        const auto bytes_written = num_bytes + (num_bits > 0 ? 1 : 0);
        if (data_size > bytes_written) {
            memset(dst + bytes_written, 0, data_size - bytes_written);
        }

        return true;
    } else {
        assert(buf->mode == LIZR_MODE_WRITE);
        if (buf->cursor_bits + num_bits > buf->capacity_bits) {
            buf->error = LIZR_ERROR_OUTPUT_FULL;
            return false;
        }

        auto src = (const uint8_t*)data;
        const auto num_bytes = num_bits / 8;

        // First try a fast path (memcpy) if we are on bit 0 in src and dst
        if (cur_bit(buf) == 0 && num_bits / 8 > 0) {
            memcpy(buf->data.output + cur_byte(buf), src, num_bytes);
            buf->cursor_bits += num_bytes * 8;
        } else if (num_bits / 8 > 0) {
            const auto num_bytes = num_bits / 8;
            for (size_t i = 0; i < num_bytes; ++i) {
                write_bits(output(buf), cur_byte(buf), cur_bit(buf), src[i], 8);
                buf->cursor_bits += 8;
            }
        }
        num_bits -= num_bytes * 8;

        // Then copy the remaining bits
        if (num_bits > 0) {
            assert(num_bits < 8);
            write_bits(output(buf), cur_byte(buf), cur_bit(buf), src[num_bytes], num_bits);
            buf->cursor_bits += num_bits;
        }

        return true;
    }
}

template <typename T>
static constexpr T min(T a, T b)
{
    return a < b ? a : b;
}

static constexpr size_t num_bytes_for_bits(size_t bits)
{
    return bits / 8 + (bits % 8 != 0);
}

EXPORT bool lizr_skip(lizr_buffer* buf, size_t num_bits)
{
    if (buf->error) {
        return false;
    }

    if (num_bits > buf->capacity_bits - buf->cursor_bits) {
        buf->error
            = buf->mode == LIZR_MODE_READ ? LIZR_ERROR_INPUT_EXHAUSTED : LIZR_ERROR_OUTPUT_FULL;
        return false;
    }

    if (buf->mode == LIZR_MODE_WRITE) {
        const auto first_new_byte = num_bytes_for_bits(buf->cursor_bits);
        const auto end_byte = num_bytes_for_bits(buf->cursor_bits + num_bits);
        if (first_new_byte < end_byte) {
            memset(buf->data.output + first_new_byte, 0, end_byte - first_new_byte);
        }
    }

    buf->cursor_bits += num_bits;
    return true;
}

EXPORT bool lizr_align_byte(lizr_buffer* buf)
{
    const auto misalignment = buf->cursor_bits % 8;
    if (misalignment) {
        return lizr_skip(buf, 8 - misalignment);
    }
    return !buf->error;
}

EXPORT bool lizr_rewind(lizr_buffer* buf, size_t new_position_bits)
{
    if (buf->error) {
        return false;
    }
    assert(new_position_bits <= buf->cursor_bits);
    if (buf->mode == LIZR_MODE_WRITE) {
        const auto old_end_byte = num_bytes_for_bits(buf->cursor_bits);
        const auto new_end_byte = num_bytes_for_bits(new_position_bits);
        const auto new_bit = new_position_bits % 8;
        if (new_bit) {
            buf->data.output[new_position_bits / 8] &= (uint8_t)ones(new_bit);
        }
        if (new_end_byte < old_end_byte) {
            memset(buf->data.output + new_end_byte, 0, old_end_byte - new_end_byte);
        }
    }
    buf->cursor_bits = new_position_bits;
    return true;
}

template <typename T>
static constexpr T clamp(T v, T min, T max)
{
    if (v < min) {
        return min;
    } else if (v > max) {
        return max;
    }
    return v;
}

EXPORT bool lizr_f32_range(lizr_buffer* buf, float* v, float min, float max, uint32_t num_bits)
{
    assert(num_bits > 0);
    assert(num_bits <= 64);
    assert(min < max);
    if (buf->mode == LIZR_MODE_READ) {
        *v = {};
        uint64_t temp;
        if (!lizr_bits(buf, &temp, sizeof(temp), num_bits)) {
            return false;
        }
        *v = (float)temp / (float)ones(num_bits) * (max - min) + min;
        return true;
    } else {
        assert(buf->mode == LIZR_MODE_WRITE);
        assert(*v >= min);
        assert(*v <= max);
        const auto t = clamp((clamp(*v, min, max) - min) / (max - min), 0.0f, 1.0f);
        auto i = (uint64_t)(t * (float)ones(num_bits));
        return lizr_bits(buf, &i, sizeof(i), num_bits);
    }
}

EXPORT bool lizr_u64_range(lizr_buffer* buf, uint64_t* v, uint64_t min, uint64_t max)
{
    assert(min <= max);
    if (buf->mode == LIZR_MODE_READ) {
        *v = {};
        uint64_t temp;
        if (!lizr_bits(buf, &temp, sizeof(temp), (size_t)std::bit_width(max - min))) {
            return false;
        }
        if (min + temp > max) {
            buf->error = LIZR_ERROR_MALFORMED_DATA;
            return false;
        }
        *v = min + temp;
        return true;
    } else {
        assert(buf->mode == LIZR_MODE_WRITE);
        assert(*v >= min);
        assert(*v <= max);
        auto temp = clamp(*v, min, max) - min;
        return lizr_bits(buf, &temp, sizeof(temp), (size_t)std::bit_width(max - min));
    }
}

EXPORT bool lizr_i64_range(lizr_buffer* buf, int64_t* v, int64_t min, int64_t max)
{
    assert(min <= max);
    // A negative value is represented as 2^64 + v and casting to unsigned
    // gives us exactly that value (defined since C++20).
    // If both v and min are negative, 2^64 cancels. If only min is negative, we get:
    // v - (2^64 + min) = v - min - 2^64, which wraps around to v - min, but
    // it's defined now because the values are unsigned.
    uint64_t temp = (uint64_t)clamp(*v, min, max) - (uint64_t)min;
    const auto ok = lizr_u64_range(buf, &temp, 0, (uint64_t)max - (uint64_t)min);
    *v = (int64_t)(temp + (uint64_t)min);
    return ok;
}

EXPORT bool lizr_bytes(lizr_buffer* buf, void* data, size_t* data_size, size_t max_size)
{
    uint64_t read_size = (uint64_t)*data_size;
    if (!lizr_u64_range(buf, &read_size, 0, max_size)) {
        return false;
    }
    if (read_size > *data_size) {
        buf->error = LIZR_ERROR_MALFORMED_DATA;
        return false;
    }
    *data_size = (size_t)read_size;
    if (!lizr_align_byte(buf)) {
        return false;
    }
    return lizr_bits(buf, data, *data_size, *data_size * 8);
}
