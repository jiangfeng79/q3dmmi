#include "OceanFftTexture.h"

#include <QDebug>
#include <QElapsedTimer>
#include <QMutex>
#include <QMutexLocker>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFunctions_4_3_Core>
#include <QOpenGLShaderProgram>
#include <QOpenGLVersionFunctionsFactory>
#include <QSurfaceFormat>
#include <QThread>
#include <QWaitCondition>

#include <array>
#include <random>
#include <vector>

namespace
{
constexpr int resolution = 256;
constexpr int oceanSize = 512;
constexpr int frameMilliseconds = 40;
}  // namespace

class OceanFftWorker final : public QThread
{
public:
    OceanFftWorker(QOpenGLContext* context, QOffscreenSurface* surface, QThread* owner)
        : m_context(context), m_surface(surface), m_owner(owner)
    {
    }

    void stop()
    {
        QMutexLocker lock(&m_mutex);
        m_stop = true;
        m_wake.wakeAll();
    }

    void setActive(bool active)
    {
        QMutexLocker lock(&m_mutex);
        m_active = active;
        if (!active)
            m_frame.clear();
        m_wake.wakeAll();
    }

    void takeResult(QByteArray& frame, QString& error)
    {
        QMutexLocker lock(&m_mutex);
        frame.swap(m_frame);
        error.swap(m_error);
    }

protected:
    void run() override
    {
        if (!m_context->makeCurrent(m_surface))
            fail(QStringLiteral("Unable to activate the OpenGL 4.3 ocean context"));
        else
        {
            simulate();
            m_context->doneCurrent();
        }
        m_context->moveToThread(m_owner);
    }

private:
    bool waitUntilActive()
    {
        QMutexLocker lock(&m_mutex);
        while (!m_stop && !m_active)
            m_wake.wait(&m_mutex);
        return !m_stop;
    }

    void fail(const QString& message)
    {
        QMutexLocker lock(&m_mutex);
        m_error = message;
    }

    bool load(QOpenGLShaderProgram& program, const QString& source)
    {
        if (!program.addShaderFromSourceFile(QOpenGLShader::Compute, source) || !program.link())
        {
            fail(QStringLiteral("Ocean FFT shader failed: %1: %2").arg(source, program.log()));
            return false;
        }
        return true;
    }

    void simulate()
    {
        auto* gl = QOpenGLVersionFunctionsFactory::get<QOpenGLFunctions_4_3_Core>(m_context);
        if (!gl || !gl->initializeOpenGLFunctions())
        {
            fail(QStringLiteral("Ocean FFT requires OpenGL 4.3 compute shaders"));
            return;
        }
        QOpenGLShaderProgram initial, spectrum, rows, columns, normal;
        if (!load(initial, QStringLiteral(":/ocean_fft/spectrum_0.comp.glsl"))
            || !load(spectrum, QStringLiteral(":/ocean_fft/spectrum_t.comp.glsl"))
            || !load(rows, QStringLiteral(":/ocean_fft/fft_rows.comp.glsl"))
            || !load(columns, QStringLiteral(":/ocean_fft/fft_columns.comp.glsl"))
            || !load(normal, QStringLiteral(":/ocean_fft/normal.comp.glsl")))
            return;

        enum Texture
        {
            Initial,
            Noise,
            Height,
            Dx,
            Dz,
            Temp,
            Output,
            Displacement,
            Count
        };
        std::array<GLuint, Count> textures{};
        gl->glGenTextures(Count, textures.data());
        std::mt19937 generator(1);
        std::normal_distribution<float> distribution;
        std::vector<float> noise(resolution * resolution * 4);
        for (auto& value : noise)
            value = distribution(generator);
        for (int i = 0; i < Count; ++i)
        {
            gl->glBindTexture(GL_TEXTURE_2D, textures[i]);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, resolution, resolution, 0, GL_RGBA, GL_FLOAT,
                             i == Noise ? noise.data() : nullptr);
        }

        initial.bind();
        initial.setUniformValue("u_resolution", resolution);
        initial.setUniformValue("u_ocean_size", oceanSize);
        initial.setUniformValue("u_amplitude", 40.0f);
        initial.setUniformValue("u_wind", QVector2D(35.0f, 20.0f));
        gl->glBindImageTexture(0, textures[Initial], 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA32F);
        gl->glBindImageTexture(1, textures[Noise], 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA32F);
        gl->glDispatchCompute(resolution / 16, resolution / 16, 1);
        gl->glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
        initial.release();

        QElapsedTimer clock;
        clock.start();
        while (waitUntilActive())
        {
            const qint64 started = clock.elapsed();
            spectrum.bind();
            spectrum.setUniformValue("u_resolution", resolution);
            spectrum.setUniformValue("u_ocean_size", oceanSize);
            spectrum.setUniformValue("u_choppiness", 1.0f);
            spectrum.setUniformValue("u_time", float(started) / 1000.0f);
            gl->glBindImageTexture(0, textures[Initial], 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA32F);
            gl->glBindImageTexture(1, textures[Height], 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA32F);
            gl->glBindImageTexture(2, textures[Dx], 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA32F);
            gl->glBindImageTexture(3, textures[Dz], 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA32F);
            gl->glDispatchCompute(resolution / 16, resolution / 16, 1);
            gl->glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
            spectrum.release();

            for (const int index : {Height, Dx, Dz})
                for (auto* program : {&rows, &columns})
                {
                    GLuint source = textures[index], target = textures[Temp];
                    program->bind();
                    program->setUniformValue("u_resolution", resolution);
                    for (int stride = 1, count = resolution; count > 1; stride <<= 1, count >>= 1)
                    {
                        program->setUniformValue("u_stride", stride);
                        program->setUniformValue("u_count", count);
                        gl->glBindImageTexture(0, source, 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA32F);
                        gl->glBindImageTexture(1, target, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA32F);
                        gl->glDispatchCompute(resolution / 16, resolution / 16, 1);
                        gl->glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);
                        std::swap(source, target);
                    }
                    program->release();
                }

            normal.bind();
            normal.setUniformValue("u_resolution", resolution);
            for (const auto& binding : {std::pair{0, Height}, std::pair{1, Dx}, std::pair{2, Dz}})
                gl->glBindImageTexture(binding.first, textures[binding.second], 0, GL_FALSE, 0, GL_READ_ONLY,
                                       GL_RGBA32F);
            gl->glBindImageTexture(3, textures[Output], 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA32F);
            gl->glBindImageTexture(4, textures[Displacement], 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA32F);
            gl->glDispatchCompute(resolution / 16, resolution / 16, 1);
            gl->glMemoryBarrier(GL_TEXTURE_UPDATE_BARRIER_BIT);
            normal.release();
            constexpr int textureBytes = resolution * resolution * 4 * sizeof(float);
            QByteArray frame(textureBytes * 2, Qt::Uninitialized);
            gl->glBindTexture(GL_TEXTURE_2D, textures[Output]);
            gl->glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_FLOAT, frame.data());
            gl->glBindTexture(GL_TEXTURE_2D, textures[Displacement]);
            gl->glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_FLOAT, frame.data() + textureBytes);
            const auto error = gl->glGetError();
            if (error != GL_NO_ERROR)
            {
                fail(QStringLiteral("Ocean FFT OpenGL error: %1").arg(error));
                break;
            }
            {
                QMutexLocker lock(&m_mutex);
                if (m_active)
                    m_frame.swap(frame);
            }
            const auto remaining = frameMilliseconds - (clock.elapsed() - started);
            if (remaining > 0)
                QThread::msleep(static_cast<unsigned long>(remaining));
        }
        gl->glDeleteTextures(Count, textures.data());
    }

    QOpenGLContext* m_context;
    QOffscreenSurface* m_surface;
    QThread* m_owner;
    QMutex m_mutex;
    QWaitCondition m_wake;
    bool m_stop = false;
    bool m_active = true;
    QByteArray m_frame;
    QString m_error;
};

OceanFftTexture::OceanFftTexture(QQuick3DObject* parent)
    : QQuick3DTextureData(parent), m_displacementTexture(new QQuick3DTextureData(this))
{
    setSize(QSize(resolution, resolution));
    setFormat(RGBA32F);
    m_displacementTexture->setSize(size());
    m_displacementTexture->setFormat(RGBA32F);
    resetTexture();
    m_timer.setInterval(frameMilliseconds);
    connect(&m_timer, &QTimer::timeout, this, [this] {
        QByteArray frame;
        QString error;
        m_worker->takeResult(frame, error);
        if (!error.isEmpty())
        {
            m_timer.stop();
            reportError(error);
            return;
        }
        if (!frame.isEmpty())
        {
            constexpr int textureBytes = resolution * resolution * 4 * sizeof(float);
            setTextureData(frame.first(textureBytes));
            m_displacementTexture->setTextureData(frame.mid(textureBytes));
            m_displacementTexture->update();
            update();
            if (!m_ready)
            {
                m_ready = true;
                emit readyChanged();
            }
        }
    });
}

void OceanFftTexture::resetTexture()
{
    std::vector<float> flat(resolution * resolution * 4);
    for (size_t i = 0; i < flat.size(); i += 4)
        flat[i + 1] = 1.0f;
    setTextureData(QByteArray(reinterpret_cast<const char*>(flat.data()), flat.size() * sizeof(float)));
    m_displacementTexture->setTextureData(QByteArray(flat.size() * sizeof(float), '\0'));
    m_displacementTexture->update();
    update();
}

void OceanFftTexture::componentComplete()
{
    QQuick3DTextureData::componentComplete();
    m_complete = true;
    updateRunning();
}

void OceanFftTexture::initializeWorker()
{
    QSurfaceFormat format;
    format.setRenderableType(QSurfaceFormat::OpenGL);
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setVersion(4, 3);
    m_surface = new QOffscreenSurface;
    m_surface->setFormat(format);
    m_surface->create();
    m_context = new QOpenGLContext;
    m_context->setFormat(format);
    if (!m_surface->isValid() || !m_context->create() || m_context->format().majorVersion() < 4
        || (m_context->format().majorVersion() == 4 && m_context->format().minorVersion() < 3))
    {
        reportError(QStringLiteral("Ocean FFT requires an OpenGL 4.3 context"));
        return;
    }
    m_worker = new OceanFftWorker(m_context, m_surface, QThread::currentThread());
    m_context->moveToThread(m_worker);
    m_worker->start();
}

void OceanFftTexture::setRunning(bool running)
{
    if (m_running == running)
        return;
    m_running = running;
    updateRunning();
    emit runningChanged();
}

void OceanFftTexture::setWavesEnabled(bool enabled)
{
    if (m_wavesEnabled == enabled)
        return;
    m_wavesEnabled = enabled;
    updateRunning();
    if (!enabled)
    {
        resetTexture();
        if (m_ready)
        {
            m_ready = false;
            emit readyChanged();
        }
    }
    emit wavesEnabledChanged();
}

void OceanFftTexture::updateRunning()
{
    if (!m_complete || !m_error.isEmpty())
        return;
    const bool active = m_running && m_wavesEnabled;
    if (active && !m_worker)
        initializeWorker();
    if (m_worker)
    {
        m_worker->setActive(active);
        if (active)
            m_timer.start();
        else
            m_timer.stop();
    }
}

OceanFftTexture::~OceanFftTexture()
{
    m_timer.stop();
    if (m_worker)
    {
        m_worker->stop();
        m_worker->wait();
        delete m_worker;
    }
    delete m_context;
    delete m_surface;
}

void OceanFftTexture::reportError(const QString& message)
{
    resetTexture();
    if (m_ready)
    {
        m_ready = false;
        emit readyChanged();
    }
    m_error = message;
    qWarning().noquote() << m_error;
    emit errorChanged();
}
