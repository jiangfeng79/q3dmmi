#include "AircraftGeometry.h"

#include <QColor>
#include <QVector3D>

#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace
{
struct Vertex
{
    QVector3D position;
    QVector3D normal;
    QColor color;
};

class MeshBuilder
{
public:
    void triangle(const Vertex& a, const Vertex& b, const Vertex& c)
    {
        for (const auto& vertex : {a, b, c})
        {
            const float packed[]{vertex.position.x(),  vertex.position.y(),
                                 vertex.position.z(),  vertex.normal.x(),
                                 vertex.normal.y(),    vertex.normal.z(),
                                 vertex.color.redF(),  vertex.color.greenF(),
                                 vertex.color.blueF(), 1};
            data.append(reinterpret_cast<const char*>(packed), sizeof(packed));
        }
    }

    void face(const QVector3D& a, const QVector3D& b, const QVector3D& c, const QColor& color)
    {
        const QVector3D normal = QVector3D::normal(b - a, c - a);
        triangle({a, normal, color}, {b, normal, color}, {c, normal, color});
    }

    void quad(const QVector3D& a, const QVector3D& b, const QVector3D& c, const QVector3D& d, const QColor& color)
    {
        face(a, b, c, color);
        face(a, c, d, color);
    }

    QByteArray data;
};

struct Section
{
    float z;
    float radius;
};

void body(MeshBuilder& mesh, float x, float y, const std::vector<Section>& sections, float verticalScale,
          const QColor& color)
{
    constexpr int sides = 20;
    for (size_t section = 1; section < sections.size(); ++section)
    {
        const auto& a = sections[section - 1];
        const auto& b = sections[section];
        const float slope = (b.radius - a.radius) / (b.z - a.z);
        for (int i = 0; i < sides; ++i)
        {
            const auto vertex = [&](const Section& s, int side) {
                const double angle = 2 * std::numbers::pi * side / sides;
                const float cx = static_cast<float>(std::cos(angle));
                const float cy = static_cast<float>(std::sin(angle));
                return Vertex{QVector3D(x + s.radius * cx, y + s.radius * verticalScale * cy, s.z),
                              QVector3D(cx, cy / verticalScale, -slope).normalized(), color};
            };
            const auto p0 = vertex(a, i);
            const auto p1 = vertex(a, i + 1);
            const auto p2 = vertex(b, i + 1);
            const auto p3 = vertex(b, i);
            mesh.triangle(p0, p1, p2);
            mesh.triangle(p0, p2, p3);
        }
    }
}

void wing(MeshBuilder& mesh, int side)
{
    struct Station
    {
        float x, leading, trailing, height, thickness;
    };
    const std::array<Station, 5> stations{{{3.8f, -10, 10, -1.0f, 0.55f},
                                           {14, -6, 12, -0.5f, 0.45f},
                                           {32, 3, 18, 0.8f, 0.4f},
                                           {43, 12, 21, 2.0f, 0.22f},
                                           {50, 20, 22, 3.4f, 0.08f}}};
    const QColor top("#d8e1e6"), bottom("#a3b2bb"), edge("#8497a4");
    const auto point = [side](const Station& s, bool leading, bool upper) {
        return QVector3D(side * s.x, s.height + (upper ? s.thickness : -s.thickness), leading ? s.leading : s.trailing);
    };
    const auto quad = [&](const QVector3D& a, const QVector3D& b, const QVector3D& c, const QVector3D& d,
                          const QColor& color) {
        if (side > 0)
            mesh.quad(d, c, b, a, color);
        else
            mesh.quad(a, b, c, d, color);
    };
    for (size_t i = 1; i < stations.size(); ++i)
    {
        const auto& a = stations[i - 1];
        const auto& b = stations[i];
        quad(point(a, true, true), point(b, true, true), point(b, false, true), point(a, false, true), top);
        quad(point(a, false, false), point(b, false, false), point(b, true, false), point(a, true, false), bottom);
        quad(point(a, true, true), point(a, true, false), point(b, true, false), point(b, true, true), edge);
        quad(point(a, false, true), point(b, false, true), point(b, false, false), point(a, false, false), edge);
    }
}

void tail(MeshBuilder& mesh)
{
    const QColor top("#d8e1e6"), fin("#26516a"), accent("#e88024");
    for (int side : {-1, 1})
    {
        const QVector3D root(side * 2.5f, 1, 33), tip(side * 20.0f, 2.5f, 43);
        const QVector3D end(side * 19.0f, 2.5f, 45), back(side * 2.5f, 1, 43);
        if (side < 0)
        {
            mesh.quad(root, tip, end, back, top);
            mesh.quad(back - QVector3D(0, 0.35f, 0), end - QVector3D(0, 0.35f, 0), tip - QVector3D(0, 0.35f, 0),
                      root - QVector3D(0, 0.35f, 0), top);
        }
        else
        {
            mesh.quad(back, end, tip, root, top);
            mesh.quad(root - QVector3D(0, 0.35f, 0), tip - QVector3D(0, 0.35f, 0), end - QVector3D(0, 0.35f, 0),
                      back - QVector3D(0, 0.35f, 0), top);
        }
    }
    mesh.quad(QVector3D(-0.4f, 2, 31), QVector3D(-0.4f, 15, 41), QVector3D(-0.4f, 15, 44), QVector3D(-0.4f, 2, 47),
              fin);
    mesh.quad(QVector3D(0.4f, 2, 47), QVector3D(0.4f, 15, 44), QVector3D(0.4f, 15, 41), QVector3D(0.4f, 2, 31), fin);
    mesh.quad(QVector3D(-0.42f, 11, 38), QVector3D(-0.42f, 15, 41), QVector3D(-0.42f, 15, 44),
              QVector3D(-0.42f, 11, 41), accent);
    mesh.quad(QVector3D(0.42f, 11, 41), QVector3D(0.42f, 15, 44), QVector3D(0.42f, 15, 41), QVector3D(0.42f, 11, 38),
              accent);
}
}  // namespace

AircraftGeometry::AircraftGeometry(QQuick3DObject* parent) : QQuick3DGeometry(parent)
{
    MeshBuilder mesh;
    body(mesh, 0, 0,
         {{-50, 0.1f},
          {-48, 1.7f},
          {-44, 3.2f},
          {-39, 4.3f},
          {-30, 4.5f},
          {22, 4.5f},
          {34, 3.8f},
          {44, 2.2f},
          {50, 0.1f}},
         0.93f, QColor("#eef2f3"));
    wing(mesh, -1);
    wing(mesh, 1);
    tail(mesh);
    for (float x : {-17.5f, 17.5f})
    {
        body(mesh, x, -4.7f, {{-12, 2.1f}, {-11, 2.8f}, {-7, 3.1f}, {1, 3.0f}, {5, 2.2f}, {7, 0.3f}}, 1,
             QColor("#dce4e8"));
        body(mesh, x, -4.7f, {{-12.05f, 0.1f}, {-12.0f, 2.15f}}, 1, QColor("#283c49"));
    }
    mesh.quad(QVector3D(-2.4f, 4.0f, -39), QVector3D(2.4f, 4.0f, -39), QVector3D(2.2f, 2.9f, -43),
              QVector3D(-2.2f, 2.9f, -43), QColor("#253e50"));
    setStride(10 * sizeof(float));
    setPrimitiveType(PrimitiveType::Triangles);
    addAttribute(Attribute::PositionSemantic, 0, Attribute::F32Type);
    addAttribute(Attribute::NormalSemantic, 3 * sizeof(float), Attribute::F32Type);
    addAttribute(Attribute::ColorSemantic, 6 * sizeof(float), Attribute::F32Type);
    setVertexData(mesh.data);
    setBounds(QVector3D(-50, -8, -50), QVector3D(50, 15, 50));
}
