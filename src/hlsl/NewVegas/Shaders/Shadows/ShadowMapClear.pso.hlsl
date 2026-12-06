float4 ClearColor : register(c0);	// set directly by ShadowManager::ClearShadowCascade

float4 main() : COLOR0 {
    return ClearColor;
}
