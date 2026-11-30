#include "khdays/assets/animation.h"
#include "khdays/assets/mesh.h"
#include <fstream>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <vector>

using namespace khdays::assets;

int main(int argc, char **argv) try {
    if (argc != 3) return 2;
    std::ifstream file(argv[1], std::ios::binary);
    std::vector<unsigned char> data((std::istreambuf_iterator<char>(file)), {});
    auto word = [&](size_t offset) {
        if (offset + 4 > data.size()) throw std::runtime_error("truncated model");
        unsigned value = 0;
        for (unsigned b = 0; b < 4; ++b) value |= unsigned(data[offset + b]) << (b * 8);
        return value;
    };
    auto section = [&](size_t kind) {
        auto table = word(8 + 4 * kind);
        auto offset = word(table + 4), size = word(table + 8);
        if (word(table) != 1 || offset > data.size() || size > data.size() - offset)
            throw std::runtime_error("invalid model section");
        return std::pair(data.data() + offset, size_t(size));
    };
    auto [mdl, msize] = section(7);
    auto model = decode_model_geometry(mdl, msize);
    auto animation = load_nsbca(argv[2]);
    if (!model.skinning || animation.bones.size() != model.object_names.size())
        throw std::runtime_error("motion does not match the Riku skeleton");
    std::cout << std::setprecision(9) << animation.frame_count << ' ' << model.object_names.size() << '\n';
    for (const auto& name : model.object_names) std::cout << name << '\n';
    const auto print = [](const auto& matrices) {
        for (const auto& m : matrices)
            for (float value : m) std::cout << value << ' ';
        std::cout << '\n';
    };
    print(compute_bone_world_matrices(*model.skinning, model.object_matrices));
    for (unsigned t = 0; t < animation.frame_count; ++t)
        print(compute_bone_world_matrices(*model.skinning, sample_animation(animation, float(t), model.object_matrices)));
} catch (const std::exception& error) {
    std::cerr << "Riku sample failed: " << error.what() << '\n';
    return 1;
}
