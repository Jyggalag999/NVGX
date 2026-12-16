#pragma once

class MaterialFootprintsEffect : public EffectRecord {
public:
    MaterialFootprintsEffect() : EffectRecord("MaterialFootprints") {}
    void RegisterConstants() override;
    void UpdateSettings() override;
    void UpdateConstants() override;
    bool ShouldRender() override;
    bool SwitchEffect();

private:
    static constexpr int StampLimit = 32;
    static constexpr int ActorLimit = 4;
    struct Track {
        UInt32 id = 0;
        NiPoint3 position = {};
        bool left = false;
    };
    struct Stamp {
        NiPoint3 position = {};
        float heading = 0.0f;
        bool sand = false;
        double time = -1.0;
    };
    Track tracks[ActorLimit] = {};
    Stamp stamps[StampLimit] = {};
    D3DXVECTOR4 shaderStamps[StampLimit] = {};
    D3DXVECTOR4 shaderMarks[StampLimit] = {};
    D3DXVECTOR4 params = {};
    TESWorldSpace* world = nullptr;
    float lifetime = 22.0f;
    float strength = 0.5f;
    bool nearbyActors = false;
    double lastWalk = -1.0;
    int nextStamp = 0;

    void Clear();
    void TrackActor(Actor* actor, Track& track, double now);
};
