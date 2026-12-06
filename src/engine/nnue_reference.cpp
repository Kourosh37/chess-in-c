#include "nnue_reference.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>

namespace {
constexpr unsigned width = 32;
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

    static_assert(sizeof(float) == sizeof(uint32_t), "Reference model needs 32-bit floats");
    std::vector<float> candidate(parameters);
    for (unsigned i = 0; i < parameters; ++i) {
        const auto bits = little_u32(bytes.data() + 4 * i);
        std::memcpy(&candidate[i], &bits, sizeof(bits));
        if (!std::isfinite(candidate[i]) || std::abs(candidate[i]) > 32) return false;
    }
    parameters_ = std::move(candidate);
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
