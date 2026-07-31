#pragma once

#include "lizr.h"

#ifdef __cplusplus
extern "C" {
#endif

// Please take great care to exactly replicate the topology of the delta groups in reference, delta
// write and delta read.

// Reference serialized representation (based on which the delta will be computed)
// data is caller-provided!
typedef struct lizr_delta_reference {
    uint8_t* data;
    size_t data_capacity;
    // these will be filled in by the reference writer
    size_t size_bits;
    size_t group_count;
} lizr_delta_reference;

typedef enum lizr_delta_mode {
    LIZR_DELTA_INIT = 0,
    LIZR_DELTA_PASSTHROUGH,
    LIZR_DELTA_REFERENCE_WRITE,
    LIZR_DELTA_WRITE,
    LIZR_DELTA_READ,
} lizr_delta_mode;

typedef struct lizr_delta_group {
    size_t begin_bit;
    bool changed; // This group or a child differed
} lizr_delta_group;

typedef struct lizr_delta {
    lizr_delta_mode mode;
    lizr_buffer* buffer;
    lizr_buffer ref_buf; // reads reference or writes reference
    lizr_delta_reference* wref;
    const lizr_delta_reference* rref;
    size_t current_group_idx;

    // Caller-provided
    lizr_delta_group* groups;
    size_t group_capacity;
    size_t group_count;
} lizr_delta;

// Don't like this interface, can't come up with something better.
lizr_delta lizr_delta_create(lizr_delta_group* groups, size_t group_capacity);

// After creating a delta, call one of these to initialize!
void lizr_delta_init_passthrough(lizr_delta* delta, lizr_buffer* buffer);
void lizr_delta_init_reference_writer(lizr_delta* delta, lizr_delta_reference* ref);
void lizr_delta_init_writer(
    lizr_delta* delta, lizr_buffer* delta_output, const lizr_delta_reference* ref);
void lizr_delta_init_reader(
    lizr_delta* delta, lizr_buffer* delta_input, const lizr_delta_reference* ref);

void lizr_delta_group_push(lizr_delta* delta);
void lizr_delta_group_pop(lizr_delta* delta);
bool lizr_delta_finish(lizr_delta* delta);

// Duplicated lizr_buffer API for lizr_delta
bool lizr_delta_bits(lizr_delta* delta, void* data, size_t data_size, size_t num_bits);
// This works slightly differently than lizr_align_byte.
// This ensures the data of the next call will be aligned to a full byte (8 bits).
// A group push or pop will influence cursor alignment, so do not push/pop between this call and the
// data call.
bool lizr_delta_align_byte_next(lizr_delta* delta);
bool lizr_delta_f32_range(lizr_delta* delta, float* value, float min, float max, uint32_t num_bits);
bool lizr_delta_u64_range(lizr_delta* delta, uint64_t* value, uint64_t min, uint64_t max);
bool lizr_delta_i64_range(lizr_delta* delta, int64_t* value, int64_t min, int64_t max);

#ifdef __cplusplus
}
#endif

/*struct vec2 {
    float x, y;
};

struct Player {
    std::string name;
    float postition[3];
    float velocity[3];
    bool alive;
};

bool serialize(lizr_buffer& buf, vec2& v)
{
    lizr::val(buf, v.x);
    lizr::val(buf, v.y);
}

bool serialize(lizr_buffer& buf, std::string& str, size_t max_size)
{
    uint64_t size = str.size();
    lizr::val(buf, size, 0, max_size);
    lizr_align_byte(&buf);
    str.resize(size); // no-op in read mode
    return lizr_bits(buf, str.data(), str.size(), str.size() * 8);
}

bool serialize(lizr_buffer& buf, Player& player)
{
    lizr::val(buf, player.name);
    lizr::val(buf, position);
    lizr::val(buf, velocity);
    lizr::val(buf, alive);
}

void f()
{
    diffr = lizr_diff_serializer(buf, reference, reference_size);
    lizr_push_diff_group(diffr);
    // read: read a bit from buf, if true: skip reference for every serialize call and read from
    // buf, if false, read from reference instead write: write a 1 diff bit and serialize normally,
    // advance reference
    lizr_pop_diff_group(diffr);
    // write: check serialized against reference, if identical, seek back and write a 0 diff bit
}*/