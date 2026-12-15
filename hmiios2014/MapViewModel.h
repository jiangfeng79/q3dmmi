#ifndef MAPVIEWMODEL_H
#define MAPVIEWMODEL_H

#include <QObject>

#include <cstdint>

class MapViewModel : public QObject
{
    Q_OBJECT
    Q_PROPERTY(qulonglong displayMask READ displayMask WRITE setDisplayMask NOTIFY displayMaskChanged)
    Q_PROPERTY(bool autoZoom READ autoZoom WRITE setAutoZoom NOTIFY autoZoomChanged)
    Q_PROPERTY(bool autoSwing READ autoSwing WRITE setAutoSwing NOTIFY autoSwingChanged)
    Q_PROPERTY(bool shaderToys READ shaderToys WRITE setShaderToys NOTIFY shaderToysChanged)
    Q_PROPERTY(int mapOperationMode READ mapOperationMode WRITE setMapOperationMode NOTIFY mapOperationModeChanged)

public:
    explicit MapViewModel(QObject* parent = nullptr) : QObject(parent) {}

    qulonglong displayMask() const { return static_cast<qulonglong>(m_displayMask); }
    const std::uint64_t& displayMaskStorage() const { return m_displayMask; }
    bool autoZoom() const { return m_autoZoom; }
    bool autoSwing() const { return m_autoSwing; }
    bool shaderToys() const { return m_shaderToys; }
    int mapOperationMode() const { return m_mapOperationMode; }

    void setDisplayMask(qulonglong mask)
    {
        const auto value = static_cast<std::uint64_t>(mask);
        if (m_displayMask == value)
        {
            return;
        }
        m_displayMask = value;
        emit displayMaskChanged();
    }

    void setDisplayLayer(std::uint64_t layer, bool enabled)
    {
        const std::uint64_t updated = enabled ? (m_displayMask | layer) : (m_displayMask & ~layer);
        setDisplayMask(static_cast<qulonglong>(updated));
    }

    void setAutoZoom(bool value)
    {
        if (m_autoZoom != value)
        {
            m_autoZoom = value;
            emit autoZoomChanged();
        }
    }

    void setAutoSwing(bool value)
    {
        if (m_autoSwing != value)
        {
            m_autoSwing = value;
            emit autoSwingChanged();
        }
    }

    void setShaderToys(bool value)
    {
        if (m_shaderToys != value)
        {
            m_shaderToys = value;
            emit shaderToysChanged();
        }
    }

    void setMapOperationMode(int value)
    {
        if (m_mapOperationMode != value)
        {
            m_mapOperationMode = value;
            emit mapOperationModeChanged();
        }
    }

signals:
    void displayMaskChanged();
    void autoZoomChanged();
    void autoSwingChanged();
    void shaderToysChanged();
    void mapOperationModeChanged();

private:
    std::uint64_t m_displayMask = 0x1ffff5c032bULL;
    bool m_autoZoom = false;
    bool m_autoSwing = false;
    bool m_shaderToys = false;
    int m_mapOperationMode = 1;
};

#endif  // MAPVIEWMODEL_H
