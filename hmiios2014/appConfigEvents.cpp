#include "appConfig.h"
// <user-code: headers>
// When config.json changes, review the generated field placeholders below and
// update hmiios2014.cpp runtime synchronization where needed.
#include <QDebug>

#include <cmath>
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

void onLandUsageMaskChanged(AppConfig::Data& data)
{
    // <user-code: LandUsageMask>
    (void)data;
    // </user-code: LandUsageMask>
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
    if (data.terrainAntialiasing != 0 && data.terrainAntialiasing != 1 && data.terrainAntialiasing != 2
        && data.terrainAntialiasing != 4 && data.terrainAntialiasing != 8)
    {
        qWarning() << "Invalid 3D antialiasing mode:" << data.terrainAntialiasing;
        data.terrainAntialiasing = 0;
    }
    // </user-code: TerrainAntialiasing>
}

void onTerrainWavesChanged(AppConfig::Data& data)
{
    // <user-code: TerrainWaves>
    (void)data;
    // </user-code: TerrainWaves>
}

void onVsyncChanged(AppConfig::Data& data)
{
    // <user-code: Vsync>
    (void)data;
    // </user-code: Vsync>
}

void onPanXChanged(AppConfig::Data& data)
{
    // <user-code: PanX>
    if (!std::isfinite(data.panX))
    {
        qWarning() << "Invalid terrain camera pan X:" << data.panX;
        data.panX = 0;
    }
    // </user-code: PanX>
}

void onPanYChanged(AppConfig::Data& data)
{
    // <user-code: PanY>
    if (!std::isfinite(data.panY))
    {
        qWarning() << "Invalid terrain camera pan Y:" << data.panY;
        data.panY = 0;
    }
    // </user-code: PanY>
}

void onPanZChanged(AppConfig::Data& data)
{
    // <user-code: PanZ>
    if (!std::isfinite(data.panZ))
    {
        qWarning() << "Invalid terrain camera pan Z:" << data.panZ;
        data.panZ = 0;
    }
    // </user-code: PanZ>
}

void onPitchChanged(AppConfig::Data& data)
{
    // <user-code: Pitch>
    if (!std::isfinite(data.pitch))
    {
        qWarning() << "Invalid terrain camera pitch:" << data.pitch;
        data.pitch = 40;
    }
    // </user-code: Pitch>
}

void onRollChanged(AppConfig::Data& data)
{
    // <user-code: Roll>
    if (!std::isfinite(data.roll))
    {
        qWarning() << "Invalid terrain camera roll:" << data.roll;
        data.roll = 0;
    }
    // </user-code: Roll>
}

void onYawChanged(AppConfig::Data& data)
{
    // <user-code: Yaw>
    if (!std::isfinite(data.yaw))
    {
        qWarning() << "Invalid terrain camera yaw:" << data.yaw;
        data.yaw = 35;
    }
    // </user-code: Yaw>
}

void onZoomScaleChanged(AppConfig::Data& data)
{
    // <user-code: ZoomScale>
    if (!std::isfinite(data.zoomScale) || data.zoomScale <= 0)
    {
        qWarning() << "Invalid terrain camera zoom scale:" << data.zoomScale;
        data.zoomScale = 1;
    }
    // </user-code: ZoomScale>
}

void onAzimuthChanged(AppConfig::Data& data)
{
    // <user-code: Azimuth>
    // Review hmiios2014.cpp for runtime handling of this config field.
    (void)data;
    // </user-code: Azimuth>
}

void onElevationChanged(AppConfig::Data& data)
{
    // <user-code: Elevation>
    // Review hmiios2014.cpp for runtime handling of this config field.
    (void)data;
    // </user-code: Elevation>
}

