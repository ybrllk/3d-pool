#pragma once

namespace snooker::renderer {

// The last touch of colour, the same for every way to the screen: a little more contrast, shadows a little cooler and
// lights a little warmer. On what the screen shows, 0 to 1. The balls and the cloth must keep the colours they have.
inline constexpr const char* kGradeGlsl = R"GLSL(
vec3 graded(vec3 c) {
    c = mix(c, c * c * (3.0 - 2.0 * c), 0.20);
    return c * mix(vec3(0.94, 0.99, 1.07), vec3(1.015, 1.0, 0.975), smoothstep(0.05, 0.65, dot(c, vec3(0.299, 0.587, 0.114))));
}
)GLSL";

} // namespace snooker::renderer
