#include "lizr_delta.h"

#include <cassert>
#include <cstdio>
#include <span>

#include "export.h"

EXPORT lizr_delta lizr_delta_create(lizr_delta_group* groups, size_t group_capacity)
{
    return { .groups = groups, .group_capacity = group_capacity };
}

EXPORT void lizr_delta_init_passthrough(lizr_delta* delta, lizr_buffer* buffer)
{
    delta->mode = LIZR_DELTA_PASSTHROUGH;
    delta->buffer = buffer;
    delta->current_group_idx = SIZE_MAX;
}

EXPORT void lizr_delta_init_reference_writer(lizr_delta* delta, lizr_delta_reference* ref)
{
    delta->mode = LIZR_DELTA_REFERENCE_WRITE;
    delta->wref = ref;
    delta->wref->size_bits = 0;
    delta->wref->group_count = 0;
    delta->ref_buf = lizr_writer(ref->data, ref->data_capacity);
    delta->current_group_idx = SIZE_MAX;
}

EXPORT void lizr_delta_init_writer(
    lizr_delta* delta, lizr_buffer* delta_output, const lizr_delta_reference* ref)
{
    delta->mode = LIZR_DELTA_WRITE;
    delta->buffer = delta_output;
    delta->rref = ref;
    delta->ref_buf = lizr_reader(ref->data, ref->data_capacity);
    delta->current_group_idx = 0; // We use this to count ref group idx
}

EXPORT void lizr_delta_init_reader(
    lizr_delta* delta, lizr_buffer* delta_input, const lizr_delta_reference* ref)
{
    delta->mode = LIZR_DELTA_READ;
    delta->buffer = delta_input;
    delta->rref = ref;
    delta->ref_buf = lizr_reader(ref->data, ref->data_capacity);
    delta->current_group_idx = 0;
}

EXPORT void lizr_delta_group_push(lizr_delta* delta)
{
    if (delta->mode == LIZR_DELTA_REFERENCE_WRITE) {
        assert(delta->wref);
        delta->wref->group_count++;
        delta->group_count++;
    } else if (delta->mode == LIZR_DELTA_WRITE) {
        // Writing out the delta, we assume that there is a diff, so we write out a one
        // and the serialized state.
        // Later in pop we will fix it up.
        assert(delta->group_count < delta->group_capacity);
        delta->groups[delta->group_count++] = {
            .begin_bit = delta->buffer->cursor_bits,
        };
        bool one = true;
        lizr_bits(delta->buffer, &one, sizeof(one), 1);
        delta->current_group_idx++;
    } else if (delta->mode == LIZR_DELTA_READ) {
        assert(delta->group_count < delta->group_capacity);
        bool changed = false;
        if (delta->group_count == 0 || delta->groups[delta->group_count - 1].changed) {
            // Only read the changed bit if the parent is changed, because there will be
            // no changed bit for the child if the parent is unchanged.
            lizr_bits(delta->buffer, &changed, sizeof(changed), 1);
        }
        delta->groups[delta->group_count++] = {
            .changed = changed,
        };
        delta->current_group_idx++;
    }
}

EXPORT void lizr_delta_group_pop(lizr_delta* delta)
{
    if (delta->mode == LIZR_DELTA_REFERENCE_WRITE) {
        assert(delta->group_count > 0);
        delta->group_count--;
    } else if (delta->mode == LIZR_DELTA_WRITE) {
        assert(delta->group_count > 0);
        auto& group = delta->groups[delta->group_count - 1];
        if (!group.changed) {
            lizr_rewind(delta->buffer, group.begin_bit);
            bool zero = false;
            lizr_bits(delta->buffer, &zero, sizeof(zero), 1);
        }
        delta->group_count--;
    } else if (delta->mode == LIZR_DELTA_READ) {
        assert(delta->group_count > 0);
        delta->group_count--;
    }
}

EXPORT bool lizr_delta_finish(lizr_delta* delta)
{
    if (delta->mode == LIZR_DELTA_REFERENCE_WRITE) {
        delta->wref->size_bits = delta->ref_buf.cursor_bits;
        return !delta->ref_buf.error && delta->group_count == 0;
    } else if (delta->mode == LIZR_DELTA_WRITE || delta->mode == LIZR_DELTA_READ) {
        if (delta->current_group_idx != delta->rref->group_count
            || delta->ref_buf.cursor_bits != delta->rref->size_bits) {
            return false;
        }
    }
    return !delta->buffer->error && delta->group_count == 0;
}

uint8_t read_bits(std::span<const uint8_t> data, size_t bit_position, size_t num_bits);

static bool check_diff(std::span<const uint8_t> ldata, size_t lcursor,
    std::span<const uint8_t> rdata, size_t rcursor, size_t num_bits)
{
    assert(lcursor <= ldata.size() * 8);
    assert(rcursor <= rdata.size() * 8);
    if (ldata.size() * 8 - lcursor < num_bits || rdata.size() * 8 - rcursor < num_bits) {
        return true;
    }
    const auto whole_bytes = num_bits / 8;
    const auto remaining_bits = num_bits % 8;
    for (size_t i = 0; i < whole_bytes; ++i) {
        const auto l = read_bits(ldata, lcursor + i * 8, 8);
        const auto r = read_bits(rdata, rcursor + i * 8, 8);
        if (l != r) {
            return true;
        }
    }
    if (remaining_bits) {
        const auto l = read_bits(ldata, lcursor + whole_bytes * 8, remaining_bits);
        const auto r = read_bits(rdata, rcursor + whole_bytes * 8, remaining_bits);
        return l != r;
    }
    return false;
}

static lizr_buffer* get_buffer(lizr_delta* delta)
{
    switch (delta->mode) {
    case LIZR_DELTA_PASSTHROUGH:
        return delta->buffer;
    case LIZR_DELTA_REFERENCE_WRITE:
        return &delta->ref_buf;
    case LIZR_DELTA_WRITE:
        return delta->buffer;
    case LIZR_DELTA_READ:
        // Outside of any group, there is no changed bit and we treat it as changed
        if (delta->group_count == 0 || delta->groups[delta->group_count - 1].changed) {
            return delta->buffer;
        } else {
            return &delta->ref_buf;
        }
    default:
        return {};
    }
}

static constexpr size_t num_bytes_for_bits(size_t bits)
{
    return bits / 8 + (bits % 8 != 0);
}

static void finish_io(lizr_delta* delta, size_t old_cursor)
{
    if (delta->mode == LIZR_DELTA_WRITE) {
        assert(delta->buffer->cursor_bits >= old_cursor);
        const auto num_bits = delta->buffer->cursor_bits - old_cursor;
        const std::span<const uint8_t> buffer
            = { delta->buffer->data.output, num_bytes_for_bits(delta->buffer->capacity_bits) };
        const std::span<const uint8_t> ref
            = { delta->ref_buf.data.input, num_bytes_for_bits(delta->ref_buf.capacity_bits) };
        // Mark current group and all parents changed
        if (check_diff(buffer, old_cursor, ref, delta->ref_buf.cursor_bits, num_bits)) {
            for (size_t i = 0; i < delta->group_count; ++i) {
                delta->groups[i].changed = true;
            }
        }
        delta->ref_buf.cursor_bits += num_bits;
    } else if (delta->mode == LIZR_DELTA_READ) {
        if (delta->group_count == 0 || delta->groups[delta->group_count - 1].changed) {
            assert(delta->buffer->cursor_bits >= old_cursor);
            const auto num_bits = delta->buffer->cursor_bits - old_cursor;
            delta->ref_buf.cursor_bits += num_bits;
        }
    }
}

EXPORT bool lizr_delta_bits(lizr_delta* delta, void* data, size_t data_size, size_t num_bits)
{
    auto buffer = get_buffer(delta);
    const auto old_cursor = buffer->cursor_bits;
    if (!lizr_bits(buffer, data, data_size, num_bits)) {
        return false;
    }
    finish_io(delta, old_cursor);
    return true;
}

EXPORT bool lizr_delta_align_byte_next(lizr_delta* delta)
{
    if (delta->mode == LIZR_DELTA_PASSTHROUGH) {
        return lizr_align_byte(delta->buffer);
    } else if (delta->mode == LIZR_DELTA_REFERENCE_WRITE) {
        return lizr_align_byte(&delta->ref_buf);
    } else if (delta->mode == LIZR_DELTA_WRITE) {
        return lizr_align_byte(&delta->ref_buf) && lizr_align_byte(delta->buffer);
    } else if (delta->mode == LIZR_DELTA_READ) {
        if (!lizr_align_byte(&delta->ref_buf)) {
            return false;
        }
        // We only align the delta buffer if the group is changed, because if a group was not
        // changed, the whole group collapsed into a single (false) changed bit, i.e. the align
        // calls inside the group were rewound and should be ignored now.
        if (delta->group_count == 0 || delta->groups[delta->group_count - 1].changed) {
            return lizr_align_byte(delta->buffer);
        }
        return true;
    }
    return false;
}

EXPORT bool lizr_delta_f32_range(
    lizr_delta* delta, float* value, float min, float max, uint32_t num_bits)
{
    auto buffer = get_buffer(delta);
    const auto old_cursor = buffer->cursor_bits;
    if (!lizr_f32_range(buffer, value, min, max, num_bits)) {
        return false;
    }
    finish_io(delta, old_cursor);
    return true;
}

EXPORT bool lizr_delta_u64_range(lizr_delta* delta, uint64_t* value, uint64_t min, uint64_t max)
{
    auto buffer = get_buffer(delta);
    const auto old_cursor = buffer->cursor_bits;
    if (!lizr_u64_range(buffer, value, min, max)) {
        return false;
    }
    finish_io(delta, old_cursor);
    return true;
}

EXPORT bool lizr_delta_i64_range(lizr_delta* delta, int64_t* value, int64_t min, int64_t max)
{
    auto buffer = get_buffer(delta);
    const auto old_cursor = buffer->cursor_bits;
    if (!lizr_i64_range(buffer, value, min, max)) {
        return false;
    }
    finish_io(delta, old_cursor);
    return true;
}
