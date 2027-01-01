#pragma once

#include "app/renderer/mesh_builder.hpp"
#include "app/renderer/pbr_shader.hpp"
#include "app/renderer/room_model.hpp"
#include "app/renderer/view_box.hpp"
#include "app/rooms/room_pictures.hpp"

#include <raylib.h>

#include <vector>

namespace snooker::renderer {

// The room round the table and the lamp over it. The lamp's face matches the area light used by the shader. Plain is a
// dimmed modern tournament arena: dark floor, charcoal walls and a suspended rectangular LED canopy.
class ClubScene {
public:
    void init(PbrShader& shader, const SceneLighting& light, float floorY, int quality, rooms::Room room, TableKind table);
    void shutdown();
    void expect(rooms::Room room) { pictures_.later(room); } // It may come: painted meanwhile, so that init has no wait
    bool painted(rooms::Room room) const { return pictures_.ready(room); }
    void setBoard(const rooms::Picture& picture); // What the arena's screens show, kept for when that room comes
    void poll() { pictures_.poll(); }                        // Every frame
    // hideLamp: top-down views look through it.
    void draw(PbrShader& shader, bool hideLamp) const;

private:
    struct Part {
        Mesh mesh{};
        Material material{};
        Texture2D texture{};
        Vector3 glow{};     // It shines by itself
        bool lamp = false;  // Over the table
        bool clear = false; // Seen through; drawn after the rest
        float polish = 0.0f; // Its light is saved, and lamps show in it: how rough
        std::optional<ViewBox> box{}; // Left out when out of view
    };
    struct Builder;
    std::vector<Part> parts_;
    Vector4 walls_{}; // For PbrShader::setRoom
    rooms::Pictures pictures_;
    rooms::Picture boardPicture_;
    Texture2D board_{}; // Belongs to one of the parts
};

} // namespace snooker::renderer
