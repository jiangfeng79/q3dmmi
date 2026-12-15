#include "MapViewModel.h"

#include <QCoreApplication>

int main(int argc, char* argv[])
{
    QCoreApplication application(argc, argv);
    MapViewModel viewModel;

    const std::uint64_t bit = 1ULL << 40;
    viewModel.setDisplayLayer(bit, false);
    if ((viewModel.displayMask() & bit) != 0)
    {
        return 1;
    }

    viewModel.setDisplayLayer(bit, true);
    if ((viewModel.displayMask() & bit) == 0)
    {
        return 2;
    }

    viewModel.setAutoZoom(true);
    viewModel.setAutoSwing(true);
    viewModel.setShaderToys(true);
    viewModel.setMapOperationMode(2);
    if (!viewModel.autoZoom() || !viewModel.autoSwing() || !viewModel.shaderToys() ||
        viewModel.mapOperationMode() != 2)
    {
        return 3;
    }

    return 0;
}
