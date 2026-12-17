#ifndef SCENEGRAPHMAPRENDERER_H
#define SCENEGRAPHMAPRENDERER_H

#include <QMatrix4x4>
#include <QQuickWindow>
#include <QSizeF>
#include <QVector>

#include <memory>

class MapLayer;
class QSGNode;
class QColor;
class QFont;

class SceneGraphMapRenderer
{
public:
    enum class TextAnchor
    {
        BaselineLeft,
        AboveCenter
    };

    static QSGNode* update(QSGNode* oldNode, const QVector<MapLayer*>& layers, MapLayer* waterLayer,
                           const QSizeF& size, const QMatrix4x4& mapMatrix, qreal mapScale,
                           bool waterEffect, qreal pixelRatio);
    static QColor layerColor(int index);
    static QSGNode* overlayNode(QSGNode* root);
    static void clearOverlay(QSGNode* overlay);
    static void beginOverlay(QSGNode* overlay);
    static void endOverlay(QSGNode* overlay);
    static void addRect(QSGNode* overlay, const QRectF& rect, const QColor& color);
    static void addText(QSGNode* overlay, QQuickWindow* window, const QPointF& position, const QString& text,
                        const QFont& font, const QColor& color, qreal angle = 0.0,
                        TextAnchor anchor = TextAnchor::BaselineLeft);
    static void addPolyline(QSGNode* overlay, const QVector<QPointF>& points, const QColor& color, qreal lineWidth);
    static void addPolygon(QSGNode* overlay, const QVector<QPointF>& points, const QColor& color);
    static void addPoints(QSGNode* overlay, const QVector<QPointF>& points, const QColor& color, qreal pointSize);
};

#endif
