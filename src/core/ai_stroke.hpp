#pragma once

namespace snooker {

// How a computer player goes about a shot.
struct StrokeManner {
    double easySeconds = 2.5;   // From the start of the turn to the hit, for a shot it cannot miss
    double hardSeconds = 5.5;   // ... and for the hardest
    int practiceStrokes = 2;
    double practiceSeconds = 0.5; // Each
};

// One turn of the computer as the player sees it. The cue is out from `study` on: it comes up to the
// ball, takes its practice strokes, draws back, waits a moment and hits. Times in seconds.
struct AIStroke {
    double study = 0.0;
    double approach = 0.0;
    int practiceStrokes = 0;
    double practice = 0.0; // Each
    double backswing = 0.0;
    double hold = 0.0;
    double strike = 0.0;
    double depth = 0.0;    // How far the cue is drawn back for the hit (m)

    static constexpr double kMinStudy = 0.5;
    static constexpr double kAddress = 0.012; // Gap between the tip and the ball at rest (m)

    // ease: 1 a shot nobody misses, 0 the hardest. power: 0..1 of the table's top cue speed.
    // The whole turn is squeezed into maxSeconds if it would take longer.
    static AIStroke plan(const StrokeManner& manner, double ease, double power, double maxSeconds);

    double backswingStart() const { return study + approach + practiceStrokes * practice; }
    double total() const { return backswingStart() + backswing + hold + strike; }
    bool cueOut(double t) const { return t >= study; }
    // Gap between the tip and the ball (m), t seconds into the turn.
    double gapAt(double t) const;
    // Share of the hit's power the backswing has reached: 0 until it starts.
    double drawnAt(double t) const;
};

} // namespace snooker
