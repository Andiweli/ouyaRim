#version 450
layout(early_fragment_tests) in;
layout(std430, set = 0, binding = 3) buffer BVisBits { uint vis_bits[]; };
layout(location = 0) flat in uint in_word;
layout(location = 1) flat in uint in_mask;
void main() {
    atomicOr(vis_bits[in_word], in_mask);
}
