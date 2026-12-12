#pragma once
#include "LSystem.h"
#include "Mesh.h"

struct TreeGeometry {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
};

TreeGeometry buildBranchGeometry(const std::vector<Segment>& branches, float rootFlare, unsigned seed = 1234u);
TreeGeometry buildCurvedLeafGeometry();
