#pragma once
#include "core/scene/world.h"
#include <filesystem>
// Diagnostic isolation only; no collision implementation or runtime consumer.
void ReplayWallCollision(const pal4::portable::CollisionMesh&,
                         const std::filesystem::path& queries,
                         const std::filesystem::path& output);
