// -*- mode: c++; c-basic-offset: 4; indent-tabs-mode: nil -*-
/*
 * sphere_display.cpp
 *
 * Vega Strike - Space Simulation, Combat and Trading
 * Copyright (C) 2001-2026 The Vega Strike Contributors:
 * Project creator: Daniel Horn
 * Original development team: As listed in the AUTHORS file
 * Current development team: Roy Falk, Benjamen R. Meyer, Stephen G. Tuggy
 *
 * https://github.com/vegastrike/Vega-Strike-Engine-Source
 *
 * This file is part of Vega Strike.
 *
 * Vega Strike is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Vega Strike is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Vega Strike.  If not, see <https://www.gnu.org/licenses/>.
 */


#include "sphere_display.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "cmd/unit_generic.h"
#include "cmd/unit_util.h"
#include "gfx_generic/mesh.h"
#include "root_generic/configxml.h"
#include "root_generic/lin_time.h"  // GetElapsedTime
#include "root_generic/vega_profile.h"
#include "src/gfxlib.h"
#include "src/physics.h"
#include "viewarea.h"

#define TRACK_SIZE 2.0
#define CLOUD_POINT_SIZE 1.5

namespace {

bool IsBody(const Radar::Track::Type::Value type) {
    return type == Radar::Track::Type::Planet
            || type == Radar::Track::Type::DeadPlanet
            || type == Radar::Track::Type::Star;
}

// Anything with geometry is drawn as a cloud of its own mesh vertices. Celestial bodies are the
// exception: they are spheres, so sampling the surface is cheaper than their mesh and reads better.
bool HasGeometry(const Radar::Track &track) {
    const Unit *unit = track.GetUnit();
    return (unit != nullptr) && (unit->nummesh() > 0);
}

// An object is worth a cloud of dots once it reads as more than a dot on the radar: about a degree
// across. Below that the ordinary blip says the same thing -- and says it with the blip's own
// colour, blink, fade, jitter and 2-pixel size.
const float kMinCloudAngleDegrees = 1.0f;

// Once an object is worth a cloud, it is worth enough dots to read as a shape. Sizing the cloud
// from its apparent area alone left anything but a body filling the radar with a handful of dots.
const int kMinCloudPoints = 96;
const float kCloudPointsAtFullRadar = 3000.0f;

int CloudPointCount(const float apparent_radius) {
    const int points = static_cast<int>(kCloudPointsAtFullRadar * apparent_radius * apparent_radius);
    return (points < kMinCloudPoints) ? kMinCloudPoints : points;
}

// Half the angle the object subtends, as seen from the ship.
float AngularRadius(const Radar::Track &track) {
    const float distance = track.GetPosition().Magnitude();
    if (distance < 0.0001f) {
        return 0.0f;
    }
    return asinf(std::min(1.0f, track.GetSize() / distance));
}

bool CloudWorthDrawing(const Radar::Track &track) {
    const float diameter_degrees = 2.0f * AngularRadius(track) * (180.0f / static_cast<float>(PI));
    return diameter_degrees >= kMinCloudAngleDegrees;
}

const int kMeshSampleBudget = 1024;

// Reading a mesh's vertices means mapping its vertex list, so each vertex list is sampled once and
// kept. The sample is in the mesh's own space, so it depends on the vertex list alone: the mesh's
// own offset is added where the points are used, which is what lets two meshes share one sample.
struct MeshSample {
    int vertices = 0;
    unsigned long long last_used = 0;
    std::vector<Vector> points;
};

const int kMeshSampleCacheLimit = 64;
std::map<const void *, MeshSample> mesh_samples;
unsigned long long mesh_sample_tick = 0;

// The sample for that vertex list, or nullptr when it has no vertices to sample. The sample stays
// valid until the next call to this function -- do not hold one across a second call.
const MeshSample *MeshSampleFor(GFXVertexList *vlist) {
    if (vlist == nullptr) {
        return nullptr;
    }
    const int vertices = vlist->GetNumVertices();
    if (vertices <= 0) {
        return nullptr;
    }

    std::map<const void *, MeshSample>::iterator found = mesh_samples.find(vlist);
    if (found != mesh_samples.end() && found->second.vertices == vertices) {
        found->second.last_used = ++mesh_sample_tick;
        return &found->second;
    }

    if (found == mesh_samples.end() && mesh_samples.size() >= kMeshSampleCacheLimit) {
        // Evict whatever was used longest ago. Walking a map keyed on pointers would drop the
        // lowest address instead, which can be the entry this frame needs again.
        std::map<const void *, MeshSample>::iterator oldest = mesh_samples.begin();
        for (std::map<const void *, MeshSample>::iterator scan = mesh_samples.begin();
                scan != mesh_samples.end(); ++scan) {
            if (scan->second.last_used < oldest->second.last_used) {
                oldest = scan;
            }
        }
        mesh_samples.erase(oldest);
    }

    MeshSample &sample = mesh_samples[vlist];
    sample.vertices = vertices;
    sample.last_used = ++mesh_sample_tick;
    sample.points.clear();

    const int stride = std::max(1, vertices / kMeshSampleBudget);
    const bool coloured = vlist->hasColor();
    auto *mapped = vlist->Map(true, false);
    if (mapped != nullptr) {
        sample.points.reserve(vertices / stride + 1);
        for (int i = 0; i < vertices; i += stride) {
            sample.points.push_back(coloured
                    ? Vector(mapped->colors[i].x, mapped->colors[i].y, mapped->colors[i].z)
                    : Vector(mapped->vertices[i].x, mapped->vertices[i].y, mapped->vertices[i].z));
        }
    }
    vlist->UnMap();

    return &sample;
}

float GetDangerRate(Radar::Sensor::ThreatLevel::Value threat) {
    using namespace Radar;

    switch (threat) {
        case Sensor::ThreatLevel::High:
            return 20.0; // Fast pulsation

        case Sensor::ThreatLevel::Medium:
            return 7.5; // Slow pulsation

        default:
            return 0.0; // No pulsation
    }
}

// The colour a track is drawn in, carrying the threat-assessment blink and the dying-ship fade
// that a blip has always had. A cloud is drawn in the same colour, so it never shows more than the
// blip beside it does.
GFXColor BlinkingColor(const Radar::Sensor &sensor, const Radar::Track &track, float radar_time) {
    GFXColor color = sensor.GetColor(track);
    if (sensor.UseThreatAssessment()) {
        const float danger_rate = GetDangerRate(sensor.IdentifyThreat(track));
        if (danger_rate > 0.0) {
            // Blinking track
            color.a *= cosf(danger_rate * radar_time);
        }
    }
    // Fade out dying ships
    if (track.IsExploding()) {
        color.a *= (1.0 - track.ExplodingProgress());
    }
    return color;
}

} // anonymous namespace

namespace Radar {

struct SphereDisplay::Impl {
    VertexBuilder<float, 3, 0, 3> points;
    VertexBuilder<float, 3, 0, 3> cloud;
    VertexBuilder<float, 3, 0, 3> lines;
    VertexBuilder<> thinlines;

    void clear() {
        points.clear();
        cloud.clear();
        lines.clear();
        thinlines.clear();
    }
};

SphereDisplay::SphereDisplay()
        : impl(new SphereDisplay::Impl), innerSphere(0.98), radarTime(0.0) {
}

SphereDisplay::~SphereDisplay() {
}

void SphereDisplay::Draw(const Sensor &sensor,
        VSSprite *frontSprite,
        VSSprite *rearSprite) {
    assert(frontSprite || rearSprite); // There should be at least one radar display

    radarTime += GetElapsedTime();

    START_PROFILE(sphere_display_draw);

    impl->clear();

    leftRadar.SetSprite(frontSprite);
    rightRadar.SetSprite(rearSprite);

    if (frontSprite) {
        frontSprite->Draw();
    }
    if (rearSprite) {
        rearSprite->Draw();
    }

    Sensor::TrackCollection tracks = sensor.FindTracksInRange();

    // FIXME: Consider using std::sort instead of the z-buffer
    GFXEnable(DEPTHTEST);
    GFXEnable(DEPTHWRITE);

    DrawBackground(sensor, leftRadar);
    DrawBackground(sensor, rightRadar);

    // Point clouds are an optional look. With the setting off, every track takes the blip path
    // below and this loop draws exactly what it drew before the clouds existed.
    const bool draw_clouds = configuration().graphics.hud.radar_point_clouds;

    START_CUMULATIVE_PROFILE(draw_mesh_clouds);
    START_CUMULATIVE_PROFILE(draw_bodies);
    START_CUMULATIVE_PROFILE(draw_tracks);
    for (Sensor::TrackCollection::const_iterator it = tracks.begin(); it != tracks.end(); ++it) {
        const bool cloud = draw_clouds && CloudWorthDrawing(*it);
        if (cloud && IsBody(it->GetType())) {
            // A body's disc can straddle the hemisphere boundary, so draw the half visible on
            // each radar rather than assigning the whole body to one of them. A body is its
            // cloud; it has no blip.
            START_CUMULATIVE_PROFILE_SEGMENT(draw_bodies);
            DrawBody(sensor, rightRadar, *it, true);
            DrawBody(sensor, leftRadar, *it, false);
            END_CUMULATIVE_PROFILE_SEGMENT(draw_bodies);
            continue;
        }
        START_CUMULATIVE_PROFILE_SEGMENT(draw_tracks);
        const bool draw_both = configuration().graphics.hud.draw_blips_on_both_radar;
        if (it->GetPosition().z < 0 || draw_both) {
            // Draw tracks behind the ship
            DrawTrack(sensor, rightRadar, *it, true);
        }
        if (it->GetPosition().z >= 0 || draw_both) {
            // Draw tracks in front of the ship
            DrawTrack(sensor, leftRadar, *it);
        }
        END_CUMULATIVE_PROFILE_SEGMENT(draw_tracks);
        if (cloud && HasGeometry(*it)) {
            // Everything else keeps the blip that carries its colour and its state -- blink,
            // fade, jitter -- and gains the shape of its own meshes around it.
            START_CUMULATIVE_PROFILE_SEGMENT(draw_mesh_clouds);
            DrawMeshCloud(sensor, rightRadar, *it, true);
            DrawMeshCloud(sensor, leftRadar, *it, false);
            END_CUMULATIVE_PROFILE_SEGMENT(draw_mesh_clouds);
        }
    }
    END_CUMULATIVE_PROFILE(draw_mesh_clouds);
    END_CUMULATIVE_PROFILE(draw_bodies);
    END_CUMULATIVE_PROFILE(draw_tracks);

    GFXPointSize(TRACK_SIZE);
    GFXDraw(GFXPOINT, impl->points);

    GFXPointSize(CLOUD_POINT_SIZE);
    GFXDraw(GFXPOINT, impl->cloud);

    GFXLineWidth(TRACK_SIZE);
    GFXDraw(GFXLINE, impl->lines);

    GFXLineWidth(1);
    GFXDraw(GFXLINE, impl->thinlines);

    GFXPointSize(1);
    GFXDisable(DEPTHTEST);
    GFXDisable(DEPTHWRITE);
    END_PROFILE(sphere_display_draw);
}

void SphereDisplay::DrawTrack(const Sensor &sensor,
        const ViewArea &radarView,
        const Track &track,
        bool negate_z) {
    if (!radarView.IsActive()) {
        return;
    }

    Vector position = track.GetPosition();
    if (negate_z) {
        position.z = -position.z;
    }
    if (position.z < 0) {
        if (configuration().graphics.hud.show_negative_blips_as_positive) {
            position.z = -position.z;
        } else {
            position.z = 0.125;
        }
    }

    ApplySensingError(sensor, track, position);

    // The magnitude is used to calculate the unit vector. With subtle scaling
    // of the magnitude we generate a unit vector whose length will vary from
    // innerSphere to 1.0, depending on the distance to the object. Combined
    // with the OpenGL z-buffering, this will ensure that close tracks are drawn
    // on top of distant tracks.
    float magnitude = position.Magnitude();
    float scaleFactor = 0.0; // [0; 1] where 0 = border, 1 = center
    const float maxRange = sensor.GetMaxRange();
    if (magnitude <= maxRange) {
        // [innerSphere; 1]
        scaleFactor = (1.0 - innerSphere) * (maxRange - magnitude) / maxRange;
        magnitude /= (1.0 - scaleFactor);
    }
    Vector scaledPosition = Vector(-position.x, position.y, position.z) / magnitude;

    Vector head = radarView.Scale(scaledPosition);

    const GFXColor headColor = BlinkingColor(sensor, track, radarTime);

    if (sensor.IsTracking(track)) {
        DrawTargetMarker(head, headColor, TRACK_SIZE);
    }

    impl->points.insert(GFXColorVertex(head, headColor));
}

void SphereDisplay::ApplySensingError(const Sensor &sensor,
        const Track &track,
        Vector &position) {
    // The radar's own inaccuracy: in a nebula everything smears, and a target running ECM smears
    // itself. A cloud is the ship's position as much as its blip is, so it gets the same treatment
    // -- otherwise it hands back the exact position the jitter exists to hide.
    // FIXME: Jitter only on boundary, not in center
    if (sensor.InsideNebula()) {
        Jitter(0.02, 0.04, position);
    } else {
        const bool isNebula = (track.GetType() == Track::Type::Nebula);
        const bool isEcmActive = track.HasActiveECM();
        if (isNebula || isEcmActive) {
            const float error = 0.02 * TRACK_SIZE;
            Jitter(error, error, position);
        }
    }
}

void SphereDisplay::DrawBody(const Sensor &sensor,
        const ViewArea &radarView,
        const Track &track,
        bool negate_z) {
    if (!radarView.IsActive()) {
        return;
    }

    Vector position = track.GetPosition();
    ApplySensingError(sensor, track, position);

    const float distance = position.Magnitude();
    const float body_radius = track.GetSize();
    if (distance < 0.0001f || body_radius <= 0.0f) {
        return;
    }
    const Vector center = position / distance;

    // A body is a cloud of points on its surface. Every point is a real direction from the ship,
    // so it always lands inside the radar circle, and the front/back split falls out per point:
    // a body straddling the hemisphere boundary puts the points of the half facing each radar on
    // that radar, with no projection tricks and no folding. The count follows the apparent area,
    // so a close body is finely sampled; Draw() has already decided the body is worth a cloud.
    const float angular_radius = asinf(std::min(1.0f, body_radius / distance));
    const int point_count = CloudPointCount(sinf(angular_radius));
    const GFXColor color = BlinkingColor(sensor, track, radarTime);

    // Each point keeps its own depth, the way a blip does, so the cloud is sorted against the
    // tracks around it by distance instead of landing at one arbitrary depth.
    const float golden_angle = 2.39996323f; // pi * (3 - sqrt(5))
    for (int i = 0; i < point_count; ++i) {
        const float y = 1.0f - 2.0f * (static_cast<float>(i) + 0.5f) / point_count;
        const float ring = sqrtf(std::max(0.0f, 1.0f - y * y));
        const float angle = golden_angle * static_cast<float>(i);
        const Vector normal(cosf(angle) * ring, y, sinf(angle) * ring);
        const Vector surface = center * distance + normal * body_radius;
        const float surface_distance = surface.Magnitude();
        if (surface_distance < 0.0001f) {
            continue;
        }
        const Vector direction = surface / surface_distance;
        const float z = negate_z ? -direction.z : direction.z;
        if (z < 0.0f) {
            continue; // the other radar draws this half
        }
        Vector point = radarView.Scale(Vector(-direction.x, direction.y, z));
        impl->cloud.insert(GFXColorVertex(point, color));
    }

    // The tracking cross belongs to the radar whose hemisphere holds the body's centre.
    const float center_z = negate_z ? -center.z : center.z;
    if (center_z >= 0.0f && sensor.IsTracking(track)) {
        DrawTargetMarker(radarView.Scale(Vector(-center.x, center.y, center_z)), color, TRACK_SIZE);
    }
}

void SphereDisplay::DrawMeshCloud(const Sensor &sensor,
        const ViewArea &radarView,
        const Track &track,
        bool negate_z) {
    if (!radarView.IsActive()) {
        return;
    }

    const Unit *unit = track.GetUnit();
    Unit *player = sensor.GetPlayer();
    if (unit == nullptr || player == nullptr) {
        return;
    }

    Vector position = track.GetPosition();
    ApplySensingError(sensor, track, position);

    const float distance = position.Magnitude();
    const float radius = track.GetSize();
    if (distance < 0.0001f || radius <= 0.0f) {
        return;
    }

    // The same apparent-area rule a body gets; Draw() has already decided this object is worth a
    // cloud, so the dots are only ever spent on something that reads as a shape.
    const float angular_radius = asinf(std::min(1.0f, radius / distance));
    const int point_count = CloudPointCount(sinf(angular_radius));
    const GFXColor color = BlinkingColor(sensor, track, radarTime);

    // The sample is in the mesh's own space. Rotate each point into the ship's frame using the
    // unit's current orientation -- not the draw-time cumulative matrix, which is only composed for
    // units that are being drawn -- then add the track's own position.
    Matrix unit_mat;
    unit->curr_physical_state.to_matrix(unit_mat);

    const unsigned int meshes = unit->nummesh(); // the last meshdata entry is the shield
    const int per_mesh = std::max(1, point_count / static_cast<int>(std::max(1u, meshes)));
    int drawn = 0;
    START_CUMULATIVE_PROFILE(mesh_points_sampling);
    for (unsigned int m = 0; m < meshes && drawn < point_count; ++m) {
        START_CUMULATIVE_PROFILE_SEGMENT(mesh_points_sampling);
        const Mesh *mesh = unit->meshdata[m];
        if (mesh == nullptr) {
            continue;
        }
        const MeshSample *sample = MeshSampleFor(mesh->getVertexList());
        if (sample == nullptr || sample->points.empty()) {
            continue;
        }
        const Vector mesh_offset = mesh->Position();
        const int step = std::max(1, static_cast<int>(sample->points.size()) / per_mesh);
        for (size_t p = 0; p < sample->points.size() && drawn < point_count; p += step) {
            const Vector local = sample->points[p] + mesh_offset;
            const QVector offset = Transform(unit_mat, QVector(local.i, local.j, local.k)) - unit_mat.p;
            const Vector relative = position + player->ToLocalCoordinates(offset.Cast());
            const float length = relative.Magnitude();
            if (length < 0.0001f) {
                continue;
            }
            const Vector direction = relative / length;
            const float z = negate_z ? -direction.z : direction.z;
            if (z < 0.0f) {
                continue; // the other radar draws this half
            }
            Vector point = radarView.Scale(Vector(-direction.x, direction.y, z));
            impl->cloud.insert(GFXColorVertex(point, color));
            ++drawn;
        }
        END_CUMULATIVE_PROFILE_SEGMENT(mesh_points_sampling);
    }
    END_CUMULATIVE_PROFILE(mesh_points_sampling);
#ifdef LOG_TIME_TAKEN_DETAILS
    if (mesh_points_sampling_cumulative_duration >= kThresholdDuration) {
        VS_LOG(trace, (boost::format("%1%: %2% points drawn") % __FUNCTION__ % drawn));
    }
#endif
}

void SphereDisplay::DrawTargetMarker(const Vector &position, const GFXColor &color, float trackSize) {
    // Crosshair
    const float crossSize = 8.0;
    const float xcross = crossSize / configuration().graphics.resolution_x;
    const float ycross = crossSize / configuration().graphics.resolution_y;

    // The crosshair wiggles as it moves around. The wiggling is less noticable
    // when the crosshair is drawn with the smooth option.
    impl->lines.insert(position.x + xcross, position.y, 0.0f, color);
    impl->lines.insert(position.x - xcross, position.y, 0.0f, color);
    impl->lines.insert(position.x, position.y - ycross, 0.0f, color);
    impl->lines.insert(position.x, position.y + ycross, 0.0f, color);
}

void SphereDisplay::DrawBackground(const Sensor &sensor, const ViewArea &radarView) {
    // Split crosshair

    if (!radarView.IsActive()) {
        return;
    }

    GFXColor groundColor = radarView.GetColor();

    float velocity = sensor.GetPlayer()->GetWarpVelocity().Magnitude();
    float logvelocity = 3.0; // std::log10(1000.0);
    if (velocity > 1000.0) {
        // Max logvelocity is log10(speed_of_light) = 10.46
        logvelocity = std::log10(velocity);
    }
    const float size = 3.0 * logvelocity; // [9; 31]
    const float xground = size / configuration().graphics.resolution_x;
    const float yground = size / configuration().graphics.resolution_y;
    Vector center = radarView.Scale(Vector(0.0, 0.0, 0.0));

    impl->thinlines.insert(center.x - 2.0 * xground, center.y, center.z, groundColor);
    impl->thinlines.insert(center.x - xground, center.y, center.z, groundColor);
    impl->thinlines.insert(center.x + 2.0 * xground, center.y, center.z, groundColor);
    impl->thinlines.insert(center.x + xground, center.y, center.z, groundColor);
    impl->thinlines.insert(center.x, center.y - 2.0 * yground, center.z, groundColor);
    impl->thinlines.insert(center.x, center.y - yground, center.z, groundColor);
    impl->thinlines.insert(center.x, center.y + 2.0 * yground, center.z, groundColor);
    impl->thinlines.insert(center.x, center.y + yground, center.z, groundColor);
}

} // namespace Radar
