#pragma once

#include "app/cues/cue_rack.hpp"
#include "app/renderer/pbr_shader.hpp"
#include "core/physics_solver.hpp"
#include "core/types.hpp"

#include <raylib.h>

#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace snooker::renderer {

enum class AimAssist : int { Full = 0, Short = 1, Off = 2 };

// The small views of all styles for the menus, a few made at each call, so that opening them takes no time.
class CueViews {
public:
    const std::array<unsigned int, cues::kStyles>& of(cues::Type type); // Texture ids; 0 for one still to come
    void shutdown();

private:
    std::array<std::array<Texture2D, cues::kStyles>, cues::kTypes> views_{};
    std::array<unsigned int, cues::kStyles> ids_{};
};

struct CuePose {
    double aimYaw = 0.0;       // Core convention: 0 = -Z, + = right
    double elevationDeg = 3.0;
    double tipOffsetX = 0.0;   // In ball radii
    double tipOffsetY = 0.0;
    double pullBack = 0.0;     // Metres the tip is drawn back from the ball
    cues::Choice choice{};
};

// The cues, each a shape for its type with a painted picture round the handle, and the
// aim-assist overlays (ghost ball, aim line, object-ball path, cue-ball tangent).
class CueRenderer {
public:
    void init(PbrShader& shader, int quality);
    void shutdown();

    // Makes the pictures these need and drops the others. The house cue's are always there.
    void setCues(std::span<const cues::Choice> wanted);
    int drawnStyle(const cues::Choice& cue) const { return ready(cue) ? cue.style : 0; }
    bool ready(const cues::Choice& cue) const; // With its own picture; without, it is drawn as the house cue
    std::size_t bytes() const;                 // Graphics memory of all pictures

    void drawCue(PbrShader& shader, const Vec3& cueBallPos, double ballRadius, const CuePose& pose) const;
    // Lying in the open for a look at it, turned by `turn` about itself.
    void drawAt(PbrShader& shader, const cues::Choice& cue, Vector3 tip, Vector3 butt, float turn) const;

    // Unlit overlays drawn with raylib's default shader (call inside BeginMode3D).
    static void drawAimAssist(const AimPreview& preview, double aimYaw, double ballRadius, AimAssist mode,
                              Color tint = Color{255, 255, 255, 200});
    // Soft ring on the cloth (ball-in-hand placement, selection highlight).
    static void drawGroundRing(const Vec3& pos, double radius, Color color);
    // Chinese 9-ball: the area behind the head string the break is played from.
    static void drawBreakBox(float halfX, float z0, float z1);
    // Training: the circle the white should stop in.
    static void drawTargetCircle(const Vec3& centre, float radius);
    // Called pocket: a pulsing gold ring on the mouth and a marker hovering over it.
    static void drawPocketCall(const Vec3& mouth, float radius, float timeSeconds);

private:
    struct Shape {
        Mesh plain{}, handle{};          // The tip and the rubber end; what a style's picture goes round
        Mesh wood{}, ash{}, front{};     // Ferrule and shaft: as most have them (ash: snooker), or for a picture up to the tip
    };
    struct Skin {
        int style = 0;
        cues::Type kind = cues::Type::Play; // The break cue has the playing cue's
        Texture2D picture{};
        Texture2D front{}; // Only for a style painted up to the tip
    };
    std::array<Shape, cues::kTypes> shapes_{};
    std::vector<Skin> skins_;
    Texture2D ash_{};
    Material material_{};
    int quality_ = -1;
    int pictureWidth_ = 2048;
    bool loaded_ = false;

    const Skin* skin(int style, cues::Type type) const;
    static void unload(Skin& s);
    void draw(PbrShader& shader, const cues::Choice& cue, const Matrix& at) const;
};

} // namespace snooker::renderer
