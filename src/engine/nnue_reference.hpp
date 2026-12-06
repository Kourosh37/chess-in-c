#pragma once

#include "types.h"

#include <string>
#include <vector>

// Reference inference for development. The game search continues to use its
// separately validated classical evaluation.
class NnueReference {
public:
    bool load(const std::string& path);
    float evaluate(const Position& position) const;

private:
    std::vector<float> parameters_;
};
