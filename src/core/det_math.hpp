#pragma once

// The functions behind the physics, with the same answer to the last bit on every PC. The ones that
// come with a system or compiler differ in the last digit from one to another, and even between
// processors on the same Windows, and in a long shot that digit grows into another result. Online play
// runs each shot on both PCs, so src/core uses these; ctest `core_math_check` keeps it that way.
// Only + - * / and sqrt are used inside, which IEEE 754 defines exactly.

namespace snooker::dm {

double sin(double x);
double cos(double x);
double tan(double x);
double atan2(double y, double x);
double asin(double x); // |x| up to 1; past it, as at 1
double acos(double x);
double exp(double x); // Infinite past 709
double log(double x);  // x > 0
double pow(double x, double y); // x >= 0

} // namespace snooker::dm
