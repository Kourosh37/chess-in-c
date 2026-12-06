#include "nnue_reference.hpp"
#include "engine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>

#if (defined(__GNUC__) || defined(__clang__)) && defined(__x86_64__)
#include <immintrin.h>
#define CHESS_NNUE_AVX2 1
#endif

namespace {
constexpr unsigned width = 32;
constexpr int scale = 512;
constexpr unsigned feature_count = 16 * 10 * 64;
constexpr unsigned parameters = (feature_count + 3) * width + 1;
constexpr unsigned bias_offset = feature_count * width;
constexpr unsigned output_offset = bias_offset + width;

uint32_t little_u32(const unsigned char* bytes)
{
    return uint32_t(bytes[0]) | uint32_t(bytes[1]) << 8 |
           uint32_t(bytes[2]) << 16 | uint32_t(bytes[3]) << 24;
}

unsigned king_bucket(const Position& position, Side view)
{
    const auto king = position.pieces[view][PIECE_KING];
    int square = 0;
    for (; square < 63 && !(king & (UINT64_C(1) << square)); ++square) {}
    if (view == SIDE_BLACK) square ^= 56;
    return unsigned(square / 16 * 4 + square % 8 / 2);
}

unsigned feature_id(Side view, unsigned bucket, int square, unsigned code)
{
    if (view == SIDE_BLACK) square ^= 56;
    const unsigned kind = (code & 7) - 1;
    const unsigned color = (code >> 3) ^ view;
    return ((bucket * 10 + color * 5 + kind) * 64) + unsigned(square);
}
#ifdef CHESS_NNUE_AVX2
__attribute__((target("avx2"))) int32_t dot_avx2(const int32_t* accumulator, const int16_t* weights)
{
    auto total = _mm256_setzero_si256();
    const auto zero = _mm256_setzero_si256();
    const auto maximum = _mm256_set1_epi32(scale);
    for (unsigned i = 0; i < width; i += 8) {
        const auto features = _mm256_loadu_si256(reinterpret_cast<const __m256i*>(accumulator + i));
        const auto clipped = _mm256_min_epi32(_mm256_max_epi32(features, zero), maximum);
        const auto weight = _mm256_cvtepi16_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(weights + i)));
        total = _mm256_add_epi32(total, _mm256_mullo_epi32(clipped, weight));
    }
    alignas(32) int32_t sums[8];
    _mm256_store_si256(reinterpret_cast<__m256i*>(sums), total);
    int32_t sum = 0;
    for (const auto lane : sums) sum += lane;
    return sum;
}
#endif

}

bool NnueReference::load(const std::string& path)
{
    std::ifstream input(path, std::ios::binary);
    std::array<unsigned char, 20> header{};
    if (!input.read(reinterpret_cast<char*>(header.data()), header.size()) ||
        std::memcmp(header.data(), "C37N", 4) != 0 ||
        little_u32(header.data() + 4) != UINT32_C(0x00010001) ||
        little_u32(header.data() + 8) != width || little_u32(header.data() + 12) != parameters) return false;

    std::vector<unsigned char> bytes(parameters * 4);
    if (!input.read(reinterpret_cast<char*>(bytes.data()), bytes.size()) ||
        input.peek() != std::char_traits<char>::eof()) return false;
    uint32_t check = UINT32_C(2166136261);
    for (const auto byte : bytes) check = (check ^ byte) * UINT32_C(16777619);
    if (check != little_u32(header.data() + 16)) return false;

    static_assert(sizeof(float) == sizeof(uint32_t) && std::numeric_limits<float>::is_iec559,
                  "Reference model needs IEEE-754 32-bit floats");
    std::vector<float> candidate(parameters);
    std::vector<int16_t> integer(parameters);
    for (unsigned i = 0; i < parameters; ++i) {
        const auto bits = little_u32(bytes.data() + 4 * i);
        std::memcpy(&candidate[i], &bits, sizeof(bits));
        if (!std::isfinite(candidate[i]) || std::abs(candidate[i]) > 32) return false;
        integer[i] = static_cast<int16_t>(std::lround(candidate[i] * scale));
    }
    parameters_ = std::move(candidate);
    quantized_ = std::move(integer);
    return true;
}

float NnueReference::evaluate(const Position& position) const
{
    if (parameters_.empty()) return 0;
    const auto us = position.side_to_move;
    const auto them = us == SIDE_WHITE ? SIDE_BLACK : SIDE_WHITE;
    float output = parameters_.back();
    for (const Side view : {us, them}) {
        std::array<float, width> activation{};
        std::copy_n(parameters_.begin() + bias_offset, width, activation.begin());
        const auto bucket = king_bucket(position, view);
        for (int square = 0; square < BOARD_SQUARES; ++square) {
            const auto code = position.squares[square];
            if (!code || (code & 7) == PIECE_KING + 1) continue;
            const auto offset = width * feature_id(view, bucket, square, code);
            for (unsigned i = 0; i < width; ++i) activation[i] += parameters_[offset + i];
        }
        const unsigned layer = output_offset + (view == us ? 0 : width);
        for (unsigned i = 0; i < width; ++i)
            output += std::clamp(activation[i], 0.0f, 1.0f) * parameters_[layer + i];
    }
    return output * 210;
}

void NnueReference::refresh(const Position& position, Side side, Accumulator& accumulator) const
{
    std::copy_n(quantized_.begin() + bias_offset, width, accumulator.begin());
    const auto bucket = king_bucket(position, side);
    for (int square = 0; square < BOARD_SQUARES; ++square) {
        const auto code = position.squares[square];
        if (!code || (code & 7) == PIECE_KING + 1) continue;
        const auto start = width * feature_id(side, bucket, square, code);
        for (unsigned i = 0; i < width; ++i) accumulator[i] += quantized_[start + i];
    }
}

void NnueReference::update(const Position& before, const Position& after, Views& views) const
{
    for (const Side side : {SIDE_WHITE, SIDE_BLACK}) {
        const auto bucket = king_bucket(after, side);
        if (king_bucket(before, side) != bucket) {
            refresh(after, side, views[side]);
            continue;
        }
        for (int square = 0; square < BOARD_SQUARES; ++square) {
            const auto prior = before.squares[square], next = after.squares[square];
            if (prior == next) continue;
            const auto apply = [&](unsigned code, int sign) {
                if (!code || (code & 7) == PIECE_KING + 1) return;
                const auto start = width * feature_id(side, bucket, square, code);
                for (unsigned i = 0; i < width; ++i) views[side][i] += sign * quantized_[start + i];
            };
            apply(prior, -1);
            apply(next, 1);
        }
    }
}

int32_t NnueReference::dot_scalar(const Accumulator& accumulator, unsigned offset) const
{
    int32_t total = 0;
    for (unsigned i = 0; i < width; ++i)
        total += std::clamp(accumulator[i], 0, scale) * quantized_[offset + i];
    return total;
}

int32_t NnueReference::dot(const Accumulator& accumulator, unsigned offset) const
{
#ifdef CHESS_NNUE_AVX2
    static const bool avx2 = __builtin_cpu_supports("avx2");
    if (avx2) return dot_avx2(accumulator.data(), quantized_.data() + offset);
#endif
    return dot_scalar(accumulator, offset);
}

double NnueReference::evaluate_quantized(const Position& position) const
{
    if (quantized_.empty()) return 0;
    Views views{};
    const auto side = position.side_to_move;
    const auto other = side == SIDE_WHITE ? SIDE_BLACK : SIDE_WHITE;
    refresh(position, side, views[side]);
    refresh(position, other, views[other]);
    // The loader limits weights to +/-32. Each clipped input is <=512.
    // 64 products and the scaled bias fit in a signed 32-bit sum.
    const auto score = dot(views[side], output_offset) +
        dot(views[other], output_offset + width) + quantized_.back() * scale;
    return score * 210.0 / (scale * scale);
}

bool NnueReference::verify_transitions(const Position& position) const
{
    if (quantized_.empty()) return false;
    Views original{};
    refresh(position, SIDE_WHITE, original[SIDE_WHITE]);
    refresh(position, SIDE_BLACK, original[SIDE_BLACK]);
    MoveList moves{};
    generate_legal_moves(&position, &moves);
    for (int i = 0; i < moves.count; ++i) {
        auto after = position;
        if (!engine_apply_move(&after, moves.moves[i])) return false;
        auto incrementally = original;
        update(position, after, incrementally);
        for (const Side side : {SIDE_WHITE, SIDE_BLACK}) {
            Accumulator rebuilt{};
            refresh(after, side, rebuilt);
            const auto offset = output_offset + (side == after.side_to_move ? 0 : width);
            if (rebuilt != incrementally[side] || dot(rebuilt, offset) != dot_scalar(rebuilt, offset))
                return false;
        }
        update(after, position, incrementally);
        if (incrementally != original) return false;
    }
    return true;
}
