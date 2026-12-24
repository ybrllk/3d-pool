#include "app/cues/cue_shape.hpp"

namespace snooker::cues {

namespace {

using What = Part::What;

// Nowhere wider than the cue the room behind the white is worked out for (tests/test_cues.cpp)
constexpr Part kPlay[] = {
    {What::Tip, 0.000, 0.011, 0.0060, 0.0061},     {What::Ferrule, 0.011, 0.036, 0.00625, 0.00625},
    {What::Shaft, 0.036, 0.300, 0.00625, 0.0065},  {What::Shaft, 0.300, 0.740, 0.0065, 0.0103},
    {What::Handle, 0.740, 0.757, 0.0110, 0.0110},  {What::Handle, 0.757, 1.020, 0.0110, 0.0124},
    {What::Handle, 1.020, 1.268, 0.0124, 0.0127},  {What::Handle, 1.268, 1.380, 0.0127, 0.0138},
    {What::Handle, 1.380, 1.455, 0.0138, 0.0145},  {What::Rubber, 1.455, 1.470, 0.0142, 0.0138},
};
constexpr Part kBreak[] = {
    {What::Tip, 0.000, 0.011, 0.0063, 0.0064},     {What::Ferrule, 0.011, 0.036, 0.0065, 0.0065},
    {What::Shaft, 0.036, 0.740, 0.0065, 0.0104},
    {What::Handle, 0.740, 0.757, 0.0110, 0.0110},  {What::Handle, 0.757, 1.020, 0.0110, 0.0124},
    {What::Handle, 1.020, 1.268, 0.0124, 0.0127},  {What::Handle, 1.268, 1.380, 0.0127, 0.0138},
    {What::Handle, 1.380, 1.455, 0.0138, 0.0145},  {What::Rubber, 1.455, 1.470, 0.0142, 0.0138},
};
constexpr Part kJump[] = {
    {What::Tip, 0.000, 0.011, 0.0063, 0.0064},     {What::Ferrule, 0.011, 0.036, 0.0065, 0.0065},
    {What::Shaft, 0.036, 0.453, 0.0065, 0.0088},   {What::Handle, 0.453, 0.740, 0.0088, 0.0104},
    {What::Handle, 0.740, 1.025, 0.0104, 0.0124},  {What::Rubber, 1.025, 1.040, 0.0122, 0.0118},
};
constexpr Part kSnooker[] = {
    {What::Tip, 0.000, 0.010, 0.0046, 0.0047},     {What::Ferrule, 0.010, 0.020, 0.00475, 0.00475},
    {What::Shaft, 0.020, 1.050, 0.00475, 0.0108},  {What::Handle, 1.050, 1.455, 0.0108, 0.0140},
    {What::Rubber, 1.455, 1.470, 0.0138, 0.0134},
};

} // namespace

std::span<const Part> parts(Type t) {
    switch (t) {
        case Type::Play: break;
        case Type::Break: return kBreak;
        case Type::Jump: return kJump;
        case Type::Snooker: return kSnooker;
    }
    return kPlay;
}

double length(Type t) { return parts(t).back().to; }

double radius(Type t, double fromTip) {
    for (const Part& p : parts(t))
        if (fromTip <= p.to) return p.r0 + (p.r1 - p.r0) * (fromTip - p.from) / (p.to - p.from);
    return 0.0;
}

double handleStart(Type t) {
    for (const Part& p : parts(t))
        if (p.what == What::Handle) return p.from;
    return 0.0;
}

double handleEnd(Type t) { return parts(t).back().from; }

double pictureRow(double turn) { return 0.625 + 0.75 - turn; }

} // namespace snooker::cues
