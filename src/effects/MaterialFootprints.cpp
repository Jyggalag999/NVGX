#include "MaterialFootprints.h"

namespace {
// Terrain collision materials as stored by TESLandTexture. The two routines are read-only.
constexpr UInt8 Dirt = 0x02;
constexpr UInt8 Grass = 0x04;	// the scrub and dirt-with-grass textures that cover most of the Mojave
constexpr UInt8 Sand = 0x12;
constexpr float ContactTolerance = 18.0f;
constexpr float Stride = 44.0f;

TESObjectCELL* LoadedCell(const NiPoint3& point) {
    if (!Tes || !Tes->gridCellArray) return nullptr;
    const int x = (int)floorf(point.x / 4096.0f);
    const int y = (int)floorf(point.y / 4096.0f);
    return (TESObjectCELL*)ThisCall(0x00451900, Tes, x, y);
}

bool TerrainContact(NiPoint3& point, bool& sand) {
    TESObjectCELL* cell = LoadedCell(point);
    if (!cell || cell->IsInterior() || !cell->land) return false;
    float height = 0.0f;
    if (!ThisCall(0x0053F180, cell->land, &point, &height) ||
        !std::isfinite(height) || fabsf(height - point.z) > ContactTolerance)
        return false;
    const auto* texture = (const UInt8*)ThisCall(0x0053A5E0, cell->land, &point);
    if (!texture) return false;
    const UInt8 material = texture[0x1C]; // TESLandTexture::materialType
    if (material != Dirt && material != Sand && material != Grass) return false;
    point.z = height;
    sand = material == Sand;
    return true;
}
}

void MaterialFootprintsEffect::RegisterConstants() {
    TheShaderManager->RegisterConstant("TESR_MaterialPrintParams", &params);
    TheShaderManager->RegisterConstant("TESR_MaterialPrintStamps", shaderStamps);
    TheShaderManager->RegisterConstant("TESR_MaterialPrintMarks", shaderMarks);
}

void MaterialFootprintsEffect::UpdateSettings() {
    lifetime = std::clamp(TheSettingManager->GetSettingF("Shaders.MaterialFootprints.Main", "Lifetime"), 2.0f, 90.0f);
    strength = std::clamp(TheSettingManager->GetSettingF("Shaders.MaterialFootprints.Main", "Strength"), 0.0f, 1.0f);
    nearbyActors = TheSettingManager->GetSettingI("Shaders.MaterialFootprints.Main", "NearbyActors") != 0;
}

void MaterialFootprintsEffect::Clear() {
    for (auto& track : tracks) track = {};
    for (auto& stamp : stamps) stamp = {};
    params.x = 0.0f;
    lastWalk = -1.0;
    nextStamp = 0;
}

bool MaterialFootprintsEffect::SwitchEffect() {
    Clear();
    return EffectRecord::SwitchEffect();
}

void MaterialFootprintsEffect::TrackActor(Actor* actor, Track& track, double now) {
    if (!actor || actor->inWater || actor->isSwimming) { track = {}; return; }
    const NiPoint3 point = actor->pos;
    if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z)) { track = {}; return; }
    const float dx = point.x - track.position.x, dy = point.y - track.position.y;
    const float distanceSq = dx * dx + dy * dy;
    if (track.id != actor->refID || distanceSq > 180.0f * 180.0f) {
        track = { actor->refID, point, false };
        return;
    }
    if (distanceSq < Stride * Stride) return;
    const float heading = atan2f(dx, dy);
    const float side = track.left ? 7.0f : -7.0f;
    NiPoint3 foot = point;
    foot.x += cosf(heading) * side;
    foot.y -= sinf(heading) * side;
    bool sand = false;
    if (!TerrainContact(foot, sand)) {	// no soft ground here: look again a little further on, not a whole stride
        if (distanceSq > Stride * Stride * 2.25f) track.position = point;
        return;
    }
    track.position = point;
    track.left = !track.left;
    stamps[nextStamp] = { foot, heading, sand, now };
    nextStamp = (nextStamp + 1) % StampLimit;
}

void MaterialFootprintsEffect::UpdateConstants() {
    const auto& state = TheShaderManager->GameState;
    TESWorldSpace* current = Player ? Player->GetWorldSpace() : nullptr;
    const double now = TheFrameRateManager->Time;
    if (!current || !state.isExterior || state.isUnderwater || TheSettingManager->Original()) {
        if (world) Clear();
        world = nullptr;
        return;
    }
    if (world != current || now < lastWalk || (tracks[0].id && (
        fabsf(Player->pos.x - tracks[0].position.x) > 400.0f || fabsf(Player->pos.y - tracks[0].position.y) > 400.0f))) {
        Clear();
        world = current;
    }
    if (now - lastWalk >= 0.05) {
        lastWalk = now;
        TrackActor(Player, tracks[0], now);
        int count = 1;
        if (nearbyActors && Player->parentCell) {
            int visited = 0;
            for (auto* entry = &Player->parentCell->objectList.First; entry && visited++ < 96 && count < ActorLimit; entry = entry->next) {
                auto* ref = entry->item;
                if (!ref || ref == Player || !ref->baseForm || ref->baseForm->formType != TESForm::FormType::kFormType_NPC || !ref->GetNode()) continue;
                if (fabsf(ref->pos.x - Player->pos.x) > 600.0f || fabsf(ref->pos.y - Player->pos.y) > 600.0f) continue;
                TrackActor(static_cast<Actor*>(ref), tracks[count++], now);
            }
        }
        for (int i = count; i < ActorLimit; ++i) tracks[i] = {};
    }
    int visible = 0;
    for (const auto& stamp : stamps) {
        const double age = now - stamp.time;
        if (stamp.time < 0.0 || age < 0.0 || age >= lifetime) continue;
        const float fade = 1.0f - (float)age / lifetime;
        shaderStamps[visible] = D3DXVECTOR4(stamp.position.x, stamp.position.y, stamp.position.z, fade);
        shaderMarks[visible++] = D3DXVECTOR4(sinf(stamp.heading), cosf(stamp.heading), stamp.sand ? 0.8f : 1.0f, 0.0f);
    }
    params = D3DXVECTOR4((float)visible, strength, 0.0f, 0.0f);
}

bool MaterialFootprintsEffect::ShouldRender() {
    return params.x > 0.0f && params.y > 0.0f &&
        TheShaderManager->GameState.isExterior && !TheShaderManager->GameState.isUnderwater;
}
