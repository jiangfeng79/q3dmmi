#include "WaterMaterial.h"

#include <QMatrix4x4>
#include <QSGGeometryNode>
#include <QSGMaterial>
#include <QSGMaterialShader>

#include <cstring>

namespace
{
class WaterShader;

class WaterMaterial final : public QSGMaterial
{
public:
    WaterMaterial(float time, float pixelRatio) : time(time), pixelRatio(pixelRatio)
    {
        setFlag(NoBatching);
        setFlag(Blending);
    }

    QSGMaterialType* type() const override
    {
        static QSGMaterialType materialType;
        return &materialType;
    }

    QSGMaterialShader* createShader(QSGRendererInterface::RenderMode) const override;

    float time;
    float pixelRatio;
};

class WaterShader final : public QSGMaterialShader
{
public:
    WaterShader()
    {
        setShaderFileName(VertexStage, QStringLiteral(":/hmiios2014/shaders/water.vert.qsb"));
        setShaderFileName(FragmentStage, QStringLiteral(":/hmiios2014/shaders/water.frag.qsb"));
    }

    bool updateUniformData(RenderState& state, QSGMaterial* newMaterial, QSGMaterial*) override
    {
        QByteArray* data = state.uniformData();
        Q_ASSERT(data->size() >= 76);
        const QMatrix4x4 matrix = state.combinedMatrix();
        const float opacity = state.opacity();
        const auto* material = static_cast<WaterMaterial*>(newMaterial);
        std::memcpy(data->data(), matrix.constData(), 64);
        std::memcpy(data->data() + 64, &opacity, sizeof(opacity));
        std::memcpy(data->data() + 68, &material->time, sizeof(material->time));
        std::memcpy(data->data() + 72, &material->pixelRatio, sizeof(material->pixelRatio));
        return true;
    }
};

QSGMaterialShader* WaterMaterial::createShader(QSGRendererInterface::RenderMode) const
{
    return new WaterShader;
}
}  // namespace

void applyWaterMaterial(QSGNode* geometry, float time, float pixelRatio)
{
    for (QSGNode* child = geometry->firstChild(); child; child = child->nextSibling())
    {
        auto* node = static_cast<QSGGeometryNode*>(child);
        node->setMaterial(new WaterMaterial(time, pixelRatio));
    }
}

void updateWaterMaterial(QSGNode* geometry, float time, float pixelRatio)
{
    for (QSGNode* child = geometry->firstChild(); child; child = child->nextSibling())
    {
        auto* node = static_cast<QSGGeometryNode*>(child);
        auto* material = static_cast<WaterMaterial*>(node->material());
        material->time = time;
        material->pixelRatio = pixelRatio;
        node->markDirty(QSGNode::DirtyMaterial);
    }
}
