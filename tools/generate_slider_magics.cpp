#include "../src/engine/sliding_attacks.hpp"

#include <array>
#include <cstdio>

int main()
{
    uint64_t state = UINT64_C(0xe1576c8ef547aff1);
    const auto random = [&] {
        state ^= state >> 12;
        state ^= state << 25;
        state ^= state >> 27;
        return state * UINT64_C(0x2545f4914f6cdd1d);
    };

    for (int bishop = 0; bishop < 2; ++bishop) {
        std::puts(bishop ? "constexpr uint64_t bishop_magics[64] = {" : "constexpr uint64_t rook_magics[64] = {");
        for (int square = 0; square < 64; ++square) {
            const auto mask = sliding::rays(square, 0, bishop, true);
            int bits = 0;
            for (auto bb = mask; bb; bb &= bb - 1) ++bits;
            const auto count = 1U << bits;
            std::array<uint64_t, 4096> samples{}, answers{}, used{};
            std::array<unsigned, 4096> tested{};
            for (unsigned index = 0; index < count; ++index) {
                answers[index] = sliding::rays(square, samples[index], bishop);
                if (index + 1 < count) samples[index + 1] = (samples[index] - mask) & mask;
            }
            unsigned generation = 0;
            for (;;) {
                const auto first = random(), second = random(), third = random();
                const auto magic = first & second & third;
                ++generation;
                bool valid = true;
                for (unsigned index = 0; index < count; ++index) {
                    const auto key = (samples[index] * magic) >> (64 - bits);
                    if (tested[key] == generation && used[key] != answers[index]) {
                        valid = false;
                        break;
                    }
                    tested[key] = generation;
                    used[key] = answers[index];
                }
                if (!valid) continue;
                std::printf("    UINT64_C(0x%016llx),%s", static_cast<unsigned long long>(magic),
                            square % 2 ? "\n" : " ");
                break;
            }
        }
        std::puts("};");
    }
}
