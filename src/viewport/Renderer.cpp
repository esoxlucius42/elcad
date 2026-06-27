#include "viewport/Renderer.h"
#include "core/Logger.h"
#include "document/Document.h"
#include "document/Body.h"
#include "sketch/Sketch.h"
#include <QMatrix3x3>

#ifdef ELCAD_HAVE_OCCT
#include <BRepBuilderAPI_MakePolygon.hxx>
#include <BRepBuilderAPI_MakeFace.hxx>
#include <BRepBuilderAPI_MakeWire.hxx>
#include <TopoDS.hxx>
#include <gp_Pnt.hxx>
#endif

namespace elcad {

// ── Ring-buffer helper for highlight data ─────────────────────────────────────

void Renderer::reserveHighlightBuffer(std::vector<QVector3D>& buf,
                                      size_t& head, size_t& tail, size_t needed)
{
    // If the current ring region is too small, reset to beginning
    if (buf.size() - tail + head < needed) {
        head = 0;
        tail = 0;
    }
    if (buf.capacity() < kHighlightCapacity) {
        buf.reserve(kHighlightCapacity);
    }
}

bool Renderer::bindPhongSurfacePass(const QMatrix4x4& model,
                                    const QMatrix4x4& view,
                                    const QMatrix4x4& proj,
                                    const QMatrix3x3& normalMat,
                                    const QVector3D& objectColor,
                                    const QVector3D& camPos,
                                    float alpha)
{
    if (!m_phong.isValid()) {
        return false;
    }

    m_phong.bind();
    m_phong.setMat4("uModel", model);
    m_phong.setMat4("uView", view);
    m_phong.setMat4("uProjection", proj);
    m_phong.setMat3("uNormalMatrix", normalMat);
    m_phong.setVec3("uLightDir", m_lightDir.normalized());
    m_phong.setVec3("uLightColor", m_lightColor);
    m_phong.setVec3("uObjectColor", objectColor);
    m_phong.setVec3("uViewPos", camPos);
    m_phong.setVec3("uSkyColor", m_skyColor);
    m_phong.setVec3("uGroundColor", m_groundColor);
    m_phong.setVec3("uFillDir", m_fillDir.normalized());
    m_phong.setVec3("uFillColor", m_fillColor);
    m_phong.setFloat("uAlpha", alpha);
    return true;
}

void Renderer::initialize()
{
    if (m_initialized) return;
    initializeOpenGLFunctions();

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_MULTISAMPLE);
    glEnable(GL_LINE_SMOOTH);

    m_grid.initialize();
    m_originMarker.initialize();
    m_phong.load(":/shaders/phong.vert", ":/shaders/phong.frag");
    m_edge.load(":/shaders/edge.vert",   ":/shaders/edge.frag");
    m_sketchRenderer.initialize();
    m_gizmo.initialize();

    // Highlight buffers
    glGenVertexArrays(1, &m_highlightVao);
    glGenBuffers(1, &m_highlightVbo);

    // Face highlight buffers
    glGenVertexArrays(1, &m_faceHighlightVao);
    glGenBuffers(1, &m_faceHighlightVbo);

    m_initialized = true;
    LOG_INFO("Renderer initialised — phong shader valid={}, edge shader valid={}",
             m_phong.isValid(), m_edge.isValid());
}

void Renderer::resize(int w, int h)
{
    m_width  = w;
    m_height = h;
    glViewport(0, 0, w, h);
}

void Renderer::render(Camera& camera, Document* doc,
                      const std::vector<SketchEntity>* sketchPreview,
                      const SnapResult* snapResult,
                      float devicePixelRatio)
{
    glClearColor(0.2f, 0.2f, 0.2f, 1.0f); // #333333
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    QMatrix4x4 view = camera.viewMatrix();
    QMatrix4x4 proj = camera.projectionMatrix();

    if (m_gridVisible)
        m_grid.render(view, proj, camera.invertedVP(), camera.nearPlane(), camera.farPlane());

    m_originMarker.render(view, proj);

    if (!doc) return;

    QVector3D camPos = camera.position();

    // Opaque pass: draw all body faces first, then edges on top
    glDisable(GL_CULL_FACE);
    glPolygonOffset(1.f, 1.f);
    glEnable(GL_POLYGON_OFFSET_FILL);

    for (auto& bodyPtr : doc->bodies()) {
        Body* body = bodyPtr.get();
        if (!body->visible()) continue;
        drawBody(body, view, proj, camPos, doc);
    }

    glDisable(GL_POLYGON_OFFSET_FILL);

    // ── Preview ghost pass ────────────────────────────────────────────────────
#ifdef ELCAD_HAVE_OCCT
    if (m_hasPreview) {
        // Build the MeshBuffer here (GL context is current) if shape changed
        if (m_previewDirty) {
            m_previewMesh = std::make_unique<MeshBuffer>();
            m_previewMesh->build(m_previewShape, 0.02f);
            m_previewDirty = false;
            LOG_DEBUG("Preview mesh built: {} triangles", m_previewMesh->triangleCount() / 3);
        }

        if (m_previewMesh && !m_previewMesh->isEmpty()) {
            // Preview uses the same single-pass Phong path as committed bodies so
            // two-sided visibility comes from shared shading, not extra geometry.
            setupPreviewRenderState();

            QMatrix4x4 model;
            QMatrix3x3 normalMat = model.normalMatrix();
            if (bindPhongSurfacePass(model, view, proj, normalMat,
                                     QVector3D(0.25f, 0.85f, 0.95f), camPos, 0.45f)) {
                m_previewMesh->drawTriangles();
                m_phong.release();
            }

            restoreDefaultRenderState();
        }
    }
#endif

    // ── Gizmo overlay (translate/rotate/scale handles) ────────────────────────
    // Extrude1D gizmo is managed by ViewportWidget — skip auto-management for it.
    if (!m_activeSketch) {
        if (m_gizmo.mode() != GizmoMode::Extrude1D) {
            Body* selected = doc->singleSelectedBody();
            if (selected && !selected->hasBbox())
                selected = nullptr;
            m_gizmo.setVisible(selected != nullptr);
            if (selected && !m_gizmo.isDragging()) {
                m_gizmo.setPosition((selected->bboxMin() + selected->bboxMax()) * 0.5f);
            }
        }
        if (m_gizmo.visible())
            m_gizmo.draw(view, proj, camPos, m_width, m_height, camera.fov());
    } else {
        // In sketch mode, hide the body gizmo but leave Extrude1D alone
        if (m_gizmo.mode() != GizmoMode::Extrude1D)
            m_gizmo.setVisible(false);
        if (m_gizmo.mode() == GizmoMode::Extrude1D && m_gizmo.visible())
            m_gizmo.draw(view, proj, camPos, m_width, m_height, camera.fov());
    }

    // ── Sketch overlay ────────────────────────────────────────────────────────
    if (m_activeSketch) {
        static const std::vector<SketchEntity> empty;
        const std::vector<SketchEntity>& preview = sketchPreview ? *sketchPreview : empty;
        m_sketchRenderer.render(*m_activeSketch, view, proj, preview, snapResult);
    }

    // ── Completed sketch overlays (shown when not actively editing) ───────────
    if (!m_activeSketch && doc && !m_hasPreview) {
        const auto& selection = doc->selectionItems();

        for (const auto& sketchPtr : doc->sketches()) {
            if (!sketchPtr->visible()) continue;
            quint64 hoveredEntityId        = 0;
            int     hoveredAreaIndex       = -1;
            quint64 hoveredCircleEntityId  = 0;

            if (m_hasSketchHover && m_sketchHover.sketchId == sketchPtr->id()) {
                using T = Document::SelectedItem::Type;
                if (m_sketchHover.type == T::SketchLine ||
                    m_sketchHover.type == T::SketchPoint)
                    hoveredEntityId = m_sketchHover.entityId;
                else if (m_sketchHover.type == T::SketchArea) {
                    if (m_sketchHover.index == -1)
                        hoveredCircleEntityId = m_sketchHover.entityId;
                    else
                        hoveredAreaIndex = m_sketchHover.index;
                }
            }

            std::vector<quint64> selectedEntityIds;
            std::vector<int>     selectedAreaIndices;
            std::vector<quint64> selectedCircleEntityIds;
            using T = Document::SelectedItem::Type;
            for (const auto& sel : selection) {
                if (sel.sketchId != sketchPtr->id()) continue;
                if (sel.type == T::SketchLine || sel.type == T::SketchPoint)
                    selectedEntityIds.push_back(sel.entityId);
                else if (sel.type == T::SketchArea) {
                    if (sel.index == -1)
                        selectedCircleEntityIds.push_back(sel.entityId);
                    else
                        selectedAreaIndices.push_back(sel.index);
                }
            }

            m_sketchRenderer.renderInactive(*sketchPtr, view, proj,
                                             hoveredEntityId, selectedEntityIds,
                                             hoveredAreaIndex, hoveredCircleEntityId,
                                             selectedAreaIndices, selectedCircleEntityIds);
        }
    }
}

void Renderer::drawBody(Body* body, const QMatrix4x4& view, const QMatrix4x4& proj,
                        const QVector3D& camPos, Document* doc)
{
#ifndef ELCAD_HAVE_OCCT
    Q_UNUSED(body) Q_UNUSED(view) Q_UNUSED(proj) Q_UNUSED(camPos) Q_UNUSED(doc)
    return;
#else
    if (!body->hasShape()) return;

    MeshBuffer* mesh = getMeshBuffer(body);
    if (!mesh || mesh->isEmpty()) return;

    QMatrix4x4 model;  // identity — shapes are stored in world space

    // Normal matrix = transpose(inverse(model)) — identity here
    QMatrix3x3 normalMat = model.normalMatrix();

    // Body colour: brighter when selected (whole-body selection)
    QColor c = body->color();
    if (body->selected())
        c = c.lighter(140);

    QVector3D objColor(c.redF(), c.greenF(), c.blueF());

    // ── Phong-shaded triangles ────────────────────────────────────────────────
    if (bindPhongSurfacePass(model, view, proj, normalMat, objColor, camPos, 1.0f)) {
        mesh->drawTriangles();
        m_phong.release();
    }

    // ── Edge lines ────────────────────────────────────────────────────────────
    if (m_edge.isValid()) {
        QVector3D edgeColor = body->selected()
            ? QVector3D(1.0f, 0.7f, 0.0f)   // gold when selected
            : QVector3D(0.05f, 0.05f, 0.05f); // near-black otherwise

        m_edge.bind();
        m_edge.setMat4("uModel",      model);
        m_edge.setMat4("uView",       view);
        m_edge.setMat4("uProjection", proj);
        m_edge.setVec3("uColor",      edgeColor);

        glLineWidth(1.2f);
        mesh->drawEdges();
        m_edge.release();
    }

    // ── Per-item highlights (faces/edges/vertices) — ring-buffer pattern ──────
    const auto selItems = doc ? doc->selectionItems() : std::vector<Document::SelectedItem>{};
    if (!selItems.empty()) {
        const auto& pv = mesh->pickVertices();
        const auto& pi = mesh->pickIndices();

        // Reserve ring-buffer capacity once
        reserveHighlightBuffer(m_highlightCentroids, m_hlCentroidHead, m_hlCentroidTail, selItems.size());
        reserveHighlightBuffer(m_highlightVerts,     m_hlVertHead,     m_hlVertTail,     selItems.size());
        reserveHighlightBuffer(m_highlightEdges,     m_hlEdgeHead,     m_hlEdgeTail,     selItems.size() * 2);
        reserveHighlightBuffer(m_highlightFillVerts, m_hlFillHead,     m_hlFillTail,     selItems.size() * 3);

        // Populate ring buffers (data written at tail, upload uses head..tail)
        for (const auto& s : selItems) {
            if (s.bodyId != body->id()) continue;

            // Guard: skip selections with invalid index (-1 is the sentinel for "no index")
            // Casting -1 to size_t wraps to UINT64_MAX, which causes silent OOB reads below.
            if (s.index < 0) continue;

            if (s.type == Document::SelectedItem::Type::Face) {
                int tri = s.index;
                size_t base = static_cast<size_t>(tri) * 3;
                if (base + 2 >= pi.size()) continue;
                // Validate that the stored indices are valid vertex references
                unsigned i0 = pi[base], i1 = pi[base+1], i2 = pi[base+2];
                if (i0 >= pv.size() || i1 >= pv.size() || i2 >= pv.size()) continue;

                const QVector3D& a = pv[i0];
                const QVector3D& b = pv[i1];
                const QVector3D& c = pv[i2];
                m_highlightCentroids[m_hlCentroidTail++] = (a + b + c) / 3.0f;

                // Full triangle vertices for fill highlight
                m_highlightFillVerts[m_hlFillTail++] = a;
                m_highlightFillVerts[m_hlFillTail++] = b;
                m_highlightFillVerts[m_hlFillTail++] = c;
            } else if (s.type == Document::SelectedItem::Type::Vertex) {
                int vid = s.index;
                if (vid >= 0 && static_cast<size_t>(vid) < pv.size())
                    m_highlightVerts[m_hlVertTail++] = pv[vid];
            } else if (s.type == Document::SelectedItem::Type::Edge) {
                int enc = s.index;
                int tri = enc / 3;
                int local = enc % 3;
                size_t base = static_cast<size_t>(tri) * 3;
                if (base + 2 >= pi.size()) continue;
                int i0 = pi[base + local];
                int i1 = pi[base + ((local + 1) % 3)];
                if (i0 < 0 || i0 >= static_cast<int>(pv.size())) continue;
                if (i1 < 0 || i1 >= static_cast<int>(pv.size())) continue;
                m_highlightEdges[m_hlEdgeTail++] = pv[i0];
                m_highlightEdges[m_hlEdgeTail++] = pv[i1];
            }
        }

        // ── Filled face highlights (translucent yellow) ───────────────────────
        {
            size_t count = m_hlFillTail - m_hlFillHead;
            if (count > 0) {
                glEnable(GL_POLYGON_OFFSET_FILL);
                glPolygonOffset(-1.f, -1.f);
                m_edge.bind();
                m_edge.setMat4("uModel", model);
                m_edge.setMat4("uView", view);
                m_edge.setMat4("uProjection", proj);
                m_edge.setVec3("uColor", QVector3D(1.0f, 0.7f, 0.0f));

                glBindVertexArray(m_faceHighlightVao);
                glBindBuffer(GL_ARRAY_BUFFER, m_faceHighlightVbo);
                glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(count * sizeof(QVector3D)),
                             m_highlightFillVerts.data() + m_hlFillHead, GL_DYNAMIC_DRAW);
                glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
                glEnableVertexAttribArray(0);

                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(count));
                glDisable(GL_BLEND);

                glDisableVertexAttribArray(0);
                glBindBuffer(GL_ARRAY_BUFFER, 0);
                glBindVertexArray(0);
                m_edge.release();
                glDisable(GL_POLYGON_OFFSET_FILL);

                m_hlFillHead = m_hlFillTail;
            }
        }

        // ── Vertex points ─────────────────────────────────────────────────────
        {
            size_t count = m_hlVertTail - m_hlVertHead;
            if (count > 0) {
                m_edge.bind();
                m_edge.setMat4("uModel", model);
                m_edge.setMat4("uView", view);
                m_edge.setMat4("uProjection", proj);
                m_edge.setVec3("uColor", QVector3D(0.95f, 0.95f, 0.2f));

                glBindVertexArray(m_highlightVao);
                glBindBuffer(GL_ARRAY_BUFFER, m_highlightVbo);
                glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(count * sizeof(QVector3D)),
                             m_highlightVerts.data() + m_hlVertHead, GL_DYNAMIC_DRAW);
                glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
                glEnableVertexAttribArray(0);
                glPointSize(10.0f);
                glDrawArrays(GL_POINTS, 0, static_cast<GLsizei>(count));
                glDisableVertexAttribArray(0);
                glBindBuffer(GL_ARRAY_BUFFER, 0);
                glBindVertexArray(0);
                m_edge.release();

                m_hlVertHead = m_hlVertTail;
            }
        }

        // ── Edge lines ────────────────────────────────────────────────────────
        {
            size_t count = m_hlEdgeTail - m_hlEdgeHead;
            if (count > 0) {
                m_edge.bind();
                m_edge.setMat4("uModel", model);
                m_edge.setMat4("uView", view);
                m_edge.setMat4("uProjection", proj);
                m_edge.setVec3("uColor", QVector3D(0.95f, 0.95f, 0.2f));

                glBindVertexArray(m_highlightVao);
                glBindBuffer(GL_ARRAY_BUFFER, m_highlightVbo);
                glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(count * sizeof(QVector3D)),
                             m_highlightEdges.data() + m_hlEdgeHead, GL_DYNAMIC_DRAW);
                glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 0, nullptr);
                glEnableVertexAttribArray(0);
                glLineWidth(2.5f);
                glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(count));
                glDisableVertexAttribArray(0);
                glBindBuffer(GL_ARRAY_BUFFER, 0);
                glBindVertexArray(0);
                m_edge.release();

                m_hlEdgeHead = m_hlEdgeTail;
            }
        }
    }
#endif
}

MeshBuffer* Renderer::getMeshBuffer(Body* body)
{
#ifndef ELCAD_HAVE_OCCT
    Q_UNUSED(body)
    return nullptr;
#else
    quint64 id = body->id();
    auto it = m_meshCache.find(id);

    if (it == m_meshCache.end() || body->meshDirty()) {
        LOG_DEBUG("Tessellating body id={} name='{}' — building GPU mesh",
                  id, body->name().toStdString());

        // Adaptive tessellation: start with default deflection and increase (coarsen)
        // if triangle count is excessively large. This avoids OOM/slow selection on very
        // fine tessellations (e.g., spheres created with small deflection).
        const int kMaxTriangles = 30000; // safe upper bound for triangle count
        const int kMaxAttempts = 6;
        float deflection = 0.01f; // starting chord deflection (mm)
        int triCount = 0;
        std::unique_ptr<MeshBuffer> finalBuf;

        for (int attempt = 0; attempt < kMaxAttempts; ++attempt) {
            auto buf = std::make_unique<MeshBuffer>();
            buf->build(body->shape(), deflection);
            triCount = buf->triangleCount() / 3;

            LOG_DEBUG("Tessellated attempt {}: deflection={} -> triangles={}", attempt, deflection, triCount);

            // Acceptable triangle count
            if (triCount <= kMaxTriangles) {
                finalBuf = std::move(buf);
                break;
            }

            // Keep the last built mesh as a fallback if all attempts fail
            finalBuf = std::move(buf);
            LOG_INFO("Body id={} name='{}' produced {} triangles (> {}), increasing deflection",
                     id, body->name().toStdString(), triCount, kMaxTriangles);
            deflection *= 2.0f; // coarsen mesh
        }

        if (!finalBuf) {
            // Fallback: build once with larger deflection
            finalBuf = std::make_unique<MeshBuffer>();
            finalBuf->build(body->shape(), deflection);
            triCount = finalBuf->triangleCount() / 3;
        }

        body->setMeshDirty(false);
        body->setBbox(finalBuf->bboxMin(), finalBuf->bboxMax());
        body->setTriangleCount(finalBuf->triangleCount() / 3);

        LOG_DEBUG("Tessellation done — body id={} name='{}' triangles={} "
                  "bbox=({:.2f},{:.2f},{:.2f})-({:.2f},{:.2f},{:.2f})",
                  id, body->name().toStdString(), triCount,
                  finalBuf->bboxMin().x(), finalBuf->bboxMin().y(), finalBuf->bboxMin().z(),
                  finalBuf->bboxMax().x(), finalBuf->bboxMax().y(), finalBuf->bboxMax().z());

        if (triCount == 0)
            LOG_WARN("Body id={} name='{}' produced zero triangles — shape may be empty or degenerate",
                     id, body->name().toStdString());

        MeshBuffer* ptr = finalBuf.get();
        m_meshCache[id] = std::move(finalBuf);
        return ptr;
    }
    return it->second.get();
#endif
}

void Renderer::invalidateMesh(quint64 bodyId)
{
    LOG_DEBUG("Invalidating GPU mesh cache for body id={}", bodyId);
    m_meshCache.erase(bodyId);
}

void Renderer::clearMeshCache()
{
    LOG_DEBUG("Clearing entire GPU mesh cache ({} entries)", m_meshCache.size());
    m_meshCache.clear();
}

#ifdef ELCAD_HAVE_OCCT
void Renderer::setPreviewShape(const TopoDS_Shape& shape)
{
    // Only store the shape here — the MeshBuffer (GPU upload) is built lazily
    // inside render() where an OpenGL context is guaranteed to be current.
    m_previewShape = shape;
    m_previewDirty = true;
    m_hasPreview   = true;
    m_previewMesh.reset();
    LOG_DEBUG("Preview shape queued for next render");
}
#endif

void Renderer::clearPreviewShape()
{
    m_previewMesh.reset();
    m_hasPreview   = false;
    m_previewDirty = false;
#ifdef ELCAD_HAVE_OCCT
    m_previewShape = TopoDS_Shape{};
#endif
}

Body* Renderer::pickBody(const QVector3D& rayOrigin, const QVector3D& rayDir, Document* doc)
{
#ifndef ELCAD_HAVE_OCCT
    Q_UNUSED(rayOrigin) Q_UNUSED(rayDir) Q_UNUSED(doc)
    return nullptr;
#else
    if (!doc) return nullptr;

    Body* closest = nullptr;
    float minT    = std::numeric_limits<float>::max();

    // If a mesh is excessively large, skip per-triangle intersection and fall back
    // to a fast AABB test to avoid long stalls or crashes during selection.
    const int kSelectionTriangleLimit = 20000; // triangles

    auto rayAabb = [](const QVector3D& o, const QVector3D& d,
                      const QVector3D& bmin, const QVector3D& bmax, float& tMin) -> bool {
        float tmax = std::numeric_limits<float>::max();
        tMin = -std::numeric_limits<float>::max();
        for (int i = 0; i < 3; ++i) {
            float inv = (d[i] != 0.f) ? 1.f / d[i] : std::numeric_limits<float>::max();
            float t1 = (bmin[i] - o[i]) * inv;
            float t2 = (bmax[i] - o[i]) * inv;
            if (t1 > t2) std::swap(t1, t2);
            tMin = std::max(tMin, t1);
            tmax = std::min(tmax, t2);
            if (tmax < tMin) return false;
        }
        return tmax > 0.f;
    };

    for (auto& bodyPtr : doc->bodies()) {
        Body* body = bodyPtr.get();
        if (!body->visible()) continue;

        MeshBuffer* mesh = getMeshBuffer(body);
        if (!mesh || mesh->isEmpty()) continue;

        float t; int triIdx; float u,v;
        // Always perform per-triangle intersection to get accurate closest hit
        if (mesh->rayIntersectDetailed(rayOrigin, rayDir, t, triIdx, u, v)) {
            if (t < minT) {
                minT = t;
                closest = body;
            }
        }
    }

    if (closest)
        LOG_DEBUG("Ray pick: hit body id={} name='{}' t={:.4f}",
                  closest->id(), closest->name().toStdString(), minT);
    else
        LOG_TRACE("Ray pick: no hit");

    return closest;
#endif
}

bool Renderer::pickHit(const QVector3D& rayOrigin, const QVector3D& rayDir, Document* doc, Document::SelectedItem& outHit)
{
#ifndef ELCAD_HAVE_OCCT
    Q_UNUSED(rayOrigin) Q_UNUSED(rayDir) Q_UNUSED(doc) Q_UNUSED(outHit)
    return false;
#else
    outHit = {};
    if (!doc) return false;

    // Diagnostic: log incoming ray
    LOG_DEBUG("pickHit: rayOrigin=({:.3f},{:.3f},{:.3f}) rayDir=({:.6f},{:.6f},{:.6f})",
              rayOrigin.x(), rayOrigin.y(), rayOrigin.z(), rayDir.x(), rayDir.y(), rayDir.z());

    Body* closest = nullptr;
    float minT    = std::numeric_limits<float>::max();
    int   bestTri = -1;
    float bestU = 0.f, bestV = 0.f;

    const int kSelectionTriangleLimit = 20000; // triangles

    auto rayAabb = [](const QVector3D& o, const QVector3D& d,
                      const QVector3D& bmin, const QVector3D& bmax, float& tMin) -> bool {
        float tmax = std::numeric_limits<float>::max();
        tMin = -std::numeric_limits<float>::max();
        for (int i = 0; i < 3; ++i) {
            float inv = (d[i] != 0.f) ? 1.f / d[i] : std::numeric_limits<float>::max();
            float t1 = (bmin[i] - o[i]) * inv;
            float t2 = (bmax[i] - o[i]) * inv;
            if (t1 > t2) std::swap(t1, t2);
            tMin = std::max(tMin, t1);
            tmax = std::min(tmax, t2);
            if (tmax < tMin) return false;
        }
        return tmax > 0.f;
    };

    for (auto& bodyPtr : doc->bodies()) {
        Body* body = bodyPtr.get();
        if (!body->visible()) continue;

        MeshBuffer* mesh = getMeshBuffer(body);
        if (!mesh || mesh->isEmpty()) continue;

        float t; int triIdx; float u,v;
        int triCount = mesh->triangleCount() / 3;
        if (triCount > kSelectionTriangleLimit && body->hasBbox()) {
            // coarse bbox-based pick; return body-level hit only
            float tAabb;
            if (rayAabb(rayOrigin, rayDir, body->bboxMin(), body->bboxMax(), tAabb)) {
                LOG_DEBUG("Ray pick: AABB hit body id={} tAabb={:.4f} triCount={}", body->id(), tAabb, triCount);
                if (tAabb < minT) {
                    minT = tAabb;
                    closest = body;
                    bestTri = -1;
                }
            }
        } else {
            if (mesh->rayIntersectDetailed(rayOrigin, rayDir, t, triIdx, u, v) && t < minT) {
                // compute centroid and face ordinal for verbose diagnostics
                const auto& pv = mesh->pickVertices();
                const auto& pi = mesh->pickIndices();
                QVector3D centroid(0,0,0);
                size_t base = static_cast<size_t>(triIdx) * 3;
                if (base + 2 < pi.size()) {
                    centroid = (pv[pi[base+0]] + pv[pi[base+1]] + pv[pi[base+2]]) / 3.0f;
                }
                int faceOrd = mesh->faceOrdinalForTriangle(triIdx);
                // Detailed pick debug: report ray, hit point, triangle normal and facing
                QVector3D hitPoint = rayOrigin + rayDir * t;
                MeshBuffer* dbgMesh = mesh;
                QVector3D triNormal = dbgMesh->triangleNormal(triIdx);
                float ndot = QVector3D::dotProduct(triNormal, rayDir);
                LOG_DEBUG("Ray pick: tri hit body id={} tri={} t={:.4f} u={:.4f} v={:.4f} centroid=({:.3f},{:.3f},{:.3f}) faceOrd={} hitPoint=({:.3f},{:.3f},{:.3f}) rayOrigin=({:.3f},{:.3f},{:.3f}) rayDir=({:.6f},{:.6f},{:.6f}) triNormal=({:.6f},{:.6f},{:.6f}) ndot={:.6f}",
                          body->id(), triIdx, t, u, v, centroid.x(), centroid.y(), centroid.z(), faceOrd,
                          hitPoint.x(), hitPoint.y(), hitPoint.z(),
                          rayOrigin.x(), rayOrigin.y(), rayOrigin.z(),
                          rayDir.x(), rayDir.y(), rayDir.z(),
                          triNormal.x(), triNormal.y(), triNormal.z(), ndot);

                minT = t;
                closest = body;
                bestTri = triIdx;
                bestU = u; bestV = v;
            }
        }
    }

    if (!closest) return false;

    Document::SelectedItem item;
    item.bodyId = closest->id();
    item.index = -1;
    item.type = Document::SelectedItem::Type::Body;

    if (bestTri >= 0) {
        // Disable selecting vertices or edges directly — always select the face.
        item.type = Document::SelectedItem::Type::Face;
        item.index = bestTri;
    } else {
        // bestTri < 0 means we only detected a bbox-level hit for a large mesh; leave as Body
    }

    outHit = item;
#ifdef ELCAD_HAVE_OCCT
    if (closest && bestTri >= 0) {
        MeshBuffer* m = getMeshBuffer(closest);
        if (m) {
            const auto& pv = m->pickVertices();
            const auto& pi = m->pickIndices();
            size_t base = static_cast<size_t>(bestTri) * 3;
            if (base + 2 < pi.size()) {
                QVector3D c = (pv[pi[base+0]] + pv[pi[base+1]] + pv[pi[base+2]]) / 3.0f;
                int faceOrd = m->faceOrdinalForTriangle(bestTri);
                LOG_DEBUG("Ray pick: hit body id={} type={} idx={} t={:.4f} (tri={} centroid=({:.3f},{:.3f},{:.3f}) faceOrd={})",
                          outHit.bodyId, static_cast<int>(outHit.type), outHit.index, minT, bestTri, c.x(), c.y(), c.z(), faceOrd);
            } else {
                LOG_DEBUG("Ray pick: hit body id={} type={} idx={} t={:.4f} (tri={})",
                          outHit.bodyId, static_cast<int>(outHit.type), outHit.index, minT, bestTri);
            }
        } else {
            LOG_DEBUG("Ray pick: hit body id={} type={} idx={} t={:.4f} (tri={})",
                      outHit.bodyId, static_cast<int>(outHit.type), outHit.index, minT, bestTri);
        }
    } else {
        LOG_DEBUG("Ray pick: hit body id={} type={} idx={} t={:.4f}", outHit.bodyId, static_cast<int>(outHit.type), outHit.index, minT);
    }
#else
    LOG_DEBUG("Ray pick: hit body id={} type={} idx={} t={:.4f}", outHit.bodyId, static_cast<int>(outHit.type), outHit.index, minT);
#endif
    return true;
#endif
}

bool Renderer::pickHitAt(int px, int py, Document* doc, Camera& camera, Document::SelectedItem& outHit)
{
#ifndef ELCAD_HAVE_OCCT
    Q_UNUSED(px) Q_UNUSED(py) Q_UNUSED(doc) Q_UNUSED(camera) Q_UNUSED(outHit)
    return false;
#else
    outHit = {};
    if (!doc) return false;

    QVector3D rayOrigin, rayDir;
    camera.unprojectRay(px, py, m_width, m_height, rayOrigin, rayDir);
    // For perspective, prefer camera position as origin to avoid near-plane-internal hits
    if (camera.isPerspective()) rayOrigin = camera.position();

    float bestPixelDist = std::numeric_limits<float>::max();
    float bestT = std::numeric_limits<float>::max();
    Document::SelectedItem bestItem;
    bool found = false;

    QMatrix4x4 vp = camera.projectionMatrix() * camera.viewMatrix();

    // Per-body detailed hit check and screen-space projection
    for (auto& bodyPtr : doc->bodies()) {
        Body* body = bodyPtr.get();
        if (!body->visible()) continue;
        MeshBuffer* mesh = getMeshBuffer(body);
        if (!mesh || mesh->isEmpty()) continue;

        float t; int triIdx; float u,v;
        if (!mesh->rayIntersectDetailed(rayOrigin, rayDir, t, triIdx, u, v)) continue;
        if (!(t > 0.f)) continue;

        QVector3D hitPoint = rayOrigin + rayDir * t;
        QVector4D clip = vp * QVector4D(hitPoint, 1.f);
        if (clip.w() == 0.f) continue;
        float ndcX = clip.x() / clip.w();
        float ndcY = clip.y() / clip.w();
        int sx = static_cast<int>((ndcX * 0.5f + 0.5f) * m_width);
        int sy = static_cast<int>((1.f - (ndcY * 0.5f + 0.5f)) * m_height);
        float pdist = std::hypot(float(sx - px), float(sy - py));

        // Prefer hits near the pixel; break ties by smaller t (closer)
        if (pdist < bestPixelDist - 0.5f || (std::abs(pdist - bestPixelDist) < 0.5f && t < bestT)) {
            bestPixelDist = pdist;
            bestT = t;
            // Fill SelectedItem similarly to pickHit
            Document::SelectedItem it;
            it.bodyId = body->id(); it.index = -1; it.type = Document::SelectedItem::Type::Body;

            if (triIdx >= 0) {
                float alpha = 1.0f - u - v;
                const float vertexEps = 1e-3f;
                const float edgeEps = 0.02f;
                if (alpha > 1.0f - vertexEps) { it.type = Document::SelectedItem::Type::Vertex; it.index = triIdx * 3 + 0; }
                else if (u > 1.0f - vertexEps) { it.type = Document::SelectedItem::Type::Vertex; it.index = triIdx * 3 + 1; }
                else if (v > 1.0f - vertexEps) { it.type = Document::SelectedItem::Type::Vertex; it.index = triIdx * 3 + 2; }
                else if (alpha < edgeEps || u < edgeEps || v < edgeEps) {
                    it.type = Document::SelectedItem::Type::Edge;
                    int edgeLocal = 0;
                    if (alpha < edgeEps) edgeLocal = 0;
                    else if (u < edgeEps) edgeLocal = 1;
                    else edgeLocal = 2;
                    it.index = triIdx * 3 + edgeLocal;
                } else {
                    it.type = Document::SelectedItem::Type::Face;
                    it.index = triIdx;
                }
            }
            bestItem = it;
            found = true;
        }
    }

    // Threshold: if best projected hit is within this many pixels, accept it
    const float kPixelThreshold = 12.0f;
    if (found && bestPixelDist <= kPixelThreshold) {
        outHit = bestItem;
        LOG_DEBUG("pickHitAt: choosing body by screen proximity px={},py={} bestDist={} t={} bodyId={}", px, py, bestPixelDist, bestT, outHit.bodyId);
        return true;
    }

    // Do NOT fall back to broad AABB-based pick here — prefer no selection when
    // no per-triangle hit is found under the cursor. This avoids selecting nearby
    // bodies when clicking empty space.
    LOG_DEBUG("pickHitAt: no per-triangle hit near pixel px={},py={}", px, py);
    return false;
#endif
}

int Renderer::faceOrdinalForTriangle(Body* body, int triIndex)
{
#ifndef ELCAD_HAVE_OCCT
    Q_UNUSED(body); Q_UNUSED(triIndex);
    return -1;
#else
    if (!body) return -1;
    MeshBuffer* mesh = getMeshBuffer(body);
    if (!mesh) return -1;
    return mesh->faceOrdinalForTriangle(triIndex);
#endif
}

std::vector<int> Renderer::resolveFaceSelectionTriangles(Body* body, int startTri,
                                                         float angleDeg, float distanceTol)
{
#ifndef ELCAD_HAVE_OCCT
    Q_UNUSED(body) Q_UNUSED(startTri) Q_UNUSED(angleDeg) Q_UNUSED(distanceTol)
    return {};
#else
    std::vector<int> result;
    if (!body) return result;

    MeshBuffer* mesh = getMeshBuffer(body);
    if (!mesh || mesh->isEmpty()) return result;

    const int triCount = mesh->triangleCount() / 3;
    if (startTri < 0 || startTri >= triCount) return result;

    const int faceOrd = mesh->faceOrdinalForTriangle(startTri);
    if (faceOrd >= 0) {
        result.reserve(8);
        for (int tri = 0; tri < triCount; ++tri) {
            if (mesh->faceOrdinalForTriangle(tri) == faceOrd)
                result.push_back(tri);
        }
        if (!result.empty()) {
            LOG_DEBUG("resolveFaceSelectionTriangles: body id={} tri={} faceOrd={} resolved {} triangles",
                      body->id(), startTri, faceOrd, result.size());
            return result;
        }
    }

    result = expandFaceSelection(body, startTri, angleDeg, distanceTol);
    LOG_DEBUG("resolveFaceSelectionTriangles: body id={} tri={} fell back to mesh expansion -> {} triangles",
              body->id(), startTri, result.size());
    return result;
#endif
}

QVector3D Renderer::triangleNormal(Body* body, int triIndex)
{
    if (!body) return {0, 1, 0};
    MeshBuffer* mesh = getMeshBuffer(body);
    if (!mesh || mesh->isEmpty()) return {0, 1, 0};
    if (triIndex < 0 || triIndex >= mesh->triangleCount()) return {0, 1, 0};
    return mesh->triangleNormal(triIndex);
}

QVector3D Renderer::triangleCentroid(Body* body, int triIndex)
{
    if (!body) return {0, 0, 0};
    MeshBuffer* mesh = getMeshBuffer(body);
    if (!mesh || mesh->isEmpty()) return {0, 0, 0};
    const auto& verts   = mesh->pickVertices();
    const auto& indices = mesh->pickIndices();
    int base = triIndex * 3;
    if (base + 2 >= static_cast<int>(indices.size())) return {0, 0, 0};
    unsigned i0 = indices[base], i1 = indices[base + 1], i2 = indices[base + 2];
    if (i0 >= verts.size() || i1 >= verts.size() || i2 >= verts.size()) return {0, 0, 0};
    return (verts[i0] + verts[i1] + verts[i2]) / 3.0f;
}

std::vector<int> Renderer::expandFaceSelection(Body* body, int startTri, float angleDeg, float distanceTol)
{
#ifndef ELCAD_HAVE_OCCT
    Q_UNUSED(body) Q_UNUSED(startTri) Q_UNUSED(angleDeg) Q_UNUSED(distanceTol)
    return {};
#else
    std::vector<int> result;
    if (!body) return result;

    MeshBuffer* mesh = getMeshBuffer(body);
    if (!mesh || mesh->isEmpty()) return result;

    mesh->ensureAdjacencyComputed();
    const auto& neighbors = mesh->triangleNeighbors();
    int triCount = static_cast<int>(mesh->triangleCount() / 3);
    if (startTri < 0 || startTri >= triCount) return result;

    const auto& pv = mesh->pickVertices();
    const auto& pi = mesh->pickIndices();
    float angleTolRad = qDegreesToRadians(angleDeg);
    float cosAngleTol = std::cos(angleTolRad);

    // BFS (per-edge/local threshold: compare neighbor normal to current triangle normal)
    std::vector<char> visited(triCount, 0);
    std::vector<int> stack;
    stack.push_back(startTri);
    visited[startTri] = 1;

    while (!stack.empty()) {
        int cur = stack.back(); stack.pop_back();
        result.push_back(cur);

        // current triangle reference normal/plane
        QVector3D curN = mesh->triangleNormal(cur);
        size_t curBase = static_cast<size_t>(cur) * 3;
        if (curBase + 2 >= pi.size()) continue;
        unsigned int vi0 = pi[curBase+0];
        if (vi0 >= pv.size()) continue;
        QVector3D curV0 = pv[vi0];

        for (int nb : neighbors[cur]) {
            if (nb < 0 || nb >= triCount) continue;
            if (visited[nb]) continue;

            QVector3D n = mesh->triangleNormal(nb);
            // angle via dot product (normals are unit) using current triangle normal
            float d = QVector3D::dotProduct(curN, n);
            if (d < cosAngleTol) continue;

            // For curved surfaces (cylinders/spheres) plane distance check is too strict and prevents
            // expansion. Rely on per-edge normal angle for traversal; keep the distance check optional
            // by only enforcing it if distanceTol > 0 and model is expected to be planar. For now,
            // skip the distance check to allow selection across smoothly curved surfaces.

            visited[nb] = 1;
            stack.push_back(nb);
        }
    }

    return result;
#endif
}

#ifdef ELCAD_HAVE_OCCT
// Build a TopoDS_Face from a set of mesh triangle indices. This constructs the boundary loop(s)
// from the triangles and builds a polygonal wire/face. Returns a null face on failure.
TopoDS_Face Renderer::buildFaceFromTriangles(Body* body, const std::vector<int>& triIndices)
{
    TopoDS_Face nullFace;
    if (!body || triIndices.empty()) return nullFace;

    MeshBuffer* mesh = getMeshBuffer(body);
    if (!mesh || mesh->isEmpty()) return nullFace;

    const auto& pv = mesh->pickVertices();
    const auto& pi = mesh->pickIndices();

    // Build edge map counting usages within the tri set
    struct EdgeKey { unsigned int a,b; };
    struct EdgeHash { size_t operator()(EdgeKey const& k) const noexcept { return (static_cast<size_t>(k.a) << 32) ^ static_cast<size_t>(k.b); } };
    struct EdgeEq { bool operator()(EdgeKey const& x, EdgeKey const& y) const noexcept { return x.a==y.a && x.b==y.b; } };

    std::unordered_map<EdgeKey, int, EdgeHash, EdgeEq> edgeCount;
    edgeCount.reserve(triIndices.size()*3);

    for (int tri : triIndices) {
        size_t base = static_cast<size_t>(tri) * 3;
        if (base + 2 >= pi.size()) continue;
        unsigned int i0 = pi[base+0];
        unsigned int i1 = pi[base+1];
        unsigned int i2 = pi[base+2];
        if (i0 >= pv.size() || i1 >= pv.size() || i2 >= pv.size()) continue;
        std::array<std::pair<unsigned int,unsigned int>,3> edges = {{{i0,i1},{i1,i2},{i2,i0}}};
        for (auto e : edges) {
            unsigned int a = std::min(e.first, e.second);
            unsigned int b = std::max(e.first, e.second);
            EdgeKey k{a,b};
            edgeCount[k] = edgeCount[k] + 1;
        }
    }

    // Border edges are those with count == 1
    std::vector<std::pair<unsigned int,unsigned int>> borderEdges;
    for (const auto& kv : edgeCount) {
        if (kv.second == 1) borderEdges.push_back({kv.first.a, kv.first.b});
    }

    if (borderEdges.empty()) {
        LOG_ERROR("buildFaceFromTriangles: no border edges (maybe selection is closed manifold)");
        return nullFace;
    }

    // Build adjacency for border loop ordering
    std::unordered_map<unsigned int, std::vector<unsigned int>> adj;
    for (auto e : borderEdges) {
        adj[e.first].push_back(e.second);
        adj[e.second].push_back(e.first);
    }

    // Find a start vertex (degree==1 preferred)
    unsigned int startV = borderEdges[0].first;
    for (const auto& kv : adj) { if (kv.second.size() == 1) { startV = kv.first; break; } }

    // Walk loop(s) — only handle first outer loop
    std::vector<unsigned int> loop;
    loop.push_back(startV);
    unsigned int cur = startV;
    unsigned int prev = std::numeric_limits<unsigned int>::max();
    while (true) {
        const auto& nbrs = adj[cur];
        unsigned int next = std::numeric_limits<unsigned int>::max();
        for (unsigned int n : nbrs) if (n != prev) { next = n; break; }
        if (next == std::numeric_limits<unsigned int>::max()) break;
        if (next == startV) break;
        loop.push_back(next);
        prev = cur; cur = next;
        if (loop.size() > borderEdges.size()+2) break; // avoid infinite loops
    }

    if (loop.size() < 3) {
        LOG_ERROR("buildFaceFromTriangles: extracted loop too small: {}", loop.size());
        return nullFace;
    }

    // Build OCCT polygon wire
    BRepBuilderAPI_MakePolygon poly;
    for (unsigned int vi : loop) {
        if (vi >= pv.size()) continue;
        const QVector3D& p = pv[vi];
        poly.Add(gp_Pnt(p.x(), p.y(), p.z()));
    }
    poly.Close();
    if (!poly.IsDone()) {
        LOG_ERROR("buildFaceFromTriangles: polygon construction failed");
        return nullFace;
    }

    BRepBuilderAPI_MakeFace faceMaker(poly.Wire());
    if (!faceMaker.IsDone()) {
        LOG_ERROR("buildFaceFromTriangles: MakeFace failed");
        return nullFace;
    }

    TopoDS_Face f = TopoDS::Face(faceMaker.Face());
    LOG_DEBUG("buildFaceFromTriangles: built face with loop size {} triCount={}", loop.size(), triIndices.size());
    return f;
}
#endif

// ── Preview render state helpers ─────────────────────────────────────────────
// Setup translucent ghost rendering without persistent culling side effects.
void Renderer::setupPreviewRenderState()
{
    glDepthMask(GL_FALSE);       // No depth writes (ghost effect)
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

// Restore default render state after preview pass
void Renderer::restoreDefaultRenderState()
{
    glDepthMask(GL_TRUE);        // Re-enable depth writes
    glDisable(GL_CULL_FACE);
}

} // namespace elcad
