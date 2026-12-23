#ifndef OCEANFFTTEXTURE_H
#define OCEANFFTTEXTURE_H

#include <QQuick3DTextureData>
#include <QTimer>

class OceanFftWorker;
class QOffscreenSurface;
class QOpenGLContext;

class OceanFftTexture : public QQuick3DTextureData
{
    Q_OBJECT
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(bool wavesEnabled READ wavesEnabled WRITE setWavesEnabled NOTIFY wavesEnabledChanged)
    Q_PROPERTY(QQuick3DTextureData* displacementTexture READ displacementTexture CONSTANT)

public:
    explicit OceanFftTexture(QQuick3DObject* parent = nullptr);
    ~OceanFftTexture() override;
    QString errorString() const { return m_error; }
    bool ready() const { return m_ready; }
    bool running() const { return m_running; }
    void setRunning(bool running);
    bool wavesEnabled() const { return m_wavesEnabled; }
    void setWavesEnabled(bool enabled);
    QQuick3DTextureData* displacementTexture() const { return m_displacementTexture; }

signals:
    void errorChanged();
    void readyChanged();
    void runningChanged();
    void wavesEnabledChanged();

protected:
    void componentComplete() override;

private:
    void reportError(const QString& message);
    void resetTexture();
    void updateRunning();
    void initializeWorker();
    QOffscreenSurface* m_surface = nullptr;
    QOpenGLContext* m_context = nullptr;
    OceanFftWorker* m_worker = nullptr;
    QQuick3DTextureData* m_displacementTexture = nullptr;
    QTimer m_timer;
    QString m_error;
    bool m_ready = false;
    bool m_running = true;
    bool m_wavesEnabled = true;
    bool m_complete = false;
};

#endif
