#include <QDebug>
#include <QGuiApplication>
#include <QMatrix4x4>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>
#include <QOpenGLVersionFunctionsFactory>
#include <QSurfaceFormat>

#include <cstdlib>

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    QSurfaceFormat format;
    format.setRenderableType(QSurfaceFormat::OpenGL);
    format.setVersion(3, 3);
    format.setProfile(QSurfaceFormat::CoreProfile);

    QOpenGLContext context;
    context.setFormat(format);
    if (!context.create())
    {
        qWarning() << "Skipping flight trail rendering test: no OpenGL context";
        return 77;
    }

    QOffscreenSurface surface;
    surface.setFormat(context.format());
    surface.create();
    if (!surface.isValid() || !context.makeCurrent(&surface))
    {
        qWarning() << "Skipping flight trail rendering test: no offscreen OpenGL surface";
        return 77;
    }
    auto* gl = QOpenGLVersionFunctionsFactory::get<QOpenGLFunctions_3_3_Core>(&context);
    if (!gl || !gl->initializeOpenGLFunctions())
    {
        qWarning() << "Skipping flight trail rendering test: OpenGL 3.3 is unavailable";
        return 77;
    }

    QOpenGLShaderProgram program;
    if (!program.addShaderFromSourceFile(QOpenGLShader::Vertex, QStringLiteral(":/hmiios2014/vshader.glsl")) ||
        !program.addShaderFromSourceFile(QOpenGLShader::Geometry, QStringLiteral(":/hmiios2014/gshader.glsl")) ||
        !program.addShaderFromSourceFile(QOpenGLShader::Fragment, QStringLiteral(":/hmiios2014/fshader.glsl")) ||
        !program.link() || !program.bind())
    {
        qCritical() << "Unable to link flight trail shaders:" << program.log();
        return 1;
    }

    QOpenGLShaderProgram mainProgram;
    if (!mainProgram.addShaderFromSourceFile(QOpenGLShader::Vertex, QStringLiteral(":/hmiios2014/vshader.glsl")) ||
        !mainProgram.addShaderFromSourceFile(QOpenGLShader::Fragment, QStringLiteral(":/hmiios2014/fshader.glsl")) ||
        !mainProgram.link())
    {
        qCritical() << "Unable to link map shaders:" << mainProgram.log();
        return 2;
    }

    QOpenGLFramebufferObject framebuffer(128, 32);
    if (!framebuffer.isValid() || !framebuffer.bind() || !program.bind())
    {
        qCritical() << "Unable to create flight trail framebuffer";
        return 3;
    }

    const GLfloat positions[] = {-0.8f, 0.0f, 0.0f, 0.8f, 0.0f, 0.0f};
    const GLfloat opacity[] = {0.1f, 1.0f};
    GLuint vao = 0;
    GLuint buffers[2] = {};
    gl->glGenVertexArrays(1, &vao);
    gl->glBindVertexArray(vao);
    gl->glGenBuffers(2, buffers);
    gl->glBindBuffer(GL_ARRAY_BUFFER, buffers[0]);
    gl->glBufferData(GL_ARRAY_BUFFER, sizeof(positions), positions, GL_STATIC_DRAW);
    gl->glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
    gl->glEnableVertexAttribArray(0);
    gl->glBindBuffer(GL_ARRAY_BUFFER, buffers[1]);
    gl->glBufferData(GL_ARRAY_BUFFER, sizeof(opacity), opacity, GL_STATIC_DRAW);
    gl->glVertexAttribPointer(1, 1, GL_FLOAT, GL_FALSE, 0, nullptr);
    gl->glEnableVertexAttribArray(1);

    gl->glViewport(0, 0, 128, 32);
    gl->glClearColor(0, 0, 0, 0);
    gl->glEnable(GL_BLEND);
    gl->glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    program.setUniformValue("matrix", QMatrix4x4());
    program.setUniformValue("resolution", 128.0f, 32.0f);
    program.setUniformValue("time", 0.0f);

    const auto sampleLine = [&](int colorId, unsigned char* left, unsigned char* right) {
        program.setUniformValue("color_id", colorId);
        gl->glClear(GL_COLOR_BUFFER_BIT);
        gl->glDrawArrays(GL_LINES, 0, 2);
        gl->glReadPixels(25, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, left);
        gl->glReadPixels(102, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, right);
    };

    unsigned char left[4] = {};
    unsigned char right[4] = {};
    sampleLine(28, left, right);
    const bool fades = right[0] > left[0] + 30 && left[0] > 0;
    unsigned char lower[4] = {};
    unsigned char upper[4] = {};
    unsigned char outside[4] = {};
    gl->glReadPixels(64, 15, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, lower);
    gl->glReadPixels(64, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, upper);
    gl->glReadPixels(64, 14, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, outside);
    const bool wider = lower[0] > 0 && upper[0] > 0 && outside[0] == 0;
    sampleLine(30, left, right);
    const bool otherLinesUnchanged = left[1] > 100 && std::abs(int(left[1]) - int(right[1])) <= 2;
    gl->glDeleteBuffers(2, buffers);
    gl->glDeleteVertexArrays(1, &vao);

    if (!fades || !wider || !otherLinesUnchanged)
    {
        qCritical() << "Flight trail gradient or width, or other line opacity, is incorrect";
        return 4;
    }
    return 0;
}
