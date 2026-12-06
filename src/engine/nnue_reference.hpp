#pragma once

#include "types.h"

#include <array>
#include <string>
#include <vector>

// Reference inference for development. The game search continues to use its
// separately validated classical evaluation.
class NnueReference {
public:
    bool load(const std::string& path);
    float evaluate(const Position& position) const;
    double evaluate_quantized(const Position& position) const;
    bool verify_transitions(const Position& position) const;

private:
    static constexpr unsigned width = 32;
    using Accumulator = std::array<int32_t, width>;
    using Views = std::array<Accumulator, 2>;

    void refresh(const Position& position, Side side, Accumulator& accumulator) const;
    void update(const Position& before, const Position& after, Views& views) const;
    int32_t dot_scalar(const Accumulator& accumulator, unsigned offset) const;
    int32_t dot(const Accumulator& accumulator, unsigned offset) const;

    std::vector<float> parameters_;
    std::vector<int16_t> quantized_;
};
