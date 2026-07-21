// This is all AI-generated (Claude Sonnet). They all just passed, but it's better than nothing.
// I would not write this myself.

#include "lizr.hpp"

#ifdef NDEBUG
#error "lizr tests rely on assert(); build without NDEBUG"
#endif

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>

namespace {

void test_writer_reader_construction()
{
    uint8_t buf[16] = {};

    auto w = lizr_writer(buf, sizeof(buf));
    assert(w.mode == LIZR_MODE_WRITE);
    assert(w.error == LIZR_ERROR_NONE);
    assert(w.cursor_bits == 0);
    assert(w.capacity_bits == sizeof(buf) * 8);

    auto r = lizr_reader(buf, sizeof(buf));
    assert(r.mode == LIZR_MODE_READ);
    assert(r.error == LIZR_ERROR_NONE);
    assert(r.cursor_bits == 0);
    assert(r.capacity_bits == sizeof(buf) * 8);
}

void test_bits_aligned_roundtrip()
{
    uint8_t buf[16] = {};
    auto w = lizr_writer(buf, sizeof(buf));
    uint8_t a = 0xAB;
    uint16_t b = 0x1234;
    uint32_t c = 0xDEADBEEFu;
    uint64_t d = 0x0123456789ABCDEFull;
    assert(lizr_u8(&w, &a));
    assert(lizr_u16(&w, &b));
    assert(lizr_u32(&w, &c));
    assert(lizr_u64(&w, &d));
    assert(w.error == LIZR_ERROR_NONE);
    assert(w.cursor_bits == (1 + 2 + 4 + 8) * 8);

    auto r = lizr_reader(buf, sizeof(buf));
    uint8_t a2 = 0;
    uint16_t b2 = 0;
    uint32_t c2 = 0;
    uint64_t d2 = 0;
    assert(lizr_u8(&r, &a2));
    assert(lizr_u16(&r, &b2));
    assert(lizr_u32(&r, &c2));
    assert(lizr_u64(&r, &d2));
    assert(r.error == LIZR_ERROR_NONE);
    assert(a == a2);
    assert(b == b2);
    assert(c == c2);
    assert(d == d2);
}

void test_bits_unaligned_roundtrip()
{
    // A leading bool knocks every following field off a byte boundary, forcing the
    // multi-byte fields through the unaligned (non-memcpy) path in both directions.
    uint8_t buf[32] = {};
    auto w = lizr_writer(buf, sizeof(buf));
    bool flag = true;
    uint32_t val32 = 0xCAFEBABEu;
    uint64_t val64 = 0xFEEDFACECAFEBEEFull;
    uint16_t val16 = 0xBEEF;
    assert(lizr_bool(&w, &flag));
    assert(lizr_u32(&w, &val32));
    assert(lizr_u64(&w, &val64));
    assert(lizr_u16(&w, &val16));

    auto r = lizr_reader(buf, sizeof(buf));
    bool flag2 = false;
    uint32_t val32_2 = 0;
    uint64_t val64_2 = 0;
    uint16_t val16_2 = 0;
    assert(lizr_bool(&r, &flag2));
    assert(lizr_u32(&r, &val32_2));
    assert(lizr_u64(&r, &val64_2));
    assert(lizr_u16(&r, &val16_2));
    assert(flag == flag2);
    assert(val32 == val32_2);
    assert(val64 == val64_2);
    assert(val16 == val16_2);
}

void test_bits_many_small_fields()
{
    // Stress read_bits/write_bits by crossing byte boundaries repeatedly with
    // sub-byte fields.
    uint8_t buf[16] = {};
    auto w = lizr_writer(buf, sizeof(buf));
    uint64_t values[20];
    for (int i = 0; i < 20; ++i) {
        values[i] = (uint64_t)(i * 7 % 5); // 0..4, fits in 3 bits
        uint64_t v = values[i];
        assert(lizr_bits(&w, &v, sizeof(v), 3));
    }
    assert(w.error == LIZR_ERROR_NONE);

    auto r = lizr_reader(buf, sizeof(buf));
    for (int i = 0; i < 20; ++i) {
        uint64_t v = 0xFFFFFFFFFFFFFFFFull;
        assert(lizr_bits(&r, &v, sizeof(v), 3));
        assert(v == values[i]);
    }
}

void test_bits_zero_fill()
{
    // A width that is an exact multiple of 8 skips the trailing-partial-byte path
    // entirely, which is exactly the case that used to leave a hole between the
    // real data and the zeroed tail.
    {
        uint8_t buf[8] = {};
        auto w = lizr_writer(buf, sizeof(buf));
        uint64_t v16 = 0x1234;
        assert(lizr_bits(&w, &v16, sizeof(v16), 16));

        auto r = lizr_reader(buf, sizeof(buf));
        uint64_t out = 0xFFFFFFFFFFFFFFFFull;
        assert(lizr_bits(&r, &out, sizeof(out), 16));
        assert(out == 0x1234);
    }

    // Same check for a width that does leave a genuine trailing partial byte.
    {
        uint8_t buf[8] = {};
        auto w = lizr_writer(buf, sizeof(buf));
        uint64_t v20 = 0xABCDE;
        assert(lizr_bits(&w, &v20, sizeof(v20), 20));

        auto r = lizr_reader(buf, sizeof(buf));
        uint64_t out = 0xFFFFFFFFFFFFFFFFull;
        assert(lizr_bits(&r, &out, sizeof(out), 20));
        assert(out == 0xABCDE);
    }
}

void test_bits_errors_are_sticky()
{
    uint8_t buf[4] = {};
    auto w = lizr_writer(buf, sizeof(buf));
    uint32_t a = 1;
    assert(lizr_u32(&w, &a)); // fills the buffer exactly
    uint32_t b = 2;
    assert(!lizr_u32(&w, &b)); // no room left
    assert(w.error == LIZR_ERROR_OUTPUT_FULL);
    size_t cursor_after_error = w.cursor_bits;
    uint8_t z = 0;
    assert(!lizr_u8(&w, &z)); // sticky: fails immediately, doesn't touch the cursor
    assert(w.cursor_bits == cursor_after_error);

    auto r = lizr_reader(buf, sizeof(buf));
    uint32_t c = 0;
    assert(lizr_u32(&r, &c));
    uint32_t d = 0;
    assert(!lizr_u32(&r, &d));
    assert(r.error == LIZR_ERROR_INPUT_EXHAUSTED);
    size_t rcursor_after_error = r.cursor_bits;
    assert(!lizr_u8(&r, &z));
    assert(r.cursor_bits == rcursor_after_error);
}

void test_skip_reader()
{
    uint8_t buf[4] = {};
    auto w = lizr_writer(buf, sizeof(buf));
    uint8_t prefix = 5;
    uint8_t ignored = 0x55;
    uint8_t suffix = 0x2A;
    assert(lizr_bits(&w, &prefix, sizeof(prefix), 3));
    assert(lizr_bits(&w, &ignored, sizeof(ignored), 7));
    assert(lizr_bits(&w, &suffix, sizeof(suffix), 6));

    auto r = lizr_reader(buf, sizeof(buf));
    uint8_t prefix_out = 0;
    uint8_t suffix_out = 0;
    assert(lizr_bits(&r, &prefix_out, sizeof(prefix_out), 3));
    assert(prefix_out == prefix);
    assert(lizr_skip(&r, 7));
    assert(r.cursor_bits == 10);
    assert(lizr_bits(&r, &suffix_out, sizeof(suffix_out), 6));
    assert(suffix_out == suffix);

    // A zero-length skip is a successful no-op.
    assert(lizr_skip(&r, 0));
    assert(r.cursor_bits == 16);

    // Skipping exactly to the end of the input is allowed.
    assert(lizr_skip(&r, 16));
    assert(r.cursor_bits == r.capacity_bits);
}

void test_skip_writer_zero_fills()
{
    // Keep the skip entirely within an already-started byte.
    {
        uint8_t buf[1] = { 0xFF };
        auto w = lizr_writer(buf, sizeof(buf));
        uint8_t prefix = 5;
        uint8_t suffix = 7;
        assert(lizr_bits(&w, &prefix, sizeof(prefix), 3));
        assert(lizr_skip(&w, 2));
        assert(w.cursor_bits == 5);
        assert(lizr_bits(&w, &suffix, sizeof(suffix), 3));
        assert(w.cursor_bits == 8);
        assert(buf[0] == 0xE5);
    }

    // Cover whole skipped bytes as well as a partial byte at the end.
    {
        uint8_t buf[4];
        memset(buf, 0xFF, sizeof(buf));
        auto w = lizr_writer(buf, sizeof(buf));
        uint8_t prefix = 0xAB;
        uint8_t suffix = 0x1F;
        assert(lizr_u8(&w, &prefix));
        assert(lizr_skip(&w, 11));
        assert(w.cursor_bits == 19);
        assert(lizr_bits(&w, &suffix, sizeof(suffix), 5));
        assert(w.cursor_bits == 24);

        assert(buf[0] == 0xAB);
        assert(buf[1] == 0x00);
        assert(buf[2] == 0xF8);
        assert(buf[3] == 0xFF);
    }

    uint8_t buf[1] = { 0xA5 };
    auto w = lizr_writer(buf, sizeof(buf));
    assert(lizr_skip(&w, 0));
    assert(w.cursor_bits == 0);
    assert(buf[0] == 0xA5);
}

void test_skip_errors_are_sticky()
{
    const uint8_t input[1] = {};
    auto r = lizr_reader(input, sizeof(input));
    assert(!lizr_skip(&r, 9));
    assert(r.error == LIZR_ERROR_INPUT_EXHAUSTED);
    assert(r.cursor_bits == 0);
    assert(!lizr_skip(&r, 0));
    assert(r.cursor_bits == 0);

    uint8_t output[1] = {};
    auto w = lizr_writer(output, sizeof(output));
    assert(!lizr_skip(&w, 9));
    assert(w.error == LIZR_ERROR_OUTPUT_FULL);
    assert(w.cursor_bits == 0);
    assert(!lizr_skip(&w, 0));
    assert(w.cursor_bits == 0);
}

void test_rewind_reader()
{
    uint8_t buf[4] = {};
    auto w = lizr_writer(buf, sizeof(buf));
    uint8_t prefix = 5;
    uint16_t middle = 0x2D3;
    uint8_t tail = 0xB;
    assert(lizr_bits(&w, &prefix, sizeof(prefix), 3));
    assert(lizr_bits(&w, &middle, sizeof(middle), 10));
    assert(lizr_bits(&w, &tail, sizeof(tail), 4));

    auto r = lizr_reader(buf, sizeof(buf));
    uint8_t prefix_out = 0;
    uint16_t middle_out = 0;
    uint8_t tail_out = 0;
    assert(lizr_bits(&r, &prefix_out, sizeof(prefix_out), 3));
    assert(lizr_bits(&r, &middle_out, sizeof(middle_out), 10));
    assert(prefix_out == prefix);
    assert(middle_out == middle);
    assert(r.cursor_bits == 13);

    assert(lizr_bits(&r, &tail_out, sizeof(tail_out), 4));
    assert(tail_out == tail);
    assert(lizr_rewind(&r, 13));
    assert(r.cursor_bits == 13);
    tail_out = 0;
    assert(lizr_bits(&r, &tail_out, sizeof(tail_out), 4));
    assert(tail_out == tail);

    assert(lizr_rewind(&r, 3));
    middle_out = 0;
    assert(lizr_bits(&r, &middle_out, sizeof(middle_out), 10));
    assert(middle_out == middle);

    assert(lizr_rewind(&r, 0));
    prefix_out = 0;
    assert(lizr_bits(&r, &prefix_out, sizeof(prefix_out), 3));
    assert(prefix_out == prefix);
}

void test_rewind_writer_truncates()
{
    // Rewind to the middle of a byte, then replace the truncated bits.
    {
        uint8_t buf[4] = {};
        auto w = lizr_writer(buf, sizeof(buf));
        uint32_t original = 0x00ABCDEF;
        assert(lizr_bits(&w, &original, sizeof(original), 24));
        assert(lizr_rewind(&w, 10));
        assert(w.cursor_bits == 10);
        assert(buf[0] == 0xEF);
        assert(buf[1] == 0x01);
        assert(buf[2] == 0x00);

        uint8_t replacement = 0x2A;
        uint8_t tail = 0x5C;
        assert(lizr_bits(&w, &replacement, sizeof(replacement), 6));
        assert(lizr_u8(&w, &tail));
        assert(w.cursor_bits == 24);

        auto r = lizr_reader(buf, 3);
        uint16_t retained = 0;
        uint8_t replacement_out = 0;
        uint8_t tail_out = 0;
        assert(lizr_bits(&r, &retained, sizeof(retained), 10));
        assert(lizr_bits(&r, &replacement_out, sizeof(replacement_out), 6));
        assert(lizr_u8(&r, &tail_out));
        assert(retained == (original & 0x3FF));
        assert(replacement_out == replacement);
        assert(tail_out == tail);
    }

    // Rewind on a byte boundary, including all the way back to the start.
    {
        uint8_t buf[4] = {};
        auto w = lizr_writer(buf, sizeof(buf));
        uint32_t original = 0xDEADBEEF;
        assert(lizr_u32(&w, &original));
        assert(lizr_rewind(&w, 8));
        assert(w.cursor_bits == 8);
        assert(buf[0] == 0xEF);
        assert(buf[1] == 0x00);
        assert(buf[2] == 0x00);
        assert(buf[3] == 0x00);

        assert(lizr_rewind(&w, 0));
        assert(w.cursor_bits == 0);
        for (uint8_t byte : buf) {
            assert(byte == 0);
        }
    }
}

void test_align_byte()
{
    uint8_t buf[8] = {};
    auto w = lizr_writer(buf, sizeof(buf));
    bool flag = true;
    assert(lizr_bool(&w, &flag));
    assert(w.cursor_bits == 1);
    assert(lizr_align_byte(&w));
    assert(w.cursor_bits == 8);

    // Already on a byte boundary: aligning again must be a no-op.
    size_t before = w.cursor_bits;
    assert(lizr_align_byte(&w));
    assert(w.cursor_bits == before);
}

void test_f32_range_roundtrip()
{
    uint8_t buf[16] = {};
    auto w = lizr_writer(buf, sizeof(buf));
    const float values[] = { 0.0f, 1.0f, 0.5f, 0.25f, 0.999f };
    constexpr uint32_t num_bits = 12;
    for (float v : values) {
        assert(lizr_f32_range(&w, &v, 0.0f, 1.0f, num_bits));
    }

    auto r = lizr_reader(buf, sizeof(buf));
    const float step = 1.0f / (float)((1u << num_bits) - 1);
    for (float expected : values) {
        float v = -1.0f;
        assert(lizr_f32_range(&r, &v, 0.0f, 1.0f, num_bits));
        assert(v >= expected - step && v <= expected + step);
    }
}

void test_u64_range_roundtrip()
{
    uint8_t buf[16] = {};
    auto w = lizr_writer(buf, sizeof(buf));
    const uint64_t values[] = { 0, 1, 10, 19, 20 };
    for (uint64_t v : values) {
        uint64_t vv = v;
        assert(lizr_u64_range(&w, &vv, 0, 20));
    }

    auto r = lizr_reader(buf, sizeof(buf));
    for (uint64_t expected : values) {
        uint64_t v = 0;
        assert(lizr_u64_range(&r, &v, 0, 20));
        assert(v == expected);
    }
}

void test_u64_range_degenerate()
{
    // min == max needs zero bits and always decodes back to that single value.
    uint8_t buf[4] = {};
    auto w = lizr_writer(buf, sizeof(buf));
    uint64_t v = 42;
    assert(lizr_u64_range(&w, &v, 42, 42));
    assert(w.cursor_bits == 0);

    auto r = lizr_reader(buf, sizeof(buf));
    uint64_t out = 0;
    assert(lizr_u64_range(&r, &out, 42, 42));
    assert(out == 42);
    assert(r.cursor_bits == 0);
}

void test_u64_range_malformed_data()
{
    // Craft a raw value that fits the bit width used for [0, 20] (5 bits, so up to
    // 31 is representable) but is out of the declared range.
    uint8_t buf[4] = {};
    auto w = lizr_writer(buf, sizeof(buf));
    uint64_t raw = 31;
    assert(lizr_bits(&w, &raw, sizeof(raw), 5));

    auto r = lizr_reader(buf, sizeof(buf));
    uint64_t v = 0;
    assert(!lizr_u64_range(&r, &v, 0, 20));
    assert(r.error == LIZR_ERROR_MALFORMED_DATA);
}

void test_i64_range_roundtrip()
{
    uint8_t buf[32] = {};
    auto w = lizr_writer(buf, sizeof(buf));
    const int64_t values[] = { -100, -1, 0, 1, 100 };
    for (int64_t v : values) {
        int64_t vv = v;
        assert(lizr_i64_range(&w, &vv, -100, 100));
    }

    auto r = lizr_reader(buf, sizeof(buf));
    for (int64_t expected : values) {
        int64_t v = 0;
        assert(lizr_i64_range(&r, &v, -100, 100));
        assert(v == expected);
    }
}

void test_i64_range_extreme_span()
{
    // A range this wide is exactly what would trip signed overflow if max - min
    // were computed in int64_t instead of uint64_t.
    uint8_t buf[48] = {};
    auto w = lizr_writer(buf, sizeof(buf));
    const int64_t min = std::numeric_limits<int64_t>::min();
    const int64_t max = std::numeric_limits<int64_t>::max();
    const int64_t values[] = { min, -1, 0, 1, max };
    for (int64_t v : values) {
        int64_t vv = v;
        assert(lizr_i64_range(&w, &vv, min, max));
    }

    auto r = lizr_reader(buf, sizeof(buf));
    for (int64_t expected : values) {
        int64_t v = 0;
        assert(lizr_i64_range(&r, &v, min, max));
        assert(v == expected);
    }
}

void test_bytes_roundtrip()
{
    const char text[] = "hello, lizr!";
    uint8_t src[sizeof(text)];
    memcpy(src, text, sizeof(text));

    uint8_t buf[32] = {};
    auto w = lizr_writer(buf, sizeof(buf));
    size_t size = sizeof(src);
    assert(lizr_bytes(&w, src, &size, 32));

    uint8_t dst[32];
    memset(dst, 0xFF, sizeof(dst));
    auto r = lizr_reader(buf, sizeof(buf));
    size_t out_size = sizeof(dst);
    assert(lizr_bytes(&r, dst, &out_size, 32));
    assert(out_size == sizeof(src));
    assert(memcmp(src, dst, sizeof(src)) == 0);
}

void test_bytes_capacity_exceeded()
{
    uint8_t src[10];
    for (uint8_t i = 0; i < 10; ++i) {
        src[i] = i;
    }

    uint8_t buf[32] = {};
    auto w = lizr_writer(buf, sizeof(buf));
    size_t size = sizeof(src);
    assert(lizr_bytes(&w, src, &size, 20));

    uint8_t dst[5];
    auto r = lizr_reader(buf, sizeof(buf));
    size_t capacity = sizeof(dst);
    assert(!lizr_bytes(&r, dst, &capacity, 20));
    assert(r.error == LIZR_ERROR_MALFORMED_DATA);
}

enum class test_color : uint8_t {
    red,
    green,
    blue,
};

struct test_point {
    int32_t x;
    int32_t y;
};

bool serialize(lizr_buffer& buf, test_point& p)
{
    if (!lizr::val(buf, p.x)) {
        return false;
    }
    return lizr::val(buf, p.y);
}

void test_cpp_val_overloads()
{
    uint8_t buf[64] = {};
    auto w = lizr_writer(buf, sizeof(buf));

    uint32_t u = 123456789;
    int32_t i = -42;
    float f = 3.5f;
    test_color color_ranged = test_color::green;
    test_color color_plain = test_color::blue;
    test_point point { 7, -7 };
    int32_t arr[4] = { 1, 2, 3, 4 };
    size_t arr_count = 4;

    assert(lizr::val(w, u));
    assert(lizr::val(w, i));
    assert(lizr::val(w, f));
    assert(lizr::val(w, color_ranged, test_color::blue));
    assert(lizr::val(w, color_plain));
    assert(lizr::val(w, point));
    assert(lizr::val(w, arr, &arr_count, 8));

    auto r = lizr_reader(buf, sizeof(buf));
    uint32_t u2 = 0;
    int32_t i2 = 0;
    float f2 = 0.0f;
    test_color color_ranged2 = test_color::red;
    test_color color_plain2 = test_color::red;
    test_point point2 { 0, 0 };
    int32_t arr2[8] = {};
    size_t arr2_count = 0;

    assert(lizr::val(r, u2));
    assert(lizr::val(r, i2));
    assert(lizr::val(r, f2));
    assert(lizr::val(r, color_ranged2, test_color::blue));
    assert(lizr::val(r, color_plain2));
    assert(lizr::val(r, point2));
    assert(lizr::val(r, arr2, &arr2_count, 8));

    assert(u == u2);
    assert(i == i2);
    assert(f == f2);
    assert(color_ranged == color_ranged2);
    assert(color_plain == color_plain2);
    assert(point.x == point2.x && point.y == point2.y);
    assert(arr_count == arr2_count);
    for (size_t k = 0; k < arr_count; ++k) {
        assert(arr[k] == arr2[k]);
    }
}

}

int main()
{
    test_writer_reader_construction();
    test_bits_aligned_roundtrip();
    test_bits_unaligned_roundtrip();
    test_bits_many_small_fields();
    test_bits_zero_fill();
    test_bits_errors_are_sticky();
    test_skip_reader();
    test_skip_writer_zero_fills();
    test_skip_errors_are_sticky();
    test_rewind_reader();
    test_rewind_writer_truncates();
    test_align_byte();
    test_f32_range_roundtrip();
    test_u64_range_roundtrip();
    test_u64_range_degenerate();
    test_u64_range_malformed_data();
    test_i64_range_roundtrip();
    test_i64_range_extreme_span();
    test_bytes_roundtrip();
    test_bytes_capacity_exceeded();
    test_cpp_val_overloads();

    printf("All lizr tests passed.\n");
    return 0;
}
