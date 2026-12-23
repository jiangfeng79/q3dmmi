#ifndef OCEANFFTMESH_H
#define OCEANFFTMESH_H

#include "SyntheticTerrain.h"

#include <atomic>
#include <memory>

std::shared_ptr<const TerrainMesh> buildOceanFftMesh(const std::shared_ptr<const TerrainMesh>& mesh,
                                                    const std::atomic<bool>* cancelled);

#endif
