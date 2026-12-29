#ifndef OCEANFFTMESH_H
#define OCEANFFTMESH_H

#include <atomic>
#include <memory>

#include "SyntheticTerrain.h"

std::shared_ptr<const TerrainMesh> buildOceanFftMesh(const std::shared_ptr<const TerrainMesh>& mesh,
                                                     const std::atomic<bool>* cancelled);

#endif
