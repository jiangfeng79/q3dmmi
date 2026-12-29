#ifndef TERRAINBUILDINGLABELITEM_H
#define TERRAINBUILDINGLABELITEM_H

#include <QMatrix4x4>
#include <QQuickItem>
#include <QVariantList>
#include <QVector3D>

#include <vector>

class TerrainBuildingLabelItem : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QVariantList labels READ labels WRITE setLabels NOTIFY labelsChanged)
    Q_PROPERTY(QMatrix4x4 cameraTransform READ cameraTransform WRITE setCameraTransform NOTIFY cameraChanged)
    Q_PROPERTY(bool perspective READ perspective WRITE setPerspective NOTIFY cameraChanged)
    Q_PROPERTY(float fieldOfView READ fieldOfView WRITE setFieldOfView NOTIFY cameraChanged)
    Q_PROPERTY(float magnification READ magnification WRITE setMagnification NOTIFY cameraChanged)
    Q_PROPERTY(float clipNear READ clipNear WRITE setClipNear NOTIFY cameraChanged)
    Q_PROPERTY(float clipFar READ clipFar WRITE setClipFar NOTIFY cameraChanged)

public:
    explicit TerrainBuildingLabelItem(QQuickItem* parent = nullptr);
    QVariantList labels() const { return m_labels; }
    void setLabels(const QVariantList& labels);
    QMatrix4x4 cameraTransform() const { return m_cameraTransform; }
    void setCameraTransform(const QMatrix4x4& value) { setCameraValue(m_cameraTransform, value); }
    bool perspective() const { return m_perspective; }
    void setPerspective(bool value) { setCameraValue(m_perspective, value); }
    float fieldOfView() const { return m_fieldOfView; }
    void setFieldOfView(float value) { setCameraValue(m_fieldOfView, value); }
    float magnification() const { return m_magnification; }
    void setMagnification(float value) { setCameraValue(m_magnification, value); }
    float clipNear() const { return m_clipNear; }
    void setClipNear(float value) { setCameraValue(m_clipNear, value); }
    float clipFar() const { return m_clipFar; }
    void setClipFar(float value) { setCameraValue(m_clipFar, value); }

signals:
    void labelsChanged();
    void cameraChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*) override;
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;

private:
    template <typename T>
    void setCameraValue(T& target, const T& value)
    {
        if (target == value)
            return;
        target = value;
        emit cameraChanged();
        update();
    }

    struct Label
    {
        qulonglong id;
        QString text;
        QVector3D position;
    };
    QVariantList m_labels;
    std::vector<Label> m_entries;
    quint64 m_labelsRevision = 0;
    QMatrix4x4 m_cameraTransform;
    bool m_perspective = true;
    float m_fieldOfView = 45;
    float m_magnification = 1;
    float m_clipNear = 1;
    float m_clipFar = 1000;
};

#endif
