#include "appConfig.h"
// <user-code: headers>
// When config.json changes, review the generated field placeholders below and
// update hmiios2014.cpp runtime synchronization where needed.
#include <QDebug>
// </user-code: headers>

void onFullscreenChanged(AppConfig::Data& data)
{
    // <user-code: Fullscreen>
    (void)data;
    // </user-code: Fullscreen>
}

void onLanguageChanged(AppConfig::Data& data)
{
    // <user-code: Language>
    (void)data;
    // </user-code: Language>
}

void onMaximizedChanged(AppConfig::Data& data)
{
    // <user-code: Maximized>
    (void)data;
    // </user-code: Maximized>
}

void onThemeChanged(AppConfig::Data& data)
{
    // <user-code: Theme>
    // Theme.qml observes app.theme through the QML configuration binding.
    (void)data;
    // </user-code: Theme>
}

void onWindowGeometryChanged(AppConfig::Data& data)
{
    // <user-code: WindowGeometry>
    (void)data;
    // </user-code: WindowGeometry>
}

void onCenterXChanged(AppConfig::Data& data)
{
    // <user-code: CenterX>
    (void)data;
    // </user-code: CenterX>
}

void onCenterYChanged(AppConfig::Data& data)
{
    // <user-code: CenterY>
    (void)data;
    // </user-code: CenterY>
}

void onRotationAngleChanged(AppConfig::Data& data)
{
    // <user-code: RotationAngle>
    (void)data;
    // </user-code: RotationAngle>
}

void onScaleChanged(AppConfig::Data& data)
{
    // <user-code: Scale>
    (void)data;
    // </user-code: Scale>
}

void onAutoSwingChanged(AppConfig::Data& data)
{
    // <user-code: AutoSwing>
    (void)data;
    // </user-code: AutoSwing>
}

void onAutoZoomChanged(AppConfig::Data& data)
{
    // <user-code: AutoZoom>
    (void)data;
    // </user-code: AutoZoom>
}

void onMapOpModeChanged(AppConfig::Data& data)
{
    // <user-code: MapOpMode>
    (void)data;
    // </user-code: MapOpMode>
}

void onDisplayMaskChanged(AppConfig::Data& data)
{
    // <user-code: DisplayMask>
    (void)data;
    // </user-code: DisplayMask>
}

void onShaderToysChanged(AppConfig::Data& data)
{
    // <user-code: ShaderToys>
    (void)data;
    // </user-code: ShaderToys>
}

void onTerrainAmbientOcclusionChanged(AppConfig::Data& data)
{
    // <user-code: TerrainAmbientOcclusion>
    (void)data;
    // </user-code: TerrainAmbientOcclusion>
}

void onTerrainAntialiasingChanged(AppConfig::Data& data)
{
    // <user-code: TerrainAntialiasing>
    if (data.terrainAntialiasing != 0 && data.terrainAntialiasing != 2
        && data.terrainAntialiasing != 4 && data.terrainAntialiasing != 8)
    {
        qWarning() << "Invalid 3D antialiasing sample count:" << data.terrainAntialiasing;
        data.terrainAntialiasing = 0;
    }
    // </user-code: TerrainAntialiasing>
}

void onVsyncChanged(AppConfig::Data& data)
{
    // <user-code: Vsync>
    (void)data;
    // </user-code: Vsync>
}

