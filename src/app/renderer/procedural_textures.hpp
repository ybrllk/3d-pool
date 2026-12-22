#pragma once

#include <raylib.h>

#include <string>

namespace snooker::renderer {

// Everything is generated on the CPU at start-up, so the executable ships no image files.
namespace proctex {

// Sphere mapping shared by the ball mesh and the ball textures:
// u = atan2(z, x) / 2pi + 0.5, v = acos(y) / pi (v = 0 at the top).
Vector3 directionFromUV(float u, float v);

// Pool ball 1..15 (solids 1-8, stripes 9-15).
Image poolBall(int number, int width);
// Pro-Cup cue ball: white with six red dots on the +-X, +-Y, +-Z axes.
Image cueBall(int width);
// Plain snooker ball (sRGB colour).
Image plainBall(Color c, int width);

// Espresso/dark mahogany apron wood, tiling along U.
Image espressoWood(int width, int height);
// Nameplate with the given text (shrunk to fit): champagne gold plate with dark engraved lettering and border.
Image nameplate(const std::string& text, int width, int height);
// Cream leather with a fine grain (pocket hoods).
Image leather(int size);

// Signed distance (glyph units; height 1.0) to a stroke glyph for 0-9, J, O, Y, Q.
float glyphDistance(char c, float x, float y);
// Distance to a whole string laid out with the given advance; returns width in out param.
float textDistance(const std::string& text, float x, float y, float* totalWidth = nullptr);

Color poolBallColor(int number);

// Uploads with mipmaps and trilinear/anisotropic filtering, then frees the image.
Texture2D upload(Image img, bool repeatU = true);

} // namespace proctex

} // namespace snooker::renderer
