// Made by trace.py: outlines, palettes and bright stars traced from the reference photos. Do not edit by hand.
// All positions are in units of the picture's height (x runs 0..aspect), colours are linear.

#define PHOTO_ROWS 21.0f
#define PILLAR_ASPECT 0.9585
#define PILLAR_VERTS 97
#define PillarOutline(i) (tex2Dlod(PhotoData, float4(((i) + 0.5f) / 256.0f, (0 + 0.5f) / PHOTO_ROWS, 0.0f, 0.0f)).xy)
#define PILLAR_LEDGES 20
#define PillarLedge(i) (tex2Dlod(PhotoData, float4(((i) + 0.5f) / 256.0f, (1 + 0.5f) / PHOTO_ROWS, 0.0f, 0.0f)))
#define PILLARBODY_N 32
#define PillarBodyAt(i) (tex2Dlod(PhotoData, float4(((i) + 0.5f) / 256.0f, (2 + 0.5f) / PHOTO_ROWS, 0.0f, 0.0f)).xy)
#define PillarBodyRgb(i) (tex2Dlod(PhotoData, float4(((i) + 0.5f) / 256.0f, (3 + 0.5f) / PHOTO_ROWS, 0.0f, 0.0f)).xyz)
#define PILLARSKYP_N 35
#define PillarSkyPAt(i) (tex2Dlod(PhotoData, float4(((i) + 0.5f) / 256.0f, (4 + 0.5f) / PHOTO_ROWS, 0.0f, 0.0f)).xy)
#define PillarSkyPRgb(i) (tex2Dlod(PhotoData, float4(((i) + 0.5f) / 256.0f, (5 + 0.5f) / PHOTO_ROWS, 0.0f, 0.0f)).xyz)
#define PILLAR_STARS 16
#define PillarStar(i) (tex2Dlod(PhotoData, float4(((i) + 0.5f) / 256.0f, (6 + 0.5f) / PHOTO_ROWS, 0.0f, 0.0f)).xyz)
#define CLIFF_ASPECT 1.7279
#define CLIFF_VERTS 46
#define CliffOutline(i) (tex2Dlod(PhotoData, float4(((i) + 0.5f) / 256.0f, (7 + 0.5f) / PHOTO_ROWS, 0.0f, 0.0f)).xy)
#define CLIFF_GX 13
#define CLIFF_GY 9
#define CliffGasX(i) (tex2Dlod(PhotoData, float4(((i) + 0.5f) / 256.0f, (8 + 0.5f) / PHOTO_ROWS, 0.0f, 0.0f)).x)
#define CliffGasY(i) (tex2Dlod(PhotoData, float4(((i) + 0.5f) / 256.0f, (9 + 0.5f) / PHOTO_ROWS, 0.0f, 0.0f)).x)
#define CliffGasRgb(i) (tex2Dlod(PhotoData, float4(((i) + 0.5f) / 256.0f, (10 + 0.5f) / PHOTO_ROWS, 0.0f, 0.0f)).xyz)
#define CLIFF_SKY_N 28
#define CliffSkyAt(i) (tex2Dlod(PhotoData, float4(((i) + 0.5f) / 256.0f, (11 + 0.5f) / PHOTO_ROWS, 0.0f, 0.0f)).xy)
#define CliffSkyRgb(i) (tex2Dlod(PhotoData, float4(((i) + 0.5f) / 256.0f, (12 + 0.5f) / PHOTO_ROWS, 0.0f, 0.0f)).xyz)
#define CLIFF_STARS 22
#define CliffStar(i) (tex2Dlod(PhotoData, float4(((i) + 0.5f) / 256.0f, (13 + 0.5f) / PHOTO_ROWS, 0.0f, 0.0f)).xyz)
#define LAGOON_ASPECT 1.4625
#define LAGOON_GX 15
#define LAGOON_GY 12
#define LagoonX(i) (tex2Dlod(PhotoData, float4(((i) + 0.5f) / 256.0f, (14 + 0.5f) / PHOTO_ROWS, 0.0f, 0.0f)).x)
#define LagoonY(i) (tex2Dlod(PhotoData, float4(((i) + 0.5f) / 256.0f, (15 + 0.5f) / PHOTO_ROWS, 0.0f, 0.0f)).x)
#define LagoonRgb(i) (tex2Dlod(PhotoData, float4(((i) + 0.5f) / 256.0f, (16 + 0.5f) / PHOTO_ROWS, 0.0f, 0.0f)).xyz)
#define LAGOON_SEGS 63
#define LagoonSeg(i) (tex2Dlod(PhotoData, float4(((i) + 0.5f) / 256.0f, (17 + 0.5f) / PHOTO_ROWS, 0.0f, 0.0f)))
#define LagoonSegInfo(i) (tex2Dlod(PhotoData, float4(((i) + 0.5f) / 256.0f, (18 + 0.5f) / PHOTO_ROWS, 0.0f, 0.0f)).xyz)
#define LAGOON_KNOTS 10
#define LagoonKnot(i) (tex2Dlod(PhotoData, float4(((i) + 0.5f) / 256.0f, (19 + 0.5f) / PHOTO_ROWS, 0.0f, 0.0f)))
#define LAGOON_STARS 30
#define LagoonStar(i) (tex2Dlod(PhotoData, float4(((i) + 0.5f) / 256.0f, (20 + 0.5f) / PHOTO_ROWS, 0.0f, 0.0f)).xyz)
