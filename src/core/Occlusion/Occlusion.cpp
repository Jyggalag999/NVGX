// Occlusion Culling, built into NVGX.
// Ported from "Occlusion Culling" 1.2.3 by Conor / mrfury97 (https://github.com/mrfury97/FNV-Occlusion-Culling, GPL-3.0);
// the logic is unchanged. Replaced for the port: the NVSE entry points (Install/Reload below, called from our deferred init),
// the INI reader (settings come from [_Main.Main.Occlusion] through Occlusion.h's Config), the log (our Logger, "[Occlusion]"
// prefix), and the developer-build switch (a setting, Config::devTools). Added: the double-install guard and the per-site
// log lines of what each patched address held before (vanilla or another plugin).
//
// What the graphics card has shown to be fully covered by what is already drawn is not drawn in the main view: its
// OnVisible is skipped, exactly as the engine skips something outside the view. The plugin finds what the main view
// draws, asks the card whether each candidate's box is covered (occlusion queries) and hides only what recent answers
// prove covered (rules below). Candidates:
//   - objects (BSFadeNode roots, tight boxes from their own vertices), imposters, NPCs and creatures, doors,
//     activators and terminals, SpeedTree trees (BSTreeNode);
//   - land squares, distant terrain LOD chunks and grass groups (BSMultiBoundNode, see "Land" below);
//   - lamps: a lamp whose whole reach is covered is switched off for the main view.
// A throttle uses the same knowledge: NPCs the main view does not draw update their bones only every few frames.
// Particles are never touched: objects holding a particle system are never hidden and their particles always step. A hotkey (iToggleKey) switches it all on and off while
// playing; developer builds keep measuring either way and compare the frame time of the two states.
//
// How (FalloutNV.exe 1.4.0.525, checked against the decompile and in IDA):
//   - TESMain::DrawScene 0x873200 gathers the main view with BSShaderUtil::AccumulateScene (call at 0x87415B: main
//     camera, world scene, the main culling process) and then draws its opaque part with
//     BSShaderUtil::RenderScenePreResolveDepth (call at 0x874180). Shadows, water reflections, the Pip-Boy, splatter,
//     VATS and menus use other cameras or other calls, so they are never looked at.
//   - Every placed object's root is a BSFadeNode whose pLinkedObj (+0xCC) is its reference. Its OnVisible (vtable slot
//     53, 0x10A9064 in BSFadeNode's vtable, only BSFadeNode itself uses it) runs only when the culler found it inside the
//     view. While the main AccumulateScene runs with the main culler, each top-level fade node is classified there:
//     NPCs and doors/activators get their own boxes (rebuilt every frame); lights, projectiles and effects, terminal
//     screens and disabled references are never candidates; distant LOD objects only with bDistantLOD; nor is anything
//     small (fMinRadius) or close to the camera (fNearDistance).
//   - Right after the opaque pass the depth buffer holds the finished scene (the engine runs its own VATS query at the
//     same spot). Each candidate's box (union of its shapes' bounds) is drawn there with colour and depth writes off
//     inside a D3D occlusion query, in the renderer's own view and projection (NiDX9Renderer +0x980/+0x9C0) and
//     camera-relative like the engine (NiRenderer::kPosAdjust). Answers are read a frame or more later without waiting.
//   - Hidden: the last two answers drew 0 pixels, the newest is at most iMaxAnswerAge frames old, and the camera has
//     not turned or moved more than the guard allows since (as NVR's HiddenObjectCulling does). A hidden object is still
//     tested every frame, so it comes back the frame after its box shows a pixel. Shadows, reflections and everything
//     outside the main view always draw it.
//   - The boxes are projected on the CPU (pre-transformed XYZRHW vertices), so no transform or vertex-pipeline state is
//     touched. Only colour writes, depth write/test, culling, scissor/stencil (when on), the shaders, the vertex format and
//     stream 0 are changed, each read first and set back to exactly that value. No state blocks: re-sending states (a
//     D3DSBT_ALL snapshot, or toggling alpha testing) disturbed NVIDIA's alpha-to-coverage driver hack that the game uses
//     with bTransparencyMultisampling and MSAA, and left a dithered speckle on most surfaces until the game restarted.
//     Alpha testing is never touched. When it is on at that point, the boxes are drawn fully opaque (vertex alpha 255,
//     stage 0 alpha from the vertex colour, stage 1 off, all put back after) so they pass it; only a comparison that would
//     cut opaque pixels (LESS, NEVER, ...) still skips the frame.
// Hooks chain to whatever was there (NVR's F10 CPU profiler patches the same two calls when switched on, and chains).
//
// Tighter boxes ([Boxes] bOrientedBoxes): each shape's own vertices (NiGeometryData m_pkVertex, model space) give its
// exact extent, measured once per mesh and cached. The object's box is then built twice, in the object's own rotated
// frame (an oriented box: a wall placed at 30 degrees gets a box along the wall) and along the world axes, and the
// smaller of these and the old box is used. Every box holds the whole object, so answers stay valid when it changes.
// Shapes whose vertices the game has freed after upload, skinned shapes and particles keep their bound spheres;
// objects with animation controllers keep the old box. iCompareKey switches actors or oriented boxes off, one at a time,
// for comparisons (0.5.0 also had grouped tests, one query for several covered objects: removed in 0.7.0, no gain).
//
// Actors ([Actors] bActorCulling): NPCs and creatures (not the player, not severed limbs) are tested too. Skipping an
// actor's BSFadeNode::OnVisible is exactly what the engine does when the actor is outside the view: fade, animation, AI
// and BSFadeNode::IsVisible do not depend on it (checked in the decompile). An actor moves, so its box is rebuilt every
// frame from the root's world bound (the sphere the engine itself culls with) plus a margin (10% + fActorMargin), and it
// is hidden only while its current bound still lies inside the box its newest 0-pixel answer was for. The margin
// shows pixels before the actor itself steps out from behind a wall.
//
// Doors, activators, talking activators and terminals ([Activators] bActivatorCulling): they can open, swing or
// animate, so they take the actors' path: box = the root's world bound (updated by the engine every frame, animation
// included) plus 5% + fActivatorMargin, rebuilt every frame, hidden only while the current bound is still inside the
// box of the newest 0-pixel answer. Ones with no shapes (trigger boxes and the like) are never tested.
//
// SpeedTree trees and shrubs ([Trees] bTreeCulling): their root is a BSTreeNode, which has its own OnVisible (vtable slot
// 53 at 0x10669B8 -> BSTreeNode::OnVisible 0x66BF50: only NiNode::OnVisible when trees are on), so they never reach the
// BSFadeNode hook. Branches, leaves and the billboard are its children, so skipping it skips the whole tree, exactly as
// when it is outside the view. Leaf cards are stored as their centre points and spread out in the vertex shader
// (BSTreeModel::CreateLeafGeometry), so a tree's bound does not hold its outer leaves: its box is the bound's cube plus
// 20% of the radius plus fTreeMargin. FalloutNV.esm places about 18,400 of them (WastelandShrub01, EuonymusBush01,
// WhiteOak01); Joshua trees and most dead trees are ordinary statics.
//
// Boxes reaching behind the camera or far past a screen edge are cut on the CPU (OcclusionMath::ProjectCornersClipped:
// each face clipped at w = 1 and kClipGuard screens to the sides, depth clamped to the nearest value, which can only
// make a box easier to see) and tested like the others.
//
// Land ([Land], [Grass]): TESObjectCELL::Load3D gives each cell four land squares (BSMultiBoundNode with an AABB of the
// land's own height range); terrain LOD chunks below the scene's LandLOD node and grass groups (one TallGrassTriStrips
// under the Grass node) are BSMultiBoundNodes too. Each one inside the view (the game's own WithinFrustum test on the
// main culler's planes) is tested with that box and hidden on the same rules. lStewieAl's Tweaks replaces
// BSMultiBoundNode::OnVisible with its own copy; the hook chains through whatever holds the slot.
//
// (0.8.1 drew all of a frame's boxes from one vertex buffer; it saved about 5% of the drawing time, 30 us at 1000
// tests, for a buffer that had to be released before every device reset, so 0.8.2 went back to one draw per box.)
//
// Growing boxes while moving ([Queries] fRevealDepth): an answer is one frame old when it is used, so when the camera
// moves, an object behind an occluder's edge can come into view a frame before its own test says so (pop-in when
// stepping out from a wall). Rotation moves occluder and object together; a sideways move slides near edges across the
// screen faster than what lies behind them. So every frame the boxes of things whose last answer was 0 pixels grow on
// screen by how far the camera's move this frame slides an edge fRevealDepth units away (OcclusionMath::RevealPixels),
// and they show pixels a frame early instead. Standing still nothing grows; a lower fRevealDepth grows more. Moving the
// corners outward can leave slivers of the original outline uncovered (math_test shows it), so a grown box is drawn
// together with its original inside the same query.
// Moves under kRevealMinMove units a frame (idle sway, creeping) grow nothing. When a grown box shows pixels, the object
// is drawn but tested again the very next frame, and one 0-pixel answer puts back the covered state it had before (a
// grown box's pixels need not be the object's own), so an early reveal costs about two frames of drawing, not six.
//
// Padding against camera jitter ([Queries] fScreenPadPixels): NVR's TAA and DLSS shift the projection by up to half a
// pixel every frame (a Halton sequence), and an answer drawn with one frame's shift is used in the next. Something
// showing only a pixel or two (a distant LOD chunk peeking over a ridge, an object at an occluder's edge) can test 0
// pixels with one shift and be on screen with the next: hidden, its box shows pixels, drawn, hidden again, and the
// skyline blinks (1.2.2 caught terrain and object LOD this way). So every tested box is grown in the world by
// fScreenPadPixels pixels' worth at its farthest corner (OcclusionMath::PadCorners): about 40 units for a LOD chunk
// 25,000 units away, under a unit for things nearby.
//
// Hidden lamps ([Lamps]): every frame ShadowSceneNode::PreOnVisible runs ShadowSceneLight::TestFrustumCull (call at
// 0xB5E915, also patched by NVR's KeepLampsInView, which we chain) on each lamp; usFrustumCull (+0x110) = 255 switches
// the lamp off for that frame, and the game marks the shaders of every shape the lamp lights (kGeometries +0xE0,
// bLightListChanged) to rebuild their lamp passes when that changes. Each lamp's reach (a box around its radius,
// NiLight m_kSpec.r) is tested with the same occlusion queries: when no visible pixel lies inside it, nothing the lamp
// could light is on screen. Measured always; with bLampCulling=1 such a lamp is also switched off for the main view
// (after kLampOffAnswers 0-pixel answers and at least kLampHoldFrames after it last came back on, the camera guard as for objects, never within fNearDistance of the camera), with the
// value the game and NVR left restored before each next test and the lit shapes marked to rebuild when ours changes.

#include <windows.h>
#include <d3d9.h>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <unordered_map>
#include <vector>

#include "Occlusion.h"
#include "OcclusionMath.h"
#include "Scheduler.h"
#include "Governor.h"

void (*GpuItemBegin)(void* device, const char* name) = nullptr;
void (*GpuItemEnd)(void* device) = nullptr;
void (*ProfCount)(const char* name, unsigned count) = nullptr;
void (*ProfCpu)(const char* name, long long startTick) = nullptr;

namespace Occ {

// Developer tools (log blocks of numbers and their timers, debug boxes, the compare key) are a setting here (Config::devTools).
static bool kDevTools = false;
constexpr const char* kVersion = "1.2.3";

// ---------------------------------------------------------------------------------------------------------------
// Logging and settings

static void Log(const char* fmt, ...) {
	char buf[1024];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	buf[sizeof(buf) - 1] = 0;
	OcclusionBridge::LogLine(buf);
}

static Config gSet;

// ---------------------------------------------------------------------------------------------------------------
// Game data

namespace Game {
	constexpr uintptr_t RendererPtr = 0x011C73B4;   // NiDX9Renderer*
	constexpr uintptr_t R_Device = 0x288;           // IDirect3DDevice9*
	constexpr uintptr_t R_DeviceLost = 0x6FC;       // bool m_bDeviceLost
	constexpr uintptr_t R_D3DView = 0x980;          // D3DMATRIX m_kD3DView (camera-relative: see PosAdjust)
	constexpr uintptr_t R_D3DProj = 0x9C0;          // D3DMATRIX m_kD3DProj
	constexpr uintptr_t R_InvView = 0xA40;          // D3DMATRIX m_kInvView (row 4: camera position minus kPosAdjust)
	constexpr uintptr_t PosAdjust = 0x011F474C;     // NiPoint3 NiRenderer::kPosAdjust (subtracted from world positions)
	constexpr uintptr_t PlayerPtr = 0x011DEA3C;     // PlayerCharacter*

	// TESForm / TESObjectREFR
	constexpr uintptr_t Form_Type = 0x04;           // uint8
	constexpr uintptr_t Form_ID = 0x0C;
	constexpr uintptr_t Ref_Base = 0x20;            // TESBoundObject* (kData.pObjectReference)
	constexpr uintptr_t Ref_Position = 0x30;
	constexpr uintptr_t Ref_ParentCell = 0x40;
	constexpr uintptr_t Cell_FullName = 0x1C;       // TESFullName's String: const char*

	// NiAVObject / NiNode / BSFadeNode
	constexpr uintptr_t Ni_WorldBound = 0x20;       // NiBound* (centre xyz, radius)
	constexpr uintptr_t Ni_Flags = 0x30;            // bit 0 APP_CULLED
	constexpr uintptr_t Ni_WorldRotate = 0x68;
	constexpr uintptr_t Ni_WorldTranslate = 0x8C;
	constexpr uintptr_t Ni_WorldScale = 0x98;
	constexpr uintptr_t Node_ChildBase = 0xA0;
	constexpr uintptr_t Node_ChildSize = 0xA6;
	constexpr uintptr_t Fade_MultType = 0xC4;       // ENUM_LOD_MULT
	constexpr uintptr_t Fade_LinkedRef = 0xCC;      // TESObjectREFR* pLinkedObj
	constexpr uintptr_t RTTI_NiNode = 0x011F4428;
	constexpr uintptr_t RTTI_NiGeometry = 0x011F4ACC;
	constexpr uintptr_t RTTI_NiParticles = 0x011F5F64;      // NiParticles::ms_RTTI (NiParticleSystem and the BS particle shapes derive from it)
	constexpr uintptr_t RTTI_NiTriBasedGeom = 0x011F5B70;   // NiTriShape, NiTriStrips and the BS shapes derived from them
	constexpr uintptr_t Obj_Controllers = 0x0C;     // NiObjectNET::m_spControllers
	constexpr uintptr_t Geo_ModelData = 0xB8;       // NiGeometry::m_spModelData (NiGeometryData*)
	constexpr uintptr_t Geo_SkinInstance = 0xBC;    // NiGeometry::m_spSkinInstance
	constexpr uintptr_t Data_Vertices = 0x08;       // NiGeometryData::m_usVertices
	constexpr uintptr_t Data_Bound = 0x10;          // NiGeometryData::m_kBound (model space: centre, radius)
	constexpr uintptr_t Data_Vertex = 0x20;         // NiGeometryData::m_pkVertex (model space; freed after upload for some)
	constexpr int VSlot_GetRTTI = 2;

	enum FormType : uint8_t {
		kACTI = 21, kTACT = 22, kTERM = 23, kDOOR = 28, kLIGH = 30, kPWAT = 35, kCharacter = 59, kCreature = 60,
		kMissile = 61, kGrenade = 62, kBeam = 63, kFlame = 64, kContBeam = 105,
	};
	enum LodMult : uint32_t { kLodActors = 3, kLodDistant = 6, kLodBodyPart = 7, kLodMenu = 8, kLodInvisible = 9, kLodImposter = 10 };

	constexpr uintptr_t Call_MainAccumulate = 0x0087415B;   // TESMain::DrawScene -> BSShaderUtil::AccumulateScene 0xB6BEE0
	constexpr uintptr_t Call_MainOpaque = 0x00874180;       // TESMain::DrawScene -> RenderScenePreResolveDepth 0xB6BA20
	constexpr uintptr_t Vtbl_FadeOnVisible = 0x010A9064;    // BSFadeNode vtable slot 53 -> BSFadeNode::OnVisible 0xB4E490
	constexpr uintptr_t Vtbl_TreeOnVisible = 0x010669B8;    // BSTreeNode vtable slot 53 -> BSTreeNode::OnVisible 0x66BF50
	// Actor bones: each NPC's bone transforms are brought up to date after the AI join by
	// Animation::UpdateQueuedScenegraph (ProcessLists::ParallelUpdateAnimationScenegraph 0x96C970).
	constexpr uintptr_t Fn_QueuedScenegraph = 0x00493930;
	constexpr uintptr_t Call_QueuedScenegraph[] = {
		0x0096C8ED,   // ProcessLists::UpdateAnimationScenegraph (one thread)
		0x0096CA73,   // ProcessLists::ParallelUpdateAnimationScenegraph (tasklets off)
		0x0096CB40,   // UpdateAnimSceneGraph (its tasklet function)
	};
	constexpr uintptr_t Anim_Actor = 0x04;                        // Animation::pActor
	constexpr uintptr_t Fn_SetDelayUpdateScenegraph = 0x004939B0;   // Animation::SetDelayUpdateScenegraph(bool)
	constexpr uintptr_t Vtbl_BSFadeNode = 0x010A8F90;
	// Land: TESObjectCELL::Load3D 0x545CF0 gives each cell's land node four BSMultiBoundNode quadrants (cull mode
	// ALLPASS, one BSMultiBoundAABB each); TESObjectLAND::Attach3D 0x5374F0 puts the quadrant's land strips in child 0
	// and sets the AABB to centre + (1024, 1024, height range / 2).
	constexpr uintptr_t Vtbl_MultiBoundOnVisible = 0x010C1DE8;    // BSMultiBoundNode vtable slot 53
	constexpr uintptr_t Fn_MultiBoundOnVisible = 0x00C46F60;      // BSMultiBoundNode::OnVisible
	constexpr uintptr_t MBNode_MultiBound = 0xAC;                 // BSMultiBoundNode::spMultiBound
	constexpr uintptr_t MB_Shape = 0x0C;                          // BSMultiBound::spShape
	constexpr uintptr_t MBAABB_Center = 0x0C;                     // BSMultiBoundAABB::kCenter
	constexpr uintptr_t MBAABB_HalfExtents = 0x18;                // BSMultiBoundAABB::kHalfExtents
	constexpr uintptr_t Vtbl_MBAABB = 0x0101E8E4;                 // BSMultiBoundAABB (BSMultiBoundOBB 0x101E9A4, Sphere 0x101EA8C)
	constexpr uintptr_t Ni_Name = 0x08;                           // NiObjectNET::m_kName (const char*)
	constexpr uintptr_t Culler_Planes = 0x2C;                     // NiCullingProcess::m_kPlanes (BSMultiBoundNode::OnVisible)
	constexpr int VSlot_MBShapeWithinFrustum = 0x9C / 4;          // BSMultiBoundShape::WithinFrustum(NiFrustumPlanes*)
	// The scene's "Grass" node holds one BSMultiBoundNode per grass group (TallGrassGroup), each with an AABB and one
	// TallGrassTriStrips child.
	constexpr uintptr_t Ni_Parent = 0x18;                         // NiAVObject::m_pkParent
	// TESMain::InitSceneGraph names the scene's roots: "Sky", "Weather", "LODRoot" with "LandLOD" (terrain LOD chunks,
	// BGSTerrainChunk::Attach) and "DistantRefLOD" under it.
	constexpr uintptr_t Call_LampTest = 0x00B5E915;         // ShadowSceneNode::PreOnVisible -> ShadowSceneLight::TestFrustumCull 0xB9E970

	// ShadowSceneLight / NiLight / shapes (IDA local types)
	constexpr uintptr_t SSL_Geometries = 0xE0;     // NiTListBase<NiTriStrips>: head +0, count +8
	constexpr uintptr_t SSL_PointLight = 0xF4;     // bool
	constexpr uintptr_t SSL_Light = 0xF8;          // NiLight*
	constexpr uintptr_t SSL_FrustumCull = 0x110;   // UInt16, 255 = off this frame
	constexpr uintptr_t Light_SpecR = 0xE0;        // NiLight::m_kSpec.r = radius
	constexpr uintptr_t Geo_ShadeProperty = 0xA8;  // NiGeometry m_kProperties (+0x9C) . m_spShadeProperty (+0xC)
	constexpr uintptr_t Shade_Type = 0x1C;         // NiShadeProperty::iShaderPropertyType (lighting properties 1-12)
	constexpr uintptr_t Shade_LightListChanged = 0x74;   // BSShaderLightingProperty::bLightListChanged
	constexpr uintptr_t Culler_Camera = 0x0C;      // NiCullingProcess::m_pkCamera

	constexpr uintptr_t ControlsPtr = 0x011F35CC;   // Controls* (DirectInput state)
	typedef int(__thiscall* GetKeyboardButton_t)(void*, int, int);
	const GetKeyboardButton_t GetKeyboardButton = (GetKeyboardButton_t)0x00A24180;   // Controls::GetKeyboardButton
	constexpr int KeyPressed = 1;                                                    // pressed this frame
	typedef bool(__cdecl* IsInMenuMode_t)();
	const IsInMenuMode_t IsInMenuMode = (IsInMenuMode_t)0x00702360;                  // Interface::IsInMenuMode
	typedef bool(__cdecl* ShowMessage_t)(const char*, int, const char*, const char*, float, bool);
	const ShowMessage_t ShowMessage = (ShowMessage_t)0x007052F0;                     // Interface::ShowMessage (HUD corner)

	template <typename T> T& At(void* base, uintptr_t offset) { return *(T*)((char*)base + offset); }
}

// ---------------------------------------------------------------------------------------------------------------
// Patching

static void SafeWrite32(uintptr_t addr, uint32_t value) {
	DWORD old;
	VirtualProtect((void*)addr, 4, PAGE_EXECUTE_READWRITE, &old);
	*(uint32_t*)addr = value;
	VirtualProtect((void*)addr, 4, old, &old);
}

static uintptr_t ReplaceCall(uintptr_t at, void* fn) {
	if (*(uint8_t*)at != 0xE8) return 0;
	const uintptr_t previous = at + 5 + *(int32_t*)(at + 1);
	SafeWrite32(at + 1, (uintptr_t)fn - at - 5);
	return previous;
}

static uintptr_t ReplaceVirtual(uintptr_t slot, void* fn) {
	const uintptr_t previous = *(uintptr_t*)slot;
	SafeWrite32(slot, (uintptr_t)fn);
	return previous;
}

// ---------------------------------------------------------------------------------------------------------------
// Per-object state

struct Record {
	uint32_t formID = 0;
	float pos[3] = {}, scale = 0.0f;           // identity: a freed node's address reused by another object resets this
	float mn[3] = {}, mx[3] = {};              // box: union of the shapes' world bounds (centre +- radius)
	uint16_t geoms = 0;                        // shapes under the node (draw calls it stands for, at least)
	IDirect3DQuery9* query = nullptr;
	uint32_t issued = 0;                       // frame the pending/last query was drawn in
	bool pending = false;
	bool answered = false;
	uint32_t answerFrame = 0;                  // frame the newest answer was drawn in
	uint32_t pixels = 0;
	uint8_t zeroStreak = 0;                    // consecutive answers with 0 pixels
	uint32_t lastSeen = 0;
	// Objects only:
	float corner[8][3] = {};                   // the tested box's corners (world); mn/mx then hold it too
	bool oriented = false;                     // the box is rot * [lmn, lmx] + org
	float rot[9] = {}, org[3] = {}, lmn[3] = {}, lmx[3] = {};
	bool particles = false;                    // holds a particle system: its particles leave any box we build, never hidden
	bool boxPartial = false;                   // built with the frame's vertex budget spent: built again later
	uint32_t boxGen = 0;                       // box mode it was built in (the compare key changes it)
	bool actor = false;                        // an NPC or creature: box rebuilt every frame
	bool door = false;                         // a door, activator or terminal: box rebuilt every frame
	bool issuedGrown = false;                  // its pending query's box was grown for camera movement
	bool afterGrown = false;                   // a grown box showed pixels: tested next frame, one 0 restores the streak
	uint8_t streakBeforeGrown = 0;             // the 0-pixel streak it had before that
	bool tree = false;                         // a SpeedTree (BSTreeNode): box = bound cube + leaf margin
	bool land = false;                         // a land quadrant, terrain LOD chunk or grass group: box = its multibound AABB
	float boxHalf[3] = {};                     // that AABB's half extents (with pos = its centre: the identity)
	uint32_t hiddenFrame = 0;                  // newest frame we hid it in
	uint32_t hideStart = 0;                    // first frame of that hidden spell
	uint32_t flapFrame = 0;                    // first quick re-hide of the current window
	uint8_t flaps = 0;                         // quick re-hides in that window
	bool unstable = false;                     // kept hiding its own box: never tested or hidden again (see CheckFlap)
	bool dbgHide = false;                      // dev log: the hide decision last frame (transitions are logged)
	bool sawPixels = false;                    // an ungrown box of it showed pixels since we last hid it
	float tmn[3] = {}, tmx[3] = {};            // the box its pending query was drawn with
	float amn[3] = {}, amx[3] = {};            // the box its newest answer was about
};

struct Candidate {
	Record* rec;
	bool wouldHide;
};

static std::unordered_map<void*, Record> gRecords;

struct Lamp {
	Record rec;                    // its reach box (rec.mn/mx) and query answers
	void* light = nullptr;         // NiLight (identity)
	uint32_t seenFrame = 0;        // last frame the main view tested it
	bool decision = false;         // hidden this frame (decided once per frame)
	bool overrideActive = false;   // we wrote 255 and must put savedCull back before the next test
	uint16_t savedCull = 0;
	bool hiddenApplied = false;    // our switch-off as of the last main-view frame (shapes marked when it changes)
	bool candidate = false;        // tested this frame
	bool nearCamera = false;
	uint32_t onSince = 0;          // frame our switch-off last ended (the lamp came back on)
};
static std::unordered_map<void*, Lamp> gLamps;
static std::vector<Lamp*> gLampCandidates;
static std::vector<Candidate> gCandidates;
static std::vector<IDirect3DQuery9*> gFreeQueries;
static bool gQueriesSupported = true;

// Main-pass tracking
static bool gInMain = false;
static void* gMainCuller = nullptr;
static void* gMainCamera = nullptr;
static DWORD gMainThread = 0;
static int gFadeDepth = 0;
static uint32_t gFrame = 1;
static bool gFaulted = false;
static bool gCullingOn = true;      // hiding (the hotkey flips it)
static PerfGov::Governor gGovernor;
static bool gGovOff = false;        // the governor has culling switched off here: nothing is collected, tested or hidden
static LONGLONG gHookTicks = 0;     // CPU time in the OnVisible hooks this frame (profiler only)
static bool gToggleMessage = false; // show the new state on the HUD after the scene
static bool gOrientedOn = true;     // bOrientedBoxes, then the compare key
static bool gActorsOn = true;       // bActorCulling, then the compare key
static bool gTreesOn = true;        // bTreeCulling, then the compare key
static bool gActivatorsOn = true;   // bActivatorCulling, then the compare key
static bool gRevealOn = true;       // fRevealDepth > 0, then the compare key
static bool gLandOn = true;         // bLandCulling, then the compare key
static bool gGrassOn = true;        // bGrassCulling, then the compare key
static bool gAnimThrottleOn = true; // bAnimThrottle, then the compare key
constexpr float kRevealMinMove = 0.5f;   // camera moves below this (units per frame) grow nothing
// 0 the INI's settings, 1 land flipped, 2 grass flipped, 3 actor bone throttle flipped (the features still being compared)
static int gCompareMode = 0;
static uint32_t gBoxGen = 1;        // changes when the box mode does: boxes are built again
static bool gCompareMessage = false;
static int gVertexBudget = 0;       // vertices still to be measured this frame
constexpr int kVertexBudget = 150000;
// Camera per frame (ring), for the answer guard
constexpr int kRing = 16;
static float gCamPos[kRing][3], gCamRot[kRing][9];
static float gNowPos[3], gNowRot[9];
static bool gGuardOk[kRing];        // per answer age: has the main camera stayed within the guard since? (once per frame)

// Queries waiting for their answers, in the order they were issued (objects and lamps). Records stay put while listed:
// unordered_map nodes never move, and pending records are never erased.
static std::vector<Record*> gPending;

// ---------------------------------------------------------------------------------------------------------------
// Statistics (sums over the log block)

struct Stats {
	double frames = 0;
	double topFade = 0, candidates = 0, noRef = 0, actors = 0, kinds = 0, lod = 0, smallObj = 0, nearSkip = 0, culledFlag = 0;
	double wouldHide = 0, hideGeoms = 0, candGeoms = 0, guardBlocked = 0, tooOld = 0, noAnswer = 0;
	double issued = 0, answered = 0, notReady = 0, failed = 0, budgetSkips = 0, ageSum = 0, zeroAnswers = 0;
	double issuedCovered = 0, issuedNew = 0, issuedVisible = 0, notDue = 0, behindCamera = 0, alphaTestFrames = 0;
	double alphaTestedFrames = 0;   // frames tested with alpha testing on (full-alpha boxes)
	double clippedBoxes = 0;        // boxes reaching behind the camera or far off screen, tested cut to what can be seen
	double camMismatch = 0, noDepth = 0, identityResets = 0;
	double hidden = 0, hiddenGeoms = 0;                    // actually not drawn (hiding on)
	double unstableSkipped = 0, unstableMarked = 0;        // objects that hid their own box (CheckFlap)
	double lampsOn = 0, lampsTested = 0, lampsNear = 0, lampsCovered = 0, lampShapes = 0, lampShapesCovered = 0;
	double lampsOff = 0, lampFlags = 0, lampsWaiting = 0;
	double onMs = 0, onFrames = 0, offMs = 0, offFrames = 0;   // frame time while hiding is on / off
	double queryUs = 0, pollUs = 0, planUs = 0, prepUs = 0, drawUs = 0, pollsSkipped = 0, sorted = 0;
	double revealFrames = 0, revealPx = 0, revealMaxPx = 0, revealGrown = 0, revealShown = 0, revealRestored = 0;
	double records = 0;
	double boxesBuilt = 0, boxesOriented = 0, boxesAxisTighter = 0, boxesAnimated = 0, boxesPartial = 0, volumeRatio = 0;
	double vertexShapes = 0, sphereShapes = 0, oddShapes = 0;
	struct Moving {
		double seen = 0, cands = 0, nearCam = 0, covered = 0, hidden = 0, moved = 0, guard = 0, old = 0, geoms = 0, hiddenGeoms = 0;
		double noShapes = 0;
	} actor, door;
	double treeSeen = 0, treeCands = 0, treeHidden = 0, treeGeoms = 0, treeHiddenGeoms = 0;
	double multiBoundSeen = 0, landQuads = 0, landNear = 0, landCands = 0, landCovered = 0, landHidden = 0, landGuard = 0;
	double lodSeen = 0, lodNear = 0, lodCands = 0, lodCovered = 0, lodHidden = 0, lodGuard = 0;
	double grassSeen = 0, grassNear = 0, grassCands = 0, grassCovered = 0, grassHidden = 0, grassGuard = 0;
	double mbOutside = 0;   // land / LOD / grass nodes outside the view (left to the game's own test)
	double lodImposter = 0, lodMenu = 0, lodInvisible = 0;   // not candidates, by kind
	double impSeen = 0, impCands = 0, impGeoms = 0, impHidden = 0, impHiddenGeoms = 0;
} gStats;
static LARGE_INTEGER gQpcFreq;

// What the main view did with each actor (keyed by its reference) in its newest frames. The bone throttle reads it
// from other threads (the AI and parallel task threads), so the list sits behind a lock. gFrame and the camera position (gNowPos) are read there too,
// without atomics: aligned 32-bit reads are whole on x86, and a value one frame old only moves a throttle decision by
// a frame.
enum SeenClass { kDrawn, kHidden, kOutside, kSeenClasses };

class SeenList {
public:
	// owner: what the key belongs to (an object root's reference), so an object loaded at a freed node's address does
	// not inherit the old one's state.
	void Mark(void* key, void* owner, uint32_t frame, bool hidden) {
		AcquireSRWLockExclusive(&lock);
		Entry& e = map[key];
		if (e.owner != owner) { e.owner = owner; e.hidden = 0; }
		e.seen = frame;
		if (hidden) e.hidden = frame;
		ReleaseSRWLockExclusive(&lock);
	}
	// Hidden: hidden by us in the newest main view (or the one being drawn). Outside: no main view reached it in the
	// last two frames. In between, or another owner than the one marked, counts as drawn.
	SeenClass Classify(void* key, void* owner, uint32_t now) {
		AcquireSRWLockShared(&lock);
		auto it = map.find(key);
		SeenClass c = kOutside;
		if (it != map.end()) {
			if (it->second.owner != owner) c = kDrawn;
			else if (it->second.hidden + 1 >= now) c = kHidden;
			else if (it->second.seen + 2 >= now) c = kDrawn;
		}
		ReleaseSRWLockShared(&lock);
		return c;
	}
	// Drops what the main view has not reached for 600 frames.
	void Prune(uint32_t now) {
		AcquireSRWLockExclusive(&lock);
		for (auto it = map.begin(); it != map.end();)
			it = it->second.seen + 600 < now ? map.erase(it) : std::next(it);
		ReleaseSRWLockExclusive(&lock);
	}

private:
	struct Entry { uint32_t seen = 0, hidden = 0; void* owner = nullptr; };
	SRWLOCK lock = SRWLOCK_INIT;
	std::unordered_map<void*, Entry> map;
};
static SeenList gSeenActors;
// Developer builds' log: bone updates per log block, by what the main view did with their owner.
static volatile LONG64 gBonesDone[kSeenClasses], gBonesSkipped[kSeenClasses];

static bool gDepthGrows = true, gLoggedFirst = false;

static double MicrosSince(const LARGE_INTEGER& start) {
	LARGE_INTEGER now;
	QueryPerformanceCounter(&now);
	return (double)(now.QuadPart - start.QuadPart) * 1e6 / (double)gQpcFreq.QuadPart;
}

// ---------------------------------------------------------------------------------------------------------------
// Scene walking

typedef const void*(__thiscall* GetRTTI_t)(void*);

static bool IsKindOf(void* object, uintptr_t rtti) {
	const void* r = (*(GetRTTI_t**)object)[Game::VSlot_GetRTTI](object);
	for (int i = 0; r && i < 16; ++i) {
		if ((uintptr_t)r == rtti) return true;
		r = *(const void* const*)((const char*)r + 4);   // NiRTTI::m_pkBaseRTTI
	}
	return false;
}

struct Shape {
	float mn[3], mx[3]; int geoms, visited; bool any;   // union of the shapes' world bound cubes
	// Tighter boxes (rot set): in the root's frame (omn/omx) and along the world axes (wmn/wmx)
	const float* rot; const float* org;
	float omn[3], omx[3], wmn[3], wmx[3]; bool tightAny;
	int vertexShapes, sphereShapes, oddShapes; bool animated, partial, particles;
};

// A shape's extent in its own (model) space, from its vertices: measured once per mesh data and cached.
struct ModelBox { const float* verts; uint16_t count; float bound[4]; float mn[3], mx[3]; };
static std::unordered_map<void*, ModelBox> gModelBoxes;

static bool ShapeModelBox(void* geo, float* mn, float* mx, Shape& s) {
	if (!IsKindOf(geo, Game::RTTI_NiTriBasedGeom) || Game::At<void*>(geo, Game::Geo_SkinInstance)) return false;
	void* data = Game::At<void*>(geo, Game::Geo_ModelData);
	if (!data) return false;
	const uint16_t n = Game::At<uint16_t>(data, Game::Data_Vertices);
	const float* v = Game::At<const float*>(data, Game::Data_Vertex);
	if (!v || !n) return false;
	const float* bound = &Game::At<float>(data, Game::Data_Bound);
	auto it = gModelBoxes.find(data);
	if (it != gModelBoxes.end() && it->second.verts == v && it->second.count == n && !memcmp(it->second.bound, bound, 16)) {
		for (int i = 0; i < 3; ++i) { mn[i] = it->second.mn[i]; mx[i] = it->second.mx[i]; }
		return true;
	}
	if (gVertexBudget < n) { s.partial = true; return false; }
	gVertexBudget -= n;
	for (int i = 0; i < 3; ++i) mn[i] = mx[i] = v[i];
	for (uint32_t k = 1; k < n; ++k)
		for (int i = 0; i < 3; ++i) {
			const float x = v[k * 3 + i];
			if (x < mn[i]) mn[i] = x;
			if (x > mx[i]) mx[i] = x;
		}
	// The vertices must lie in the data's own bound sphere (the engine computes it from them): anything else is not
	// what we think it is, and the shape keeps its bound sphere.
	const float slack = bound[3] * 0.01f + 1.0f;
	for (int i = 0; i < 3; ++i)
		if (!(mn[i] >= bound[i] - bound[3] - slack) || !(mx[i] <= bound[i] + bound[3] + slack)) { ++s.oddShapes; return false; }
	if (gModelBoxes.size() > 50000) gModelBoxes.clear();
	ModelBox& e = gModelBoxes[data];
	e.verts = v; e.count = n;
	memcpy(e.bound, bound, 16);
	for (int i = 0; i < 3; ++i) { e.mn[i] = mn[i]; e.mx[i] = mx[i]; }
	return true;
}

static void Grow(bool& any, float* mn, float* mx, const float* bmn, const float* bmx) {
	for (int i = 0; i < 3; ++i) {
		mn[i] = any ? min(mn[i], bmn[i]) : bmn[i];
		mx[i] = any ? max(mx[i], bmx[i]) : bmx[i];
	}
	any = true;
}

static void WalkShapes(void* object, int depth, Shape& s) {
	if (!object || depth > 32 || ++s.visited > 4096) return;
	if (Game::At<uint32_t>(object, Game::Ni_Flags) & 1u) return;   // APP_CULLED: not drawn
	if (Game::At<void*>(object, Game::Obj_Controllers)) s.animated = true;
	if (IsKindOf(object, Game::RTTI_NiNode)) {
		void** children = Game::At<void**>(object, Game::Node_ChildBase);
		const uint16_t count = Game::At<uint16_t>(object, Game::Node_ChildSize);
		for (uint16_t i = 0; children && i < count; ++i) WalkShapes(children[i], depth + 1, s);
	} else if (IsKindOf(object, Game::RTTI_NiGeometry)) {
		++s.geoms;
		if (IsKindOf(object, Game::RTTI_NiParticles)) s.particles = true;
		const float* b = Game::At<const float*>(object, Game::Ni_WorldBound);
		if (!b || !(b[3] > 0.0f)) return;
		const float smn[3] = { b[0] - b[3], b[1] - b[3], b[2] - b[3] }, smx[3] = { b[0] + b[3], b[1] + b[3], b[2] + b[3] };
		Grow(s.any, s.mn, s.mx, smn, smx);
		if (!s.rot) return;
		float amn[3], amx[3], wmn[3], wmx[3], lmn[3], lmx[3];
		if (ShapeModelBox(object, amn, amx, s)) {
			// world = R_g * (s_g * x) + t_g; in the root's frame: R^T * (world - org)
			const float* gr = &Game::At<float>(object, Game::Ni_WorldRotate);
			const float* gt = &Game::At<float>(object, Game::Ni_WorldTranslate);
			const float gs = Game::At<float>(object, Game::Ni_WorldScale);
			float mw[9], ml[9], ol[3];
			for (int k = 0; k < 9; ++k) mw[k] = gr[k] * gs;
			for (int i = 0; i < 3; ++i)
				for (int j = 0; j < 3; ++j)
					ml[i * 3 + j] = s.rot[0 * 3 + i] * mw[0 * 3 + j] + s.rot[1 * 3 + i] * mw[1 * 3 + j] + s.rot[2 * 3 + i] * mw[2 * 3 + j];
			OcclusionMath::ToLocal(s.rot, s.org, gt, ol);
			OcclusionMath::TransformedBox(mw, gt, amn, amx, wmn, wmx);
			OcclusionMath::TransformedBox(ml, ol, amn, amx, lmn, lmx);
			++s.vertexShapes;
		} else {
			float c[3];
			OcclusionMath::ToLocal(s.rot, s.org, b, c);
			for (int i = 0; i < 3; ++i) {
				wmn[i] = smn[i]; wmx[i] = smx[i];
				lmn[i] = c[i] - b[3]; lmx[i] = c[i] + b[3];
			}
			++s.sphereShapes;
		}
		bool any = s.tightAny;
		Grow(any, s.wmn, s.wmx, wmn, wmx);
		Grow(s.tightAny, s.omn, s.omx, lmn, lmx);
	}
}

// A box measured from the vertices is exactly tight, so for a flat face (a wall piece) the side facing the camera lies
// on the visible surface itself: the box's and the wall's depths tie, the depth test gives it to the wall, the box
// counts as covered by its own object and the object blinks (Vault 21's wall pieces did). Such boxes are padded by
// kTightBoxMargin units on every side, enough to sit clearly in front of the surface at any distance in reversed depth
// and to tens of thousands of units in 24-bit depth.
constexpr float kTightBoxMargin = 4.0f;

// The old box is the union of the shapes' bound cubes, cut to the node's own bound cube (both contain every shape).
// With oriented boxes on, the shapes' measured extents give two more boxes, in the object's frame and along the world
// axes (each cut to the node's bound too); the smallest box holding the whole object is tested.
static void RebuildShape(void* node, const float* bound, Record& rec) {
	Shape s{};
	if (rec.tree) {   // the bound's cube plus room for the leaf cards (see the header)
		WalkShapes(node, 0, s);
		rec.geoms = (uint16_t)min(s.geoms, 65535);
		rec.particles = s.particles;
		const float reach = bound[3] * 1.2f + gSet.treeMargin;
		for (int i = 0; i < 3; ++i) { rec.mn[i] = bound[i] - reach; rec.mx[i] = bound[i] + reach; }
		rec.oriented = false;
		rec.boxPartial = false;
		rec.boxGen = gBoxGen;
		OcclusionMath::AxisCorners(rec.mn, rec.mx, rec.corner);
		return;
	}
	const float* rot = &Game::At<float>(node, Game::Ni_WorldRotate);
	const float* org = &Game::At<float>(node, Game::Ni_WorldTranslate);
	// The local-frame maths needs a true rotation (rot^T * rot = identity); anything else keeps the old box.
	bool rotation = true;
	for (int i = 0; i < 3 && rotation; ++i)
		for (int j = 0; j < 3; ++j) {
			const float d = rot[0 * 3 + i] * rot[0 * 3 + j] + rot[1 * 3 + i] * rot[1 * 3 + j] + rot[2 * 3 + i] * rot[2 * 3 + j];
			if (!(std::fabs(d - (i == j ? 1.0f : 0.0f)) < 0.001f)) { rotation = false; break; }
		}
	if (gOrientedOn && rotation) { s.rot = rot; s.org = org; }
	WalkShapes(node, 0, s);
	rec.geoms = (uint16_t)min(s.geoms, 65535);
	rec.particles = s.particles;
	for (int i = 0; i < 3; ++i) {
		const float lo = bound[i] - bound[3], hi = bound[i] + bound[3];
		rec.mn[i] = s.any ? max(s.mn[i], lo) : lo;
		rec.mx[i] = s.any ? min(s.mx[i], hi) : hi;
		if (rec.mx[i] < rec.mn[i]) { rec.mn[i] = lo; rec.mx[i] = hi; }
	}
	rec.oriented = false;
	rec.boxPartial = s.partial;
	rec.boxGen = gBoxGen;
	gStats.boxesBuilt += 1;
	if (s.partial) gStats.boxesPartial += 1;
	const float oldVolume = OcclusionMath::BoxVolume(rec.mn, rec.mx);
	float volume = oldVolume;
	if (gOrientedOn && s.animated) gStats.boxesAnimated += 1;
	if (gOrientedOn && s.tightAny && !s.animated) {
		gStats.vertexShapes += s.vertexShapes;
		gStats.sphereShapes += s.sphereShapes;
		gStats.oddShapes += s.oddShapes;
		float wmn[3], wmx[3], lmn[3], lmx[3], c[3];
		bool axisOk = true, localOk = true;
		OcclusionMath::ToLocal(rot, org, bound, c);
		for (int i = 0; i < 3; ++i) {
			wmn[i] = max(s.wmn[i], rec.mn[i]); wmx[i] = min(s.wmx[i], rec.mx[i]);
			lmn[i] = max(s.omn[i], c[i] - bound[3]); lmx[i] = min(s.omx[i], c[i] + bound[3]);
			axisOk = axisOk && wmn[i] <= wmx[i];
			localOk = localOk && lmn[i] <= lmx[i];
		}
		for (int i = 0; i < 3; ++i) {   // padded off their own surfaces (see kTightBoxMargin)
			wmn[i] -= kTightBoxMargin; wmx[i] += kTightBoxMargin;
			lmn[i] -= kTightBoxMargin; lmx[i] += kTightBoxMargin;
		}
		if (axisOk && OcclusionMath::BoxVolume(wmn, wmx) < volume) {
			for (int i = 0; i < 3; ++i) { rec.mn[i] = wmn[i]; rec.mx[i] = wmx[i]; }
			volume = OcclusionMath::BoxVolume(wmn, wmx);
			gStats.boxesAxisTighter += 1;
		}
		if (localOk && OcclusionMath::BoxVolume(lmn, lmx) < volume * 0.98f) {
			rec.oriented = true;
			for (int i = 0; i < 9; ++i) rec.rot[i] = rot[i];
			for (int i = 0; i < 3; ++i) { rec.org[i] = org[i]; rec.lmn[i] = lmn[i]; rec.lmx[i] = lmx[i]; }
			volume = OcclusionMath::BoxVolume(lmn, lmx);
			gStats.boxesOriented += 1;
		}
	}
	if (oldVolume > 0.0f) gStats.volumeRatio += volume / oldVolume;
	else gStats.volumeRatio += 1.0;
	if (rec.oriented) {
		OcclusionMath::OrientedCorners(rec.rot, rec.org, rec.lmn, rec.lmx, rec.corner);
		// mn/mx (groups' unions) = the oriented box's world extent, cut to the axis box: both hold the object
		float cmn[3], cmx[3];
		for (int i = 0; i < 3; ++i) { cmn[i] = cmx[i] = rec.corner[0][i]; }
		for (int k = 1; k < 8; ++k)
			for (int i = 0; i < 3; ++i) { cmn[i] = min(cmn[i], rec.corner[k][i]); cmx[i] = max(cmx[i], rec.corner[k][i]); }
		for (int i = 0; i < 3; ++i) { rec.mn[i] = max(rec.mn[i], cmn[i]); rec.mx[i] = min(rec.mx[i], cmx[i]); }
	} else {
		OcclusionMath::AxisCorners(rec.mn, rec.mx, rec.corner);
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Collecting (main pass, inside BSFadeNode::OnVisible)

// May the newest answer be used now? Its age in frames, and the camera's turn and move since it was drawn.
static bool AnswerUsableAt(const Record& rec, bool& tooOld, const float* nowPos, const float* nowRot);

// The guard for every answer age at once, for the main camera (an acos per age per frame, not per object).
static void ComputeGuard() {
	for (uint32_t age = 1; age < (uint32_t)kRing; ++age) {
		const int slot = (gFrame - age) % kRing;
		const float* p = gCamPos[slot];
		const float dx = gNowPos[0] - p[0], dy = gNowPos[1] - p[1], dz = gNowPos[2] - p[2];
		gGuardOk[age] = std::sqrt(dx * dx + dy * dy + dz * dz) <= gSet.guardUnits * age &&
			OcclusionMath::RotationAngleDegrees(gNowRot, gCamRot[slot]) <= gSet.guardDegrees * age;
	}
}

// AnswerUsableAt for the main camera, from the table.
static bool AnswerUsable(const Record& rec, bool& tooOld) {
	tooOld = false;
	const uint32_t age = gFrame - rec.answerFrame;
	if (age < 1 || age > (uint32_t)gSet.maxAnswerAge || age >= kRing) { tooOld = true; return false; }
	return gGuardOk[age];
}

static bool AnswerUsableAt(const Record& rec, bool& tooOld, const float* nowPos, const float* nowRot) {
	tooOld = false;
	const uint32_t age = gFrame - rec.answerFrame;
	if (age < 1 || age > (uint32_t)gSet.maxAnswerAge || age >= kRing) { tooOld = true; return false; }
	const int slot = rec.answerFrame % kRing;
	const float* p = gCamPos[slot];
	const float dx = nowPos[0] - p[0], dy = nowPos[1] - p[1], dz = nowPos[2] - p[2];
	if (std::sqrt(dx * dx + dy * dy + dz * dz) > gSet.guardUnits * age) return false;
	return OcclusionMath::RotationAngleDegrees(nowRot, gCamRot[slot]) <= gSet.guardDegrees * age;
}

// Things that move (NPCs and creatures; doors, activators and terminals): box = world bound sphere + margin, every
// frame; hidden while the current bound is still inside the box of the newest 0-pixel answer (and the camera guard
// holds, as for objects).
// Flicker guard. An object whose test box lies behind its own surface hides its own box: drawn, the box is covered and
// after two 0-pixel answers the object is hidden; hidden, the box shows at the very next answer and it is drawn again.
// It blinks with a period of about four frames, hidden one or two frames each time. Looking around makes short
// show/hide cycles too, but not that short and not that regular, so a cycle counts only when the hidden spell lasted
// at most kFlapSpell frames and the object was hidden again at most kFlapGap frames after its own (ungrown) box showed
// pixels. After kFlapLimit such cycles within kFlapWindow frames the object is never tested or hidden again (until
// another object takes its place), and the log says which one.
// A real blinker (period ~4 frames: shown, two 0-pixel answers, hidden one or two frames) makes ~15 cycles a second, so
// 8 within 2 s; looking around in Vault 21 still made the odd shorter run of 6 (1.2.2-dev1), not 8 this tight.
constexpr uint32_t kFlapGap = 4, kFlapSpell = 2, kFlapWindow = 120;
constexpr int kFlapLimit = 8;

static bool CheckFlap(Record& rec, bool hide, void* ref) {
	if (!hide || !gCullingOn) return hide;
	// Shown briefly because its own (ungrown) box showed pixels, now hidden again. Shows that come from the camera guard
	// or from boxes grown while moving (a margin's pixels, then covered again) are not counted.
	const bool newSpell = rec.hiddenFrame + 1 < gFrame;
	if (newSpell && rec.hiddenFrame && rec.sawPixels && gFrame - rec.hiddenFrame <= kFlapGap &&
		rec.hiddenFrame - rec.hideStart + 1 <= kFlapSpell) {
		if (!rec.flaps || gFrame - rec.flapFrame > kFlapWindow) { rec.flaps = 0; rec.flapFrame = gFrame; }
		if (++rec.flaps >= kFlapLimit) {
			rec.unstable = true;
			gStats.unstableMarked += 1;
			static int logged = 0;
			if (logged++ < 32) {
				void* base = ref ? Game::At<void*>(ref, Game::Ref_Base) : nullptr;
				Log("[frame %u] %s %08X (base %08X) kept hiding its own test box (it blinked): never hidden again | box %.0f x %.0f "
					"x %.0f %s at (%.0f, %.0f, %.0f)", gFrame, rec.land ? "land/LOD/grass box" : rec.actor ? "actor" : rec.door ?
					"door/activator" : rec.tree ? "tree" : "object", ref ? Game::At<uint32_t>(ref, Game::Form_ID) : 0u,
					base ? Game::At<uint32_t>(base, Game::Form_ID) : 0u, rec.mx[0] - rec.mn[0], rec.mx[1] - rec.mn[1],
					rec.mx[2] - rec.mn[2], rec.oriented ? "(oriented, from its vertices)" : "(along the world axes)",
					(rec.mn[0] + rec.mx[0]) * 0.5f, (rec.mn[1] + rec.mx[1]) * 0.5f, (rec.mn[2] + rec.mx[2]) * 0.5f);
			}
			return false;
		}
	}
	if (newSpell) rec.hideStart = gFrame;
	rec.hiddenFrame = gFrame;
	rec.sawPixels = false;
	return true;
}

static bool CollectMoving(void* node, void* ref, const float* bound, bool isActor) {
	Stats::Moving& st = isActor ? gStats.actor : gStats.door;
	Record& rec = gRecords[node];
	const uint32_t formID = Game::At<uint32_t>(ref, Game::Form_ID);
	if (rec.lastSeen == 0 || rec.formID != formID || rec.actor != isActor || rec.door == isActor || rec.land) {
		if (rec.lastSeen != 0) gStats.identityResets += 1;
		if (rec.pending) { rec.query->Release(); rec.query = nullptr; }
		rec.formID = formID;
		rec.pending = false; rec.answered = false; rec.zeroStreak = 0; rec.afterGrown = false; rec.pixels = 0;
		rec.unstable = false; rec.flaps = 0; rec.hiddenFrame = 0; rec.hideStart = 0; rec.sawPixels = false;
		rec.oriented = false; rec.boxPartial = false; rec.tree = false; rec.land = false;
		rec.actor = isActor;
		rec.door = !isActor;
		Shape s{};
		WalkShapes(node, 0, s);   // shape count (nothing to draw: never tested)
		rec.geoms = (uint16_t)min(s.geoms, 65535);
	}
	rec.lastSeen = gFrame;
	rec.boxGen = gBoxGen;
	st.seen += 1;
	if (!rec.geoms) { st.noShapes += 1; return false; }
	const float r = bound[3];
	const float margin = isActor ? r * 0.1f + gSet.actorMargin : r * 0.05f + gSet.activatorMargin;
	float cmn[3], cmx[3];
	for (int i = 0; i < 3; ++i) {
		cmn[i] = bound[i] - r; cmx[i] = bound[i] + r;
		rec.mn[i] = cmn[i] - margin; rec.mx[i] = cmx[i] + margin;
	}
	OcclusionMath::AxisCorners(rec.mn, rec.mx, rec.corner);
	if (OcclusionMath::DistanceToBox(gNowPos, rec.mn, rec.mx) < gSet.nearDistance) { st.nearCam += 1; return false; }

	if (rec.unstable) { gStats.unstableSkipped += 1; return false; }
	st.cands += 1;
	st.geoms += rec.geoms;
	bool hide = false;
	if (rec.answered && rec.zeroStreak >= 2) {
		st.covered += 1;
		bool inside = true;
		for (int i = 0; i < 3; ++i) inside = inside && cmn[i] >= rec.amn[i] && cmx[i] <= rec.amx[i];
		bool tooOld;
		if (!inside) st.moved += 1;
		else if (AnswerUsable(rec, tooOld)) hide = true;
		else if (tooOld) st.old += 1;
		else st.guard += 1;
	}
	hide = CheckFlap(rec, hide, ref);
	gCandidates.push_back({ &rec, hide });
	if (hide && gCullingOn) { st.hidden += 1; st.hiddenGeoms += rec.geoms; }
	if (isActor && hide && gCullingOn) gSeenActors.Mark(ref, ref, gFrame, true);
	return hide;
}

static __declspec(noinline) bool Collect(void* node, bool tree) {
	if (tree) {
		gStats.treeSeen += 1;
		if (!gTreesOn) return false;
	}
	gStats.topFade += 1;
	void* ref = Game::At<void*>(node, Game::Fade_LinkedRef);
	if (!ref) { gStats.noRef += 1; return false; }
	const uint8_t refType = Game::At<uint8_t>(ref, Game::Form_Type);
	void* base = Game::At<void*>(ref, Game::Ref_Base);
	const uint8_t baseType = base ? Game::At<uint8_t>(base, Game::Form_Type) : 0;
	const uint32_t mult = Game::At<uint32_t>(node, Game::Fade_MultType);
	const float* bound = Game::At<const float*>(node, Game::Ni_WorldBound);

	bool skip = true;
	const bool isActorRef = (refType == Game::kCharacter || refType == Game::kCreature) && ref != *(void**)Game::PlayerPtr;
	if (isActorRef) gSeenActors.Mark(ref, ref, gFrame, false);   // reached by the main view (CollectMoving marks the hidden ones)
	if (gActorsOn && (refType == Game::kCharacter || refType == Game::kCreature) && mult != Game::kLodBodyPart &&
		ref != *(void**)Game::PlayerPtr && bound && bound[3] > 0.0f && bound[3] < 10000.0f &&
		!(Game::At<uint32_t>(node, Game::Ni_Flags) & 1u)) {
		return CollectMoving(node, ref, bound, true);
	}
	if (gActivatorsOn && (baseType == Game::kDOOR || baseType == Game::kACTI || baseType == Game::kTACT ||
		baseType == Game::kTERM) && refType != Game::kCharacter && refType != Game::kCreature && bound &&
		bound[3] >= gSet.minRadius && bound[3] < 100000.0f && !(Game::At<uint32_t>(node, Game::Ni_Flags) & 1u)) {
		return CollectMoving(node, ref, bound, false);
	}
	if (refType == Game::kCharacter || refType == Game::kCreature || mult == Game::kLodActors || mult == Game::kLodBodyPart)
		gStats.actors += 1;
	else if ((refType >= Game::kMissile && refType <= Game::kFlame) || refType == Game::kContBeam || baseType == Game::kDOOR ||
	         baseType == Game::kLIGH || baseType == Game::kACTI || baseType == Game::kTACT || baseType == Game::kTERM ||
	         baseType == Game::kPWAT)
		gStats.kinds += 1;
	else if (mult == Game::kLodDistant && !gSet.distantLOD)
		gStats.lod += 1;
	else if (mult == Game::kLodImposter && !gSet.imposters)
		gStats.lodImposter += 1;
	else if (mult == Game::kLodMenu)
		gStats.lodMenu += 1;
	else if (mult == Game::kLodInvisible)
		gStats.lodInvisible += 1;
	else if (!bound || !(bound[3] >= gSet.minRadius))
		gStats.smallObj += 1;
	else if (Game::At<uint32_t>(node, Game::Ni_Flags) & 1u)
		gStats.culledFlag += 1;
	else
		skip = false;
	if (mult == Game::kLodImposter) gStats.impSeen += 1;
	if (skip) return false;

	Record& rec = gRecords[node];
	const uint32_t formID = Game::At<uint32_t>(ref, Game::Form_ID);
	const float* pos = &Game::At<float>(node, Game::Ni_WorldTranslate);
	const float scale = Game::At<float>(node, Game::Ni_WorldScale);
	const bool same = rec.lastSeen != 0 && !rec.actor && !rec.door && !rec.land && rec.tree == tree && rec.formID == formID && rec.scale == scale &&
		rec.pos[0] == pos[0] && rec.pos[1] == pos[1] && rec.pos[2] == pos[2];
	if (!same) {
		if (rec.lastSeen != 0) gStats.identityResets += 1;
		if (rec.pending) { rec.query->Release(); rec.query = nullptr; }   // its answer belongs to the old object
		rec.formID = formID; rec.scale = scale;
		rec.pos[0] = pos[0]; rec.pos[1] = pos[1]; rec.pos[2] = pos[2];
		rec.pending = false; rec.answered = false; rec.zeroStreak = 0; rec.afterGrown = false; rec.pixels = 0;
		rec.unstable = false; rec.flaps = 0; rec.hiddenFrame = 0; rec.hideStart = 0; rec.sawPixels = false;
		rec.actor = false;
		rec.door = false;
		rec.land = false;
		rec.tree = tree;
		RebuildShape(node, bound, rec);
	} else if (rec.boxGen != gBoxGen || rec.boxPartial) {
		RebuildShape(node, bound, rec);   // another box mode, or measured in full now: both boxes hold the object, answers stay
	}
	rec.lastSeen = gFrame;
	// Dust, smoke, steam: particles drift outside the box measured from the emitter, so a covered box would hide
	// particles still in view (the dust blinked). Never hidden.
	if (rec.particles) { gStats.kinds += 1; return false; }

	const float distance = rec.oriented ? OcclusionMath::DistanceToOrientedBox(gNowPos, rec.rot, rec.org, rec.lmn, rec.lmx) :
		OcclusionMath::DistanceToBox(gNowPos, rec.mn, rec.mx);
	if (distance < gSet.nearDistance) { gStats.nearSkip += 1; return false; }

	if (rec.unstable) { gStats.unstableSkipped += 1; return false; }
	gStats.candidates += 1;
	gStats.candGeoms += rec.geoms;
	bool hide = false;
	if (!rec.answered) gStats.noAnswer += 1;
	else if (rec.zeroStreak >= 2) {
		bool tooOld;
		if (AnswerUsable(rec, tooOld)) hide = true;
		else if (tooOld) gStats.tooOld += 1;
		else gStats.guardBlocked += 1;
	}
	hide = CheckFlap(rec, hide, ref);
	if (hide) { gStats.wouldHide += 1; gStats.hideGeoms += rec.geoms; }
	gCandidates.push_back({ &rec, hide });
	if (hide && gCullingOn) { gStats.hidden += 1; gStats.hiddenGeoms += rec.geoms; }
	if (mult == Game::kLodImposter) {
		gStats.impCands += 1;
		gStats.impGeoms += rec.geoms;
		if (hide && gCullingOn) { gStats.impHidden += 1; gStats.impHiddenGeoms += rec.geoms; }
	}
	if (tree) {
		gStats.treeCands += 1;
		gStats.treeGeoms += rec.geoms;
		if (hide && gCullingOn) { gStats.treeHidden += 1; gStats.treeHiddenGeoms += rec.geoms; }
	}
	if (kDevTools && rec.dbgHide != hide) {   // dev log: every hide/show change of an ordinary object (capped)
		static int logged = 0;
		if (logged++ < 3000) {
			void* b = Game::At<void*>(ref, Game::Ref_Base);
			Log("[frame %u] %s ref %08X base %08X pixels %u streak %u r %.0f box %.0f x %.0f x %.0f cam %s", gFrame, hide ? "HIDE" : "show",
				formID, b ? Game::At<uint32_t>(b, Game::Form_ID) : 0u, rec.pixels, (unsigned)rec.zeroStreak, bound[3],
				rec.mx[0] - rec.mn[0], rec.mx[1] - rec.mn[1], rec.mx[2] - rec.mn[2], gCullingOn ? "culling" : "measuring");
		}
		rec.dbgHide = hide;
	}
	return hide;
}

static void OnFault(const char* where) {
	gFaulted = true;
	Log("Error: an exception in %s; the plugin has switched itself off for this session", where);
}

// True when the object is to be hidden. An exception draws it (and switches the plugin off).
// Multibound nodes (BSMultiBoundNode::OnVisible). Land quadrants: the box is the quadrant's own multibound AABB (the
// land's real height range), plus fLandMargin up and down. Distant terrain LOD chunks (any node below "LandLOD"): the
// chunk's AABB, same margin. Static boxes, kept while the AABB stays where it was; hidden on the same rule as objects.
// Everything else is left alone (developer builds tally it by kind for the log).

static const char* NodeName(void* node) { return node ? Game::At<const char*>(node, Game::Ni_Name) : nullptr; }
static bool NameIs(void* node, const char* name) { const char* n = NodeName(node); return n && strcmp(n, name) == 0; }
static const char* RttiName(void* object) {
	const void* r = (*(GetRTTI_t**)object)[Game::VSlot_GetRTTI](object);
	return r ? *(const char* const*)r : "?";
}

enum BoxedKind { kBoxLand, kBoxLod, kBoxGrass };

static bool CollectBoxed(void* node, const float* c, const float* h, BoxedKind kind) {
	double* st[6];   // near, candidates, covered, hidden, guard (by kind)
	if (kind == kBoxLand) { st[0] = &gStats.landNear; st[1] = &gStats.landCands; st[2] = &gStats.landCovered; st[3] = &gStats.landHidden; st[4] = &gStats.landGuard; }
	else if (kind == kBoxLod) { st[0] = &gStats.lodNear; st[1] = &gStats.lodCands; st[2] = &gStats.lodCovered; st[3] = &gStats.lodHidden; st[4] = &gStats.lodGuard; }
	else { st[0] = &gStats.grassNear; st[1] = &gStats.grassCands; st[2] = &gStats.grassCovered; st[3] = &gStats.grassHidden; st[4] = &gStats.grassGuard; }
	Record& rec = gRecords[node];
	if (rec.lastSeen == 0 || !rec.land || rec.pos[0] != c[0] || rec.pos[1] != c[1] || rec.pos[2] != c[2] ||
		rec.boxHalf[0] != h[0] || rec.boxHalf[1] != h[1] || rec.boxHalf[2] != h[2]) {
		if (rec.lastSeen != 0) gStats.identityResets += 1;
		if (rec.pending) { rec.query->Release(); rec.query = nullptr; }
		rec.formID = 0;
		rec.pos[0] = c[0]; rec.pos[1] = c[1]; rec.pos[2] = c[2];
		rec.boxHalf[0] = h[0]; rec.boxHalf[1] = h[1]; rec.boxHalf[2] = h[2];
		rec.pending = false; rec.answered = false; rec.zeroStreak = 0; rec.afterGrown = false; rec.pixels = 0;
		rec.unstable = false; rec.flaps = 0; rec.hiddenFrame = 0; rec.hideStart = 0; rec.sawPixels = false;
		rec.oriented = false; rec.boxPartial = false; rec.tree = false; rec.actor = false; rec.door = false;
		rec.land = true;
		rec.geoms = 1;
		for (int i = 0; i < 3; ++i) {
			const float m = kind == kBoxGrass ? gSet.grassMargin : (i == 2 ? gSet.landMargin : 0.0f);
			rec.mn[i] = c[i] - h[i] - m;
			rec.mx[i] = c[i] + h[i] + m;
		}
		OcclusionMath::AxisCorners(rec.mn, rec.mx, rec.corner);
	}
	rec.lastSeen = gFrame;
	rec.boxGen = gBoxGen;
	if (OcclusionMath::DistanceToBox(gNowPos, rec.mn, rec.mx) < gSet.nearDistance) { *st[0] += 1; return false; }
	if (rec.unstable) { gStats.unstableSkipped += 1; return false; }
	*st[1] += 1;
	bool hide = false;
	if (rec.answered && rec.zeroStreak >= 2) {
		*st[2] += 1;
		bool tooOld;
		hide = AnswerUsable(rec, tooOld);
		if (!hide) *st[4] += 1;
	}
	hide = CheckFlap(rec, hide, nullptr);
	gCandidates.push_back({ &rec, hide });
	if (hide && gCullingOn) *st[3] += 1;
	return hide;
}

typedef bool(__thiscall* WithinFrustum_t)(void*, void*);

// The game's own test for this node's box against the main view's planes (what BSMultiBoundNode::OnVisible does).
static bool ShapeInView(void* shape, void* culler) {
	return (*(WithinFrustum_t**)shape)[Game::VSlot_MBShapeWithinFrustum](shape, (char*)culler + Game::Culler_Planes);
}

static bool CollectMultiBound(void* node, void* culler) {
	gStats.multiBoundSeen += 1;
	void* mb = Game::At<void*>(node, Game::MBNode_MultiBound);
	void* shape = mb ? Game::At<void*>(mb, Game::MB_Shape) : nullptr;
	const uint16_t children = Game::At<uint16_t>(node, Game::Node_ChildSize);
	if (!shape || !children || *(uintptr_t*)shape != Game::Vtbl_MBAABB) {
		return false;
	}
	const float* c = &Game::At<float>(shape, Game::MBAABB_Center);
	const float* h = &Game::At<float>(shape, Game::MBAABB_HalfExtents);
	const bool sane = h[0] > 0.0f && h[1] > 0.0f && h[2] >= 0.0f && h[0] < 1.0e6f && h[1] < 1.0e6f && h[2] < 1.0e6f;
	void* child = *Game::At<void**>(node, Game::Node_ChildBase);
	// A land quadrant: 2048 x 2048, its land strips as the only child.
	if (sane && children == 1 && h[0] == 1024.0f && h[1] == 1024.0f && child && IsKindOf(child, Game::RTTI_NiGeometry)) {
		gStats.landQuads += 1;
		if (!gLandOn) return false;
		if (!ShapeInView(shape, culler)) { gStats.mbOutside += 1; return false; }
		return CollectBoxed(node, c, h, kBoxLand);
	}
	// A grass group: one TallGrassTriStrips child, directly under the scene's "Grass" node.
	if (sane && children == 1 && child && NameIs(Game::At<void*>(node, Game::Ni_Parent), "Grass") &&
		strcmp(RttiName(child), "TallGrassTriStrips") == 0) {
		gStats.grassSeen += 1;
		if (!gGrassOn) return false;
		if (!ShapeInView(shape, culler)) { gStats.mbOutside += 1; return false; }
		return CollectBoxed(node, c, h, kBoxGrass);
	}
	// A distant terrain LOD chunk: somewhere below the scene's "LandLOD" node (a few levels at most).
	bool lod = false;
	void* p = Game::At<void*>(node, Game::Ni_Parent);
	for (int i = 0; p && i < 4 && !lod; ++i, p = Game::At<void*>(p, Game::Ni_Parent)) lod = NameIs(p, "LandLOD");
	if (sane && lod) {
		gStats.lodSeen += 1;
		if (!gSet.lodTerrain || !gLandOn) return false;
		if (!ShapeInView(shape, culler)) { gStats.mbOutside += 1; return false; }
		return CollectBoxed(node, c, h, kBoxLod);
	}
	return false;
}

static bool SafeCollectMultiBound(void* node, void* culler) {
	__try { return CollectMultiBound(node, culler); }
	__except (EXCEPTION_EXECUTE_HANDLER) { OnFault("collecting land, terrain LOD or grass"); return false; }
}

static bool SafeCollect(void* node, bool tree) {
	__try { return Collect(node, tree); }
	__except (EXCEPTION_EXECUTE_HANDLER) { OnFault("collecting"); return false; }
}

// ---------------------------------------------------------------------------------------------------------------
// Queries (after the main opaque pass)

static void ReleaseAll() {
	gPending.clear();
	gModelBoxes.clear();
	for (auto& entry : gRecords) if (entry.second.query) entry.second.query->Release();
	gRecords.clear();
	for (auto& entry : gLamps) {
		if (entry.second.rec.query) entry.second.rec.query->Release();
		entry.second.rec = Record{};
	}
	gLampCandidates.clear();
	for (IDirect3DQuery9* q : gFreeQueries) q->Release();
	gFreeQueries.clear();
	gCandidates.clear();
}

static constexpr DWORD kFVF = D3DFVF_XYZRHW | D3DFVF_DIFFUSE;

// The few device states the box draws need, each read first and put back to exactly that value (see the header).
struct MinimalStates {
	static constexpr int kStates = 9;
	IDirect3DDevice9* device = nullptr;
	D3DRENDERSTATETYPE type[kStates] = { D3DRS_COLORWRITEENABLE, D3DRS_COLORWRITEENABLE1, D3DRS_COLORWRITEENABLE2,
		D3DRS_COLORWRITEENABLE3, D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_ZFUNC, D3DRS_STENCILENABLE, D3DRS_SCISSORTESTENABLE };
	DWORD saved[kStates] = {}, now[kStates] = {};
	DWORD cull = 0, fvf = 0;
	IDirect3DVertexShader9* vs = nullptr;
	IDirect3DPixelShader9* ps = nullptr;
	IDirect3DVertexDeclaration9* decl = nullptr;
	IDirect3DVertexBuffer9* vb = nullptr;
	UINT offset = 0, stride = 0;
	bool active = false;
	// With alpha testing on, the boxes' alpha must be their own vertex colour (255), not whatever texture stage 0 holds:
	// stage 0 alpha = diffuse, stage 1 off. Alpha testing itself is never touched.
	bool alphaOn = false;
	DWORD alphaOp0 = 0, alphaArg0 = 0, colorOp1 = 0;

	void Set(int i, DWORD value) {
		if (now[i] != value) { device->SetRenderState(type[i], value); now[i] = value; }
	}

	// Whether a fully opaque pixel (alpha 255) passes the alpha comparison func(255, ref).
	static bool OpaquePasses(DWORD func, DWORD ref) {
		switch (func) {
		case D3DCMP_ALWAYS: case D3DCMP_GREATEREQUAL: return true;
		case D3DCMP_GREATER: case D3DCMP_NOTEQUAL: return ref < 255;
		case D3DCMP_EQUAL: case D3DCMP_LESSEQUAL: return ref == 255;
		default: return false;   // LESS, NEVER
		}
	}

	// False (and nothing changed) when alpha testing is on with a comparison that would cut fully opaque box pixels.
	// Alpha testing itself is never written (see the header).
	bool Enter(IDirect3DDevice9* d, bool depthGrows) {
		DWORD alphaTest = FALSE, func = D3DCMP_ALWAYS, ref = 0;
		if (FAILED(d->GetRenderState(D3DRS_ALPHATESTENABLE, &alphaTest))) return false;
		alphaOn = alphaTest != FALSE;
		if (alphaOn && (FAILED(d->GetRenderState(D3DRS_ALPHAFUNC, &func)) || FAILED(d->GetRenderState(D3DRS_ALPHAREF, &ref)) ||
			!OpaquePasses(func, ref & 0xFF)))
			return false;
		if (alphaOn && (FAILED(d->GetTextureStageState(0, D3DTSS_ALPHAOP, &alphaOp0)) ||
			FAILED(d->GetTextureStageState(0, D3DTSS_ALPHAARG1, &alphaArg0)) ||
			FAILED(d->GetTextureStageState(1, D3DTSS_COLOROP, &colorOp1))))
			return false;
		device = d;
		for (int i = 0; i < kStates; ++i) { device->GetRenderState(type[i], &saved[i]); now[i] = saved[i]; }
		device->GetRenderState(D3DRS_CULLMODE, &cull);
		device->GetVertexShader(&vs);
		device->GetPixelShader(&ps);
		device->GetVertexDeclaration(&decl);
		device->GetFVF(&fvf);
		device->GetStreamSource(0, &vb, &offset, &stride);
		active = true;
		for (int i = 0; i < 4; ++i) Set(i, 0);            // no colour writes
		Set(4, D3DZB_TRUE);
		Set(5, FALSE);                                      // no depth writes
		const DWORD z = now[6];
		const bool sameWay = depthGrows ? (z == D3DCMP_LESS || z == D3DCMP_LESSEQUAL) : (z == D3DCMP_GREATER || z == D3DCMP_GREATEREQUAL);
		if (!sameWay) Set(6, depthGrows ? D3DCMP_LESSEQUAL : D3DCMP_GREATEREQUAL);
		Set(7, FALSE);
		Set(8, FALSE);
		if (cull != D3DCULL_NONE) device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
		device->SetVertexShader(nullptr);
		device->SetPixelShader(nullptr);
		device->SetFVF(kFVF);
		if (alphaOn) {
			if (alphaOp0 != D3DTOP_SELECTARG1) device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
			if (alphaArg0 != D3DTA_DIFFUSE) device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
			if (colorOp1 != D3DTOP_DISABLE) device->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
		}
		return true;
	}

	void Leave() {
		if (!active) return;
		active = false;
		if (alphaOn) {
			if (colorOp1 != D3DTOP_DISABLE) device->SetTextureStageState(1, D3DTSS_COLOROP, colorOp1);
			if (alphaArg0 != D3DTA_DIFFUSE) device->SetTextureStageState(0, D3DTSS_ALPHAARG1, alphaArg0);
			if (alphaOp0 != D3DTOP_SELECTARG1) device->SetTextureStageState(0, D3DTSS_ALPHAOP, alphaOp0);
		}
		if (decl) device->SetVertexDeclaration(decl); else device->SetFVF(fvf);
		device->SetStreamSource(0, vb, offset, stride);
		device->SetVertexShader(vs);
		device->SetPixelShader(ps);
		if (cull != D3DCULL_NONE) device->SetRenderState(D3DRS_CULLMODE, cull);
		for (int i = 0; i < kStates; ++i) Set(i, saved[i]);
		if (decl) { decl->Release(); decl = nullptr; }
		if (vb) { vb->Release(); vb = nullptr; }
		if (vs) { vs->Release(); vs = nullptr; }
		if (ps) { ps->Release(); ps = nullptr; }
	}
};
static MinimalStates gStates;

// This frame's tests: boxes projected first (8 corners each), drawn after.
// cls -1 = a lamp. A plain box is its 8 projected corners (expanded into 36 vertices when drawn); a clipped one is
// its triangle list (count vertices). A grown box has a second, grown copy right after the original (both are drawn:
// growth alone can leave slivers of the original uncovered).
struct BatchItem { Record* rec; int8_t cls; bool clipped, grown; uint32_t first, count; };
static std::vector<BatchItem> gBatch;
static std::vector<OcclusionMath::ScreenVertex> gBatchVerts;

static IDirect3DQuery9* AcquireQuery(IDirect3DDevice9* device) {
	if (!gFreeQueries.empty()) { IDirect3DQuery9* q = gFreeQueries.back(); gFreeQueries.pop_back(); return q; }
	IDirect3DQuery9* q = nullptr;
	if (FAILED(device->CreateQuery(D3DQUERYTYPE_OCCLUSION, &q))) return nullptr;
	return q;
}

// Draws this frame's boxes, each inside its own query. Returns the objects (not lamps) drawn.
static int DrawBatch(IDirect3DDevice9* device) {
	const UINT n = (UINT)gBatch.size();
	OcclusionMath::ScreenVertex tri[36];
	int objects = 0;
	for (UINT k = 0; k < n; ++k) {
		const BatchItem& b = gBatch[k];
		Record& rec = *b.rec;
		if (!rec.query) rec.query = AcquireQuery(device);
		if (!rec.query) break;
		rec.query->Issue(D3DISSUE_BEGIN);
		for (uint32_t copy = 0; copy < (b.grown ? 2u : 1u); ++copy) {
			const uint32_t first = b.first + copy * b.count;
			if (b.clipped) {
				device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, b.count / 3, &gBatchVerts[first], sizeof(OcclusionMath::ScreenVertex));
			} else {
				OcclusionMath::ExpandBox(&gBatchVerts[first], tri);
				device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, 12, tri, sizeof(OcclusionMath::ScreenVertex));
			}
		}
		rec.query->Issue(D3DISSUE_END);
		rec.pending = true;
		rec.issued = gFrame;
		gPending.push_back(&rec);
		if (b.cls < 0) { gStats.lampsTested += 1; continue; }
		for (int i = 0; i < 3; ++i) { rec.tmn[i] = rec.mn[i]; rec.tmx[i] = rec.mx[i]; }
		++objects;
		if (b.cls == Scheduler::kCovered) gStats.issuedCovered += 1;
		else if (b.cls == Scheduler::kNew) gStats.issuedNew += 1;
		else gStats.issuedVisible += 1;
	}
	return objects;
}

static __declspec(noinline) void RunQueries(void* camera) {
	char* renderer = *(char**)Game::RendererPtr;
	if (!renderer) return;
	IDirect3DDevice9* device = *(IDirect3DDevice9**)(renderer + Game::R_Device);
	if (!device) return;
	if (Game::At<bool>(renderer, Game::R_DeviceLost)) { ReleaseAll(); return; }

	if (!gLoggedFirst) {
		gLoggedFirst = true;
		gQueriesSupported = SUCCEEDED(device->CreateQuery(D3DQUERYTYPE_OCCLUSION, nullptr));
		gDepthGrows = OcclusionMath::DepthGrowsWithDistance(&Game::At<float>(renderer, Game::R_D3DProj));
		Log("First frame: occlusion queries %s, depth test %s", gQueriesSupported ? "supported" : "NOT supported",
			gDepthGrows ? "LESSEQUAL (standard depth)" : "GREATEREQUAL (reversed depth)");
	}
	if (!gQueriesSupported) return;

	// 1. Answers of earlier frames, oldest first. The card answers in the order the queries were issued, so after the
	// first one that is not ready yet the rest wait for the next frame without being asked.
	LARGE_INTEGER t0 = {}, t1 = {};
	if (kDevTools) QueryPerformanceCounter(&t0);
	size_t kept = 0;
	bool waiting = false;
	for (size_t k = 0; k < gPending.size(); ++k) {
		Record& rec = *gPending[k];
		if (!rec.pending) continue;   // reset meanwhile (another object at that address, or a lamp that moved)
		if (waiting) { gPending[kept++] = &rec; gStats.pollsSkipped += 1; continue; }
		DWORD pixels = 0;
		const HRESULT hr = rec.query->GetData(&pixels, sizeof(pixels), 0);
		if (hr == S_OK) {
			rec.pending = false;
			rec.answered = true;
			rec.answerFrame = rec.issued;
			for (int i = 0; i < 3; ++i) { rec.amn[i] = rec.tmn[i]; rec.amx[i] = rec.tmx[i]; }
			rec.pixels = pixels;
			if (pixels) {
				if (!rec.issuedGrown) rec.sawPixels = true;   // the flicker guard counts only real (ungrown) sightings
				// Pixels from a grown box: maybe only the margin. Drawn now, tested next frame (see the header).
				if (rec.issuedGrown && (rec.zeroStreak > 0 || rec.afterGrown)) {
					if (!rec.afterGrown) rec.streakBeforeGrown = rec.zeroStreak;   // keep the first one through a run of them
					rec.afterGrown = true;
					gStats.revealShown += 1;
				} else rec.afterGrown = false;
				rec.zeroStreak = 0;
			} else if (rec.afterGrown) {
				rec.zeroStreak = (uint8_t)min(rec.streakBeforeGrown + 1, 255);   // covered after all: as before
				rec.afterGrown = false;
				gStats.revealRestored += 1;
			} else {
				rec.zeroStreak = (uint8_t)min(rec.zeroStreak + 1, 255);
			}
			gStats.answered += 1;
			gStats.ageSum += gFrame - rec.issued;
			if (!pixels) gStats.zeroAnswers += 1;
		} else if (hr == S_FALSE) {
			gStats.notReady += 1;
			gPending[kept++] = &rec;
			waiting = true;
		} else {
			gStats.failed += 1;
			if (hr == D3DERR_DEVICELOST) { ReleaseAll(); return; }   // clears gPending: stop here
			rec.pending = false;
			rec.query->Release();   // never reused: after a device reset it may be dead
			rec.query = nullptr;
		}
	}
	gPending.resize(kept);
	if (kDevTools) {
		QueryPerformanceCounter(&t1);
		gStats.pollUs += (double)(t1.QuadPart - t0.QuadPart) * 1e6 / (double)gQpcFreq.QuadPart;
	}

	// 2. This frame's queries, only when the renderer's camera is the main camera and a depth buffer is bound.
	const float* posAdjust = (const float*)Game::PosAdjust;
	const D3DMATRIX& view = Game::At<D3DMATRIX>(renderer, Game::R_D3DView);
	const D3DMATRIX& proj = Game::At<D3DMATRIX>(renderer, Game::R_D3DProj);
	const D3DMATRIX& invView = Game::At<D3DMATRIX>(renderer, Game::R_InvView);
	const float* camPos = &Game::At<float>(camera, Game::Ni_WorldTranslate);
	const float ex = posAdjust[0] + invView._41 - camPos[0], ey = posAdjust[1] + invView._42 - camPos[1],
		ez = posAdjust[2] + invView._43 - camPos[2];
	bool canIssue = ex * ex + ey * ey + ez * ez < 4.0f;
	if (!canIssue) gStats.camMismatch += 1;
	IDirect3DSurface9* depth = nullptr;
	if (canIssue && (FAILED(device->GetDepthStencilSurface(&depth)) || !depth)) { canIssue = false; gStats.noDepth += 1; }
	if (depth) depth->Release();

	if (canIssue && !gCandidates.empty()) {
		gDepthGrows = OcclusionMath::DepthGrowsWithDistance(&proj._11);
		// Boxes are only tested when they can be drawn: an undrawn query would answer 0 pixels and hide its object.
		if (!gStates.Enter(device, gDepthGrows)) { gStats.alphaTestFrames += 1; canIssue = false; }
		else if (gStates.alphaOn) gStats.alphaTestedFrames += 1;
	}
	if (canIssue && !gCandidates.empty()) {
		// Who is tested this frame, in what order (Scheduler.h).
		static std::vector<Scheduler::Item> order;
		order.clear();
		for (uint32_t i = 0; i < (uint32_t)gCandidates.size(); ++i) {
			const Record& rec = *gCandidates[i].rec;
			if (rec.pending) continue;
			const uint32_t since = gFrame - rec.issued;
			const Scheduler::Class cls = rec.afterGrown ? Scheduler::kCovered :
				Scheduler::Classify(rec.answered, rec.zeroStreak, since, (uint32_t)gSet.visibleRetest);
			if (cls == Scheduler::kNotDue) { gStats.notDue += 1; continue; }
			order.push_back({ (uint8_t)cls, since, i });
		}
		// The order only matters when not everyone fits the budget (Scheduler.h).
		// Over budget, only which ones are tested matters, not their order: pick the most urgent iMaxQueriesPerFrame.
		const size_t top = (size_t)gSet.maxQueries;
		if (order.size() > top) { Scheduler::SelectTop(order, top); gStats.sorted += 1; }
		LARGE_INTEGER t2 = {}, t3 = {}, t4 = {};
		if (kDevTools) {
			QueryPerformanceCounter(&t2);
			gStats.planUs += (double)(t2.QuadPart - t1.QuadPart) * 1e6 / (double)gQpcFreq.QuadPart;
		}

		D3DVIEWPORT9 vp = {};
		device->GetViewport(&vp);
		OcclusionMath::ScreenVertex screen[36];
		int issued = 0;

		// This frame's boxes, projected into the batch: lamps first (few, and each one decides a whole lamp's passes),
		// then objects in the scheduler's order up to the budget. Drawn together below.
		gBatch.clear();
		gBatchVerts.clear();
		// How far this frame's camera move can slide an occluder's edge (see the header); the boxes of things last seen
		// covered grow by that much, so they show pixels the frame before they come out.
		float grow = 0.0f;
		if (gRevealOn && gSet.revealDepth > 0.0f && gFrame > 1) {
			const float* last = gCamPos[(gFrame - 1) % kRing];
			const float dx = gNowPos[0] - last[0], dy = gNowPos[1] - last[1], dz = gNowPos[2] - last[2];
			const float move = std::sqrt(dx * dx + dy * dy + dz * dz);
			if (move >= kRevealMinMove)
				grow = OcclusionMath::RevealPixels((float)vp.Width * 0.5f, proj._11, move, gSet.revealDepth, (float)vp.Width * 0.25f);
			if (grow > 0.0f) {
				gStats.revealFrames += 1;
				gStats.revealPx += grow;
				if (grow > gStats.revealMaxPx) gStats.revealMaxPx = grow;
			}
		}
		// Boxes reaching behind the camera or far past a screen edge are cut to what can be drawn (OcclusionMath::
		// ProjectCornersClipped); a box with nothing in front of the camera is not tested.
		// Padding against TAA/DLSS jitter (see the header): world units per pixel of padding at one unit of distance.
		const float focal = min(std::fabs(proj._11) * (float)vp.Width, std::fabs(proj._22) * (float)vp.Height) * 0.5f;
		auto add = [&](Record& rec, const float (*box)[3], int8_t cls) {
			float padded[8][3];
			const float (*corners)[3] = box;
			if (gSet.screenPad > 0.0f) {
				OcclusionMath::PadCorners(box, gNowPos, gSet.screenPad, focal, padded);
				corners = padded;
			}
			const size_t at = gBatchVerts.size();
			gBatchVerts.resize(at + OcclusionMath::kMaxClippedVertices);
			bool plain = true;
			const uint32_t count = (uint32_t)OcclusionMath::ProjectBoxForTest(corners, posAdjust, &view._11, &proj._11,
				(float)vp.X, (float)vp.Y, (float)vp.Width, (float)vp.Height, vp.MinZ, vp.MaxZ, 0xFFFFFFFF, &gBatchVerts[at], plain);
			gBatchVerts.resize(at + count);
			if (!count) return false;
			if (!plain) gStats.clippedBoxes += 1;
			rec.issuedGrown = grow > 0.0f && rec.answered && (rec.zeroStreak > 0 || rec.afterGrown);
			if (rec.issuedGrown) {   // a grown copy after the original; both are drawn
				gBatchVerts.resize(at + 2 * count);
				std::copy(gBatchVerts.begin() + at, gBatchVerts.begin() + at + count, gBatchVerts.begin() + at + count);
				if (plain) OcclusionMath::GrowOnScreen(&gBatchVerts[at + count], grow);
				else OcclusionMath::GrowOnScreenN(&gBatchVerts[at + count], (int)count, grow);
				gStats.revealGrown += 1;
			}
			gBatch.push_back({ &rec, cls, !plain, rec.issuedGrown, (uint32_t)at, count });
			return true;
		};
		for (Lamp* lamp : gLampCandidates) {
			Record& rec = lamp->rec;
			if (rec.pending || lamp->nearCamera) continue;
			// A lamp whose reach was seen is tested again only every iVisibleRetestFrames frames (it can only stay lit
			// a little longer); hidden and new ones every frame, so a hidden lamp comes back on at once.
			if (!rec.afterGrown && Scheduler::Classify(rec.answered, rec.zeroStreak, gFrame - rec.issued,
				(uint32_t)gSet.visibleRetest) == Scheduler::kNotDue) { gStats.lampsWaiting += 1; continue; }
			float corners[8][3];
			OcclusionMath::AxisCorners(rec.mn, rec.mx, corners);
			add(rec, corners, -1);
		}
		for (size_t k = 0; k < order.size(); ++k) {
			if (issued >= gSet.maxQueries) { gStats.budgetSkips += 1; continue; }
			// Budget left after the most urgent ones (some reached behind the camera): the next ones in full order, as
			// a full sort would have given them.
			if (k == top) std::sort(order.begin() + k, order.end(), Scheduler::Before);
			const Scheduler::Item& item = order[k];
			Record& rec = *gCandidates[item.index].rec;
			if (!add(rec, rec.corner, (int8_t)item.cls)) { rec.issued = gFrame; gStats.behindCamera += 1; continue; }   // drawn
			++issued;
		}
		if (kDevTools) {
			QueryPerformanceCounter(&t3);
			gStats.prepUs += (double)(t3.QuadPart - t2.QuadPart) * 1e6 / (double)gQpcFreq.QuadPart;
		}
		gStats.issued += DrawBatch(device);
		if (kDevTools) {
			QueryPerformanceCounter(&t4);
			gStats.drawUs += (double)(t4.QuadPart - t3.QuadPart) * 1e6 / (double)gQpcFreq.QuadPart;
		}

		if (kDevTools && gSet.debugBoxes) {
			gStates.Set(0, 0xF);   // colour into the first target only
			for (const Candidate& c : gCandidates) {
				const Record& rec = *c.rec;
				if (!rec.answered) continue;
				gStates.Set(4, c.wouldHide ? D3DZB_FALSE : D3DZB_TRUE);
				// NPCs and creatures: magenta hidden, cyan drawn; everything else: red hidden, green drawn.
				const uint32_t colour = rec.actor ? (c.wouldHide ? 0xFFFF20FF : 0xFF20FFFF) : (c.wouldHide ? 0xFFFF2020 : 0xFF20FF20);
				if (OcclusionMath::ProjectCorners(rec.corner, posAdjust, &view._11, &proj._11, (float)vp.X, (float)vp.Y,
					(float)vp.Width, (float)vp.Height, vp.MinZ, vp.MaxZ, colour, screen))
					device->DrawPrimitiveUP(D3DPT_LINELIST, 18, screen, sizeof(OcclusionMath::ScreenVertex));
			}
		}
	}
	gStates.Leave();

	// 3. Forget objects not drawn for a while.
	if (gFrame % 64 == 0) {
		for (auto it = gRecords.begin(); it != gRecords.end();) {
			if (gFrame - it->second.lastSeen > 600 && !it->second.pending) {
				if (it->second.query) gFreeQueries.push_back(it->second.query);
				it = gRecords.erase(it);
			} else ++it;
		}
	}
	if (gFrame % 64 == 32) {
		for (auto it = gLamps.begin(); it != gLamps.end();) {
			if (gFrame - it->second.seenFrame > 600 && !it->second.overrideActive && !it->second.rec.pending) {
				if (it->second.rec.query) gFreeQueries.push_back(it->second.rec.query);
				it = gLamps.erase(it);
			} else ++it;
		}
	}
	gStats.records += (double)gRecords.size();
}

static void SafeRunQueries(void* camera) {
	__try { RunQueries(camera); }
	__except (EXCEPTION_EXECUTE_HANDLER) {
		gStates.Leave();
		OnFault("the query pass");
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Log block

static void LogBlock() {
	const double f = gStats.frames > 0 ? gStats.frames : 1;
	void* pc = *(void**)Game::PlayerPtr;
	float px = 0, py = 0, pz = 0;
	uint32_t cellID = 0;
	const char* cellName = nullptr;
	if (pc) {
		px = Game::At<float>(pc, Game::Ref_Position); py = Game::At<float>(pc, Game::Ref_Position + 4);
		pz = Game::At<float>(pc, Game::Ref_Position + 8);
		void* cell = Game::At<void*>(pc, Game::Ref_ParentCell);
		if (cell) { cellID = Game::At<uint32_t>(cell, Game::Form_ID); cellName = Game::At<const char*>(cell, Game::Cell_FullName); }
	}
	char name[64] = "";
	if (cellName && !IsBadStringPtrA(cellName, 63)) strncpy_s(name, cellName, _TRUNCATE);
	const double cand = gStats.candidates / f;
	Log("--- %.0f frames, player at (%.0f, %.0f, %.0f) in cell %08X \"%s\" | actors %s, oriented boxes %s, trees %s, doors/"
		"activators %s", gStats.frames, px, py, pz, cellID, name, gActorsOn ? "on" : "off", gOrientedOn ? "on" : "off",
		gTreesOn ? "on" : "off", gActivatorsOn ? "on" : "off");
	Log("  objects drawn by the main view (per frame): %.0f; not candidates: %.1f no reference, %.1f actors, %.1f doors/lights/"
		"activators/effects (when not tested themselves), %.1f distant LOD, %.1f imposters (bImposters=0), %.1f terminal screens, "
		"%.1f disabled/invisible, %.1f small, %.1f hidden by the game, %.1f near the camera", gStats.topFade / f,
		gStats.noRef / f, gStats.actors / f, gStats.kinds / f, gStats.lod / f, gStats.lodImposter / f, gStats.lodMenu / f,
		gStats.lodInvisible / f, gStats.smallObj / f, gStats.culledFlag / f, gStats.nearSkip / f);
	Log("  imposters (shown at any distance, %s): %.1f per frame drawn by the main view, %.1f tested (%.0f shapes), %.1f hidden "
		"(%.0f shapes); counted with the objects above and below", gSet.imposters ? "tested" : "not tested", gStats.impSeen / f,
		gStats.impCands / f, gStats.impGeoms / f, gStats.impHidden / f, gStats.impHiddenGeoms / f);
	if (gStats.topFade == 0)
		Log("  Warning: no object reached the BSFadeNode hook in this block (another plugin replaced that vtable slot later?)");
	Log("  hiding %s: %.1f objects = %.0f shapes not drawn per frame | frame time: %.2f ms with hiding on (%.0f frames), %.2f ms "
		"with it off (%.0f frames)", gCullingOn ? "ON" : "OFF", gStats.hidden / f, gStats.hiddenGeoms / f,
		gStats.onFrames > 0 ? gStats.onMs / gStats.onFrames : 0.0, gStats.onFrames,
		gStats.offFrames > 0 ? gStats.offMs / gStats.offFrames : 0.0, gStats.offFrames);
	auto logMoving = [&](const char* what, bool on, const Stats::Moving& m) {
		Log("  %s (%s): %.1f per frame drawn by the main view, %.1f with nothing to draw, %.1f near the camera, %.1f tested (%.0f "
			"shapes) | covered %.1f: hidden %.1f (%.0f shapes), moved out of the tested box %.2f, camera guard %.1f, answer too old "
			"%.2f", what, on ? "on" : "off", m.seen / f, m.noShapes / f, m.nearCam / f, m.cands / f, m.geoms / f, m.covered / f,
			m.hidden / f, m.hiddenGeoms / f, m.moved / f, m.guard / f, m.old / f);
	};
	logMoving("actors", gActorsOn, gStats.actor);
	logMoving("doors, activators, terminals", gActivatorsOn, gStats.door);
	Log("  land (%s): %.1f multibound nodes per frame drawn by the main view, %.1f land quadrants, %.1f near the camera, %.1f "
		"tested | covered %.1f: hidden %.1f, camera guard / answer too old %.1f", gLandOn ? "on" : "off", gStats.multiBoundSeen / f,
		gStats.landQuads / f, gStats.landNear / f, gStats.landCands / f, gStats.landCovered / f, gStats.landHidden / f,
		gStats.landGuard / f);
	Log("  distant terrain LOD (%s): %.1f chunks per frame drawn by the main view, %.1f near the camera, %.1f tested | covered "
		"%.1f: hidden %.1f, camera guard / answer too old %.1f", gSet.lodTerrain && gLandOn ? "on" : "off", gStats.lodSeen / f,
		gStats.lodNear / f, gStats.lodCands / f, gStats.lodCovered / f, gStats.lodHidden / f, gStats.lodGuard / f);
	Log("  grass (%s): %.1f groups per frame drawn by the main view, %.1f near the camera, %.1f tested | covered %.1f: hidden "
		"%.1f, camera guard / answer too old %.1f | land, LOD and grass nodes outside the view %.1f", gGrassOn ? "on" : "off",
		gStats.grassSeen / f, gStats.grassNear / f, gStats.grassCands / f, gStats.grassCovered / f, gStats.grassHidden / f,
		gStats.grassGuard / f, gStats.mbOutside / f);
	{
		auto per = [&](volatile LONG64* v, int i) { return (double)v[i] / f; };
		Log("  actor bones (%s, every %d frames beyond %.0f units), per frame: updated %.1f drawn / %.1f hidden / %.1f outside "
			"the view, left for later %.1f hidden + %.1f outside", gAnimThrottleOn && gSet.animInterval > 1 ? "throttled" :
			"every frame", gSet.animInterval, gSet.animNearDistance, per(gBonesDone, kDrawn), per(gBonesDone, kHidden),
			per(gBonesDone, kOutside), per(gBonesSkipped, kHidden), per(gBonesSkipped, kOutside));
		for (int c = 0; c < kSeenClasses; ++c) {
			InterlockedExchange64(&gBonesDone[c], 0); InterlockedExchange64(&gBonesSkipped[c], 0);
		}
	}
	Log("  flicker guard: %.0f objects newly found hiding their own box in this block, %.1f such objects per frame left drawn",
		gStats.unstableMarked, gStats.unstableSkipped / f);
	Log("  trees (SpeedTree, tree culling %s): %.1f per frame drawn by the main view, %.1f tested (%.0f shapes), %.1f hidden "
		"(%.0f shapes); counted with the objects above and below", gTreesOn ? "on" : "off", gStats.treeSeen / f, gStats.treeCands / f,
		gStats.treeGeoms / f, gStats.treeHidden / f, gStats.treeHiddenGeoms / f);
	Log("  lamps lit in the main view: %.1f per frame (lighting %.0f shapes); tested %.1f (%.1f visible ones waiting their turn), "
		"near the camera %.1f; reach fully hidden %.1f = %.0f lit shapes (%.1f%%) | switched off %s: %.2f per frame newly, shapes "
		"re-marked %.2f", gStats.lampsOn / f, gStats.lampShapes / f, gStats.lampsTested / f, gStats.lampsWaiting / f,
		gStats.lampsNear / f, gStats.lampsCovered / f, gStats.lampShapesCovered / f,
		gStats.lampShapes > 0 ? 100.0 * gStats.lampShapesCovered / gStats.lampShapes : 0.0, gSet.lampCulling ? "on" : "off (measuring)",
		gStats.lampsOff / f, gStats.lampFlags / f);
	Log("  candidates: %.1f per frame (%.0f shapes); covered %.1f (%.1f%%) = %.0f shapes (%.1f%% of candidate shapes)",
		cand, gStats.candGeoms / f, gStats.wouldHide / f, cand > 0 ? 100.0 * gStats.wouldHide / gStats.candidates : 0.0,
		gStats.hideGeoms / f, gStats.candGeoms > 0 ? 100.0 * gStats.hideGeoms / gStats.candGeoms : 0.0);
	Log("  covered but not used: %.1f camera guard, %.1f answer too old; %.1f with no answer yet", gStats.guardBlocked / f,
		gStats.tooOld / f, gStats.noAnswer / f);
	Log("  boxes built in this block: %.0f (%.0f measured again with the vertex budget spent); %.0f oriented, %.0f tighter along "
		"the world axes, %.0f animated (old box kept); shapes measured from their vertices %.0f, from bound spheres %.0f (vertices "
		"freed after upload, skinned, particles), odd data %.0f | average box volume %.0f%% of the old boxes",
		gStats.boxesBuilt, gStats.boxesPartial, gStats.boxesOriented, gStats.boxesAxisTighter, gStats.boxesAnimated,
		gStats.vertexShapes, gStats.sphereShapes, gStats.oddShapes,
		gStats.boxesBuilt > 0 ? 100.0 * gStats.volumeRatio / gStats.boxesBuilt : 100.0);
	Log("  queries per frame: %.1f issued (%.1f covered, %.1f new, %.1f visible; %.1f visible waiting their turn), %.1f answered "
		"(%.1f zero pixels), average age %.2f frames, %.1f not ready, %.2f failed, %.1f over budget | records %.0f",
		gStats.issued / f, gStats.issuedCovered / f, gStats.issuedNew / f, gStats.issuedVisible / f, gStats.notDue / f,
		gStats.answered / f, gStats.zeroAnswers / f,
		gStats.answered > 0 ? gStats.ageSum / gStats.answered : 0.0, gStats.notReady / f, gStats.failed / f, gStats.budgetSkips / f,
		gStats.records / f);
	Log("  growing boxes while moving (%s, fRevealDepth %.0f): camera moving in %.0f%% of frames, boxes grown by %.0f px on "
		"average (most %.0f px), %.1f covered boxes grown per frame | grown boxes that showed pixels %.2f per frame, of those "
		"covered again the next frame %.2f", gRevealOn ? "on" : "off", gSet.revealDepth, 100.0 * gStats.revealFrames / f,
		gStats.revealFrames > 0 ? gStats.revealPx / gStats.revealFrames : 0.0, gStats.revealMaxPx, gStats.revealGrown / f,
		gStats.revealShown / f, gStats.revealRestored / f);
	Log("  cost per frame: %.0f us query pass (CPU) = %.0f reading answers (%.1f left for the next frame unasked) + %.0f "
		"planning (over budget in %.0f%% of frames) + %.0f preparing boxes + %.0f drawing the tests | frames skipped: %.0f camera "
		"mismatch, %.0f "
		"no depth buffer, %.0f alpha test that would cut the boxes | tested with alpha testing on (full-alpha boxes) %.0f frames | "
		"boxes cut at the camera or screen edge %.1f, with nothing in front of the camera %.1f per frame | identity resets %.0f",
		gStats.queryUs / f, gStats.pollUs / f, gStats.pollsSkipped / f, gStats.planUs / f, 100.0 * gStats.sorted / f,
		gStats.prepUs / f, gStats.drawUs / f,
		gStats.camMismatch, gStats.noDepth, gStats.alphaTestFrames, gStats.alphaTestedFrames,
		gStats.clippedBoxes / f, gStats.behindCamera / f, gStats.identityResets);
	gStats = Stats{};
}

// ---------------------------------------------------------------------------------------------------------------
// Hooks

// Lamp hysteresis. A lamp whose reach is only just visible (a sliver at a doorway, a corner) flips between 0 and a few
// pixels as TAA jitters the view by a fraction of a pixel each frame; every flip relights the shapes it touches, which
// shows as flickering lights (Vault 21: 1-11 lamps switched each frame with the camera still). So a lamp is switched
// off only after kLampOffAnswers 0-pixel answers in a row, and once it comes back on it stays on for kLampHoldFrames.
constexpr uint8_t kLampOffAnswers = 6;
constexpr uint32_t kLampHoldFrames = 45;

// Marks every shape the lamp lights to rebuild its lamp list (as TestFrustumCull does when a lamp turns on or off).
static void MarkLampShapes(void* light) {
	struct Item { Item* next; Item* prev; void* element; };
	const Item* item = Game::At<const Item*>(light, Game::SSL_Geometries);
	for (int n = 0; item && n < 100000; ++n, item = item->next) {
		void* geo = item->element;
		void* shade = geo ? Game::At<void*>(geo, Game::Geo_ShadeProperty) : nullptr;
		if (!shade) continue;
		const int type = Game::At<int>(shade, Game::Shade_Type);
		if (type >= 1 && type <= 12) Game::At<bool>(shade, Game::Shade_LightListChanged) = true;
	}
	gStats.lampFlags += 1;
}

static __declspec(noinline) void LampNote(void* light, void* culler) {
	if (!Game::At<bool>(light, Game::SSL_PointLight)) return;
	void* niLight = Game::At<void*>(light, Game::SSL_Light);
	if (!niLight) return;
	const float radius = Game::At<float>(niLight, Game::Light_SpecR);
	if (!(radius > 0.0f) || radius > 100000.0f) return;
	void* camera = Game::At<void*>(culler, Game::Culler_Camera);
	if (!camera) return;
	const float* camPos = &Game::At<float>(camera, Game::Ni_WorldTranslate);
	const float* camRot = &Game::At<float>(camera, Game::Ni_WorldRotate);
	uint16_t& cull = Game::At<uint16_t>(light, Game::SSL_FrustumCull);

	static uint32_t listFrame = 0;
	if (listFrame != gFrame) { gLampCandidates.clear(); listFrame = gFrame; }   // a new frame's list, even if the last query pass did not run
	Lamp& lamp = gLamps[light];
	if (lamp.seenFrame != gFrame) {   // first main-view test this frame: refresh the box, decide once
		const float* c = &Game::At<float>(niLight, Game::Ni_WorldTranslate);
		const float reach = radius * 1.05f + 32.0f;
		float mn[3], mx[3];
		for (int i = 0; i < 3; ++i) { mn[i] = c[i] - reach; mx[i] = c[i] + reach; }
		Record& rec = lamp.rec;
		bool moved = lamp.light != niLight;
		for (int i = 0; i < 3 && !moved; ++i) moved = std::fabs(rec.mn[i] - mn[i]) > 8.0f || std::fabs(rec.mx[i] - mx[i]) > 8.0f;
		if (moved) {   // another lamp at a reused address, or it moved: old answers are not about this reach
			if (rec.pending && rec.query) { rec.query->Release(); rec.query = nullptr; }
			rec.pending = false; rec.answered = false; rec.zeroStreak = 0; rec.afterGrown = false;
			lamp.light = niLight;
		}
		for (int i = 0; i < 3; ++i) { rec.mn[i] = mn[i]; rec.mx[i] = mx[i]; }
		lamp.seenFrame = gFrame;
		lamp.candidate = cull != 255;   // lit in the main view by the game (and NVR)
		lamp.nearCamera = OcclusionMath::DistanceToBox(camPos, mn, mx) < gSet.nearDistance;
		lamp.decision = false;
		if (lamp.candidate) {
			const double shapes = (double)Game::At<uint32_t>(light, Game::SSL_Geometries + 8);
			gStats.lampsOn += 1;
			gStats.lampShapes += shapes;
			gLampCandidates.push_back(&lamp);
			if (lamp.nearCamera) gStats.lampsNear += 1;
			else if (rec.answered && rec.zeroStreak >= kLampOffAnswers && gFrame - lamp.onSince >= kLampHoldFrames) {
				bool tooOld;
				if (camera == gMainCamera ? AnswerUsable(rec, tooOld) : AnswerUsableAt(rec, tooOld, camPos, camRot)) {
					lamp.decision = true;
					gStats.lampsCovered += 1;
					gStats.lampShapesCovered += shapes;
				}
			}
		}
	}

	const bool apply = gSet.lampCulling && gCullingOn && lamp.decision && cull != 255;
	if (apply) {
		lamp.savedCull = cull;
		cull = 255;
		lamp.overrideActive = true;
		if (!lamp.hiddenApplied) gStats.lampsOff += 1;
	}
	if (apply != lamp.hiddenApplied) {
		MarkLampShapes(light);
		if (!apply) lamp.onSince = gFrame;
		lamp.hiddenApplied = apply;
	}
}

static void SafeLampNote(void* light, void* culler) {
	__try { LampNote(light, culler); }
	__except (EXCEPTION_EXECUTE_HANDLER) { OnFault("the lamp test"); }
}

typedef void(__thiscall* LampTest_t)(void*, void*);
static LampTest_t OrigLampTest = nullptr;

// The governor switched culling off while this lamp was switched off: its shapes build their lamp lists with it again.
static __declspec(noinline) void SafeLampRelease(void* light, Lamp& lamp) {
	__try {
		MarkLampShapes(light);
		lamp.hiddenApplied = false;
		lamp.onSince = gFrame;
	}
	__except (EXCEPTION_EXECUTE_HANDLER) { OnFault("the lamp release"); }
}

static void __fastcall LampTestHook(void* light, void*, void* culler) {
	// Put back what the game and NVR left before we switched the lamp off, so their own bookkeeping sees its value.
	const bool mainThread = GetCurrentThreadId() == gMainThread;
	if (mainThread && !gLamps.empty()) {
		auto it = gLamps.find(light);
		if (it != gLamps.end() && it->second.overrideActive) {
			Game::At<uint16_t>(light, Game::SSL_FrustumCull) = it->second.savedCull;
			it->second.overrideActive = false;
		}
		if (gGovOff && it != gLamps.end() && it->second.hiddenApplied) SafeLampRelease(light, it->second);
	}
	OrigLampTest(light, culler);
	if (mainThread && gSet.enabled && !gFaulted && !gGovOff && culler && culler == gMainCuller)
		SafeLampNote(light, culler);
}

typedef void(__cdecl* Accumulate_t)(void*, void*, void*);
static Accumulate_t OrigAccumulate = nullptr;
typedef void(__cdecl* Opaque_t)(void*, void*);
static Opaque_t OrigOpaque = nullptr;
typedef void(__thiscall* OnVisible_t)(void*, void*);
static OnVisible_t OrigFadeOnVisible = nullptr;
static OnVisible_t OrigTreeOnVisible = nullptr;
static OnVisible_t OrigMultiBoundOnVisible = nullptr;

static void __cdecl AccumulateHook(void* camera, void* scene, void* culler) {
	const bool active = gSet.enabled && !gFaulted && camera && GetCurrentThreadId() == gMainThread;
	if (active) {
		gCandidates.clear();
		const float* p = &Game::At<float>(camera, Game::Ni_WorldTranslate);
		const float* r = &Game::At<float>(camera, Game::Ni_WorldRotate);
		for (int i = 0; i < 3; ++i) gNowPos[i] = p[i];
		for (int i = 0; i < 9; ++i) gNowRot[i] = r[i];
		gMainCuller = culler;
		gMainCamera = camera;
		gVertexBudget = kVertexBudget;
		if (!gGovOff) ComputeGuard();
		gFadeDepth = 0;
		gInMain = !gGovOff;
	}
	OrigAccumulate(camera, scene, culler);
	gInMain = false;
}

static bool TimedCollect(void* node, bool tree) {
	if (!ProfCpu) return SafeCollect(node, tree);
	LARGE_INTEGER a, b;
	QueryPerformanceCounter(&a);
	const bool hide = SafeCollect(node, tree);
	QueryPerformanceCounter(&b);
	gHookTicks += b.QuadPart - a.QuadPart;
	return hide;
}

static void __fastcall FadeOnVisibleHook(void* node, void*, void* culler) {
	if (gInMain && culler == gMainCuller && GetCurrentThreadId() == gMainThread) {
		if (gFadeDepth == 0 && TimedCollect(node, false) && gCullingOn && !gFaulted) return;   // proven covered: not drawn
		++gFadeDepth;
		OrigFadeOnVisible(node, culler);
		--gFadeDepth;
		return;
	}
	OrigFadeOnVisible(node, culler);
}

static void __fastcall TreeOnVisibleHook(void* node, void*, void* culler) {
	if (gInMain && culler == gMainCuller && GetCurrentThreadId() == gMainThread) {
		if (gFadeDepth == 0 && TimedCollect(node, true) && gCullingOn && !gFaulted) return;   // proven covered: not drawn
		++gFadeDepth;
		OrigTreeOnVisible(node, culler);
		--gFadeDepth;
		return;
	}
	OrigTreeOnVisible(node, culler);
}

static void __fastcall MultiBoundOnVisibleHook(void* node, void*, void* culler) {
	if (gInMain && culler == gMainCuller && GetCurrentThreadId() == gMainThread && gFadeDepth == 0 &&
		SafeCollectMultiBound(node, culler) && gCullingOn && !gFaulted)
		return;   // proven covered: the land square, terrain chunk or grass group is not drawn
	OrigMultiBoundOnVisible(node, culler);
}

static unsigned gOpaqueCalls = 0;

static void __cdecl OpaqueHook(void* camera, void* accumulator) {
	OrigOpaque(camera, accumulator);
	if (!gSet.enabled || gFaulted) return;
	if (++gOpaqueCalls == 600 && gFrame == 1)
		Log("Warning: 600 main opaque passes and none followed the hooked main accumulate (multithreaded rendering on, or "
			"the camera differs): nothing is measured");
	if (!camera || camera != gMainCamera || GetCurrentThreadId() != gMainThread) return;
	LARGE_INTEGER start;
	QueryPerformanceCounter(&start);

	// Frame time between main views, credited to the state the frame was drawn in (pauses and loads left out).
	static LARGE_INTEGER last = {};
	const double frameMs = last.QuadPart ? (double)(start.QuadPart - last.QuadPart) * 1000.0 / (double)gQpcFreq.QuadPart : -1.0;
	if (kDevTools && last.QuadPart && !gGovOff) {
		const double ms = frameMs;
		if (ms > 0.0 && ms < 250.0) {
			if (gCullingOn) { gStats.onMs += ms; gStats.onFrames += 1; }
			else { gStats.offMs += ms; gStats.offFrames += 1; }
		}
	}
	last = start;

	// The on/off key (not while a menu or the console takes the keyboard).
	void* controls = *(void**)Game::ControlsPtr;
	if (gSet.toggleKey && controls && !Game::IsInMenuMode() &&
		Game::GetKeyboardButton(controls, gSet.toggleKey, Game::KeyPressed)) {
		gCullingOn = !gCullingOn;
		gToggleMessage = true;
		Log("[frame %u] hiding switched %s with the key", gFrame, gCullingOn ? "ON" : "OFF");
	}
	if (kDevTools && gSet.compareKey && controls && !Game::IsInMenuMode() &&
		Game::GetKeyboardButton(controls, gSet.compareKey, Game::KeyPressed)) {
		if (gStats.frames > 0) LogBlock();   // the numbers so far belong to the old mode
		// One feature at a time against the INI's settings: as set -> land flipped -> grass flipped -> bone throttle
		// flipped -> as set.
		gCompareMode = (gCompareMode + 1) % 4;
		gLandOn = gSet.landCulling != (gCompareMode == 1);
		gGrassOn = gSet.grassCulling != (gCompareMode == 2);
		gAnimThrottleOn = gSet.animThrottle != (gCompareMode == 3);
		gCompareMessage = true;
		Log("[frame %u] compare key: land %s, grass %s, actor bone throttle %s", gFrame, gLandOn ? "ON" : "OFF",
			gGrassOn ? "ON" : "OFF", gAnimThrottleOn ? "ON" : "OFF");
	}
	IDirect3DDevice9* profDevice = nullptr;
	if (GpuItemBegin) {	// GPU profiler world breakdown (reused by the bridge, no-op when off)
		char* r = *(char**)Game::RendererPtr;
		if (r) profDevice = *(IDirect3DDevice9**)(r + Game::R_Device);
		if (profDevice) GpuItemBegin(profDevice, "Occlusion queries");
	}
	if (!gGovOff) SafeRunQueries(camera);
	if (profDevice) GpuItemEnd(profDevice);
	if (ProfCount) {
		static double hiddenBefore = 0;
		const double hidden = gStats.hiddenGeoms - hiddenBefore;
		hiddenBefore = gStats.hiddenGeoms;
		if (hidden > 0) ProfCount("Occlusion: hidden shapes", (unsigned)hidden);
		if (gGovOff) ProfCount("Occlusion: governor off", 1);
	}
	if (ProfCpu && gHookTicks) {
		LARGE_INTEGER now;
		QueryPerformanceCounter(&now);
		ProfCpu("Occlusion: visible hooks", now.QuadPart - gHookTicks);
		gHookTicks = 0;
	}
	if (kDevTools) gStats.queryUs += MicrosSince(start);
	gCandidates.clear();
	gLampCandidates.clear();
	gMainCamera = nullptr;   // one query pass per main accumulate

	const int slot = gFrame % kRing;
	for (int i = 0; i < 3; ++i) gCamPos[slot][i] = gNowPos[i];
	for (int i = 0; i < 9; ++i) gCamRot[slot][i] = gNowRot[i];
	++gFrame;
	if (gFrame % 600 == 0) { gSeenActors.Prune(gFrame); }
	// The governor's choice is for the next frame.
	if (gSet.governor && gCullingOn && !gFaulted) {
		char line[256];
		if (gGovernor.Step("occlusion", Game::IsInMenuMode() ? -1.0 : frameMs, line, sizeof(line))) Log("%s", line);
	}
	else gGovernor.Stop();
	gGovOff = gGovernor.off;
#ifdef NVR_DEV
	static unsigned diag = 0;
	if (gSet.governor && ++diag >= 600) {
		diag = 0;
		char state[256];
		gGovernor.Describe(state, sizeof(state));
		Log("[GovDiag] occlusion: setting %d cullingOn %d faulted %d menu %d | %s", (int)gSet.governor, (int)gCullingOn, (int)gFaulted,
			(int)Game::IsInMenuMode(), state);
	}
#endif
	gStats.frames += 1;
	if (gStats.frames >= gSet.logInterval) {
		if (kDevTools) LogBlock();
		else gStats = Stats{};   // release builds keep no numbers
	}
	if (gCompareMessage) {
		gCompareMessage = false;
		static char message[160];
		static const char* const kWhat[4] = { "as set in the INI", "land switched", "grass switched", "throttles switched" };
		snprintf(message, sizeof(message), "Occlusion culling (%s): land %s, grass %s, bones %s", kWhat[gCompareMode],
			gLandOn ? "ON" : "OFF", gGrassOn ? "ON" : "OFF", gAnimThrottleOn ? "throttled" : "every frame");
		Game::ShowMessage(message, 0, nullptr, nullptr, 2.0f, true);
	}
	if (gToggleMessage) {
		gToggleMessage = false;
		Game::ShowMessage(gCullingOn ? "Occlusion culling: ON" : "Occlusion culling: OFF (measuring only)", 0, nullptr, nullptr,
			2.0f, true);
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Throttle: actor bones (AnimThrottle). What the main view did not draw (hidden by us, or not reached in the last two
// frames) and is not near the camera is brought up to date only every AnimInterval frames, each owner on its own turn (its address picks the frame).

static bool FartherThan(const float* p, float distance) {
	const float dx = p[0] - gNowPos[0], dy = p[1] - gNowPos[1], dz = p[2] - gNowPos[2];
	return dx * dx + dy * dy + dz * dz >= distance * distance;
}

static bool NotItsTurn(const void* owner, uint32_t now, int interval) {
	return (now + (uint32_t)((uintptr_t)owner >> 4)) % (uint32_t)interval != 0;
}

typedef char(__thiscall* QueuedScenegraph_t)(void*);
typedef void(__thiscall* SetDelayUpdateScenegraph_t)(void*, bool);

// A skipped actor gets the engine's "update queued" flag cleared, as a done update would, so the next frame queues it
// again normally. Animations, AI and movement still run every frame; only the bone positions wait.
static char __fastcall QueuedScenegraphHook(void* animation, void*) {
	void* actor = Game::At<void*>(animation, Game::Anim_Actor);
	const bool throttle = gAnimThrottleOn && gCullingOn && !gGovOff && !gFaulted && gSet.animInterval > 1;
	if (!actor || actor == *(void**)Game::PlayerPtr || !(throttle || kDevTools))
		return ((QueuedScenegraph_t)Game::Fn_QueuedScenegraph)(animation);
	const uint32_t now = gFrame;
	const SeenClass c = gSeenActors.Classify(actor, actor, now);
	if (throttle && c != kDrawn && NotItsTurn(actor, now, gSet.animInterval) &&
		FartherThan(&Game::At<float>(actor, Game::Ref_Position), gSet.animNearDistance)) {
		if (kDevTools) InterlockedIncrement64(&gBonesSkipped[c]);
		((SetDelayUpdateScenegraph_t)Game::Fn_SetDelayUpdateScenegraph)(animation, false);
		return 0;
	}
	const char updated = ((QueuedScenegraph_t)Game::Fn_QueuedScenegraph)(animation);
	if (kDevTools && updated) InterlockedIncrement64(&gBonesDone[c]);
	return updated;
}

// Only calls that still point at the game's own function are taken (another plugin's hook is left alone). Installed
// whenever culling is (port), so the bone throttle can be switched on in the menu; the hook passes straight through while it is off.
static void InstallThrottleHooks() {
	if (*(uint8_t*)(Game::Fn_SetDelayUpdateScenegraph) != 0x55) {   // push ebp: the function is where it should be
		Log("Actor bones: 0x%08X is not Animation::SetDelayUpdateScenegraph; actor bones left alone",
			(unsigned)Game::Fn_SetDelayUpdateScenegraph);
	} else {
		int bones = 0;
		for (uintptr_t at : Game::Call_QueuedScenegraph) {
			const uintptr_t target = *(uint8_t*)at == 0xE8 ? at + 5 + *(int32_t*)(at + 1) : 0;
			if (target == Game::Fn_QueuedScenegraph) {
				ReplaceCall(at, &QueuedScenegraphHook);
				++bones;
				Log("0x%08X -> 0x%08X (vanilla) animation scenegraph update", (unsigned)at, (unsigned)target);
			} else {
				Log("0x%08X -> 0x%08X (another plugin, left alone) animation scenegraph update", (unsigned)at, (unsigned)target);
			}
		}
		Log("Actor bone hook: %d of 3 bone transform calls", bones);
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Install (called from our deferred init in place of the NVSE message handler)

// One log line per patched site: what it held before (vanilla, or another plugin that was chained).
static void LogSite(const char* what, uintptr_t site, uintptr_t previous, uintptr_t vanilla) {
	if (!previous) { Log("0x%08X %s: not patched (not a call)", (unsigned)site, what); return; }
	Log("0x%08X -> 0x%08X (%s) %s", (unsigned)site, (unsigned)previous,
		previous == vanilla ? "vanilla" : "another plugin, chained", what);
}

static void LogSettings() {
	Log("Doors, activators, terminals: %s, margin 5%% + %.0f units",
		gSet.activatorCulling ? "tested and hidden like actors" : "never touched (bActivatorCulling=0)", gSet.activatorMargin);
	Log("Trees: %s, margin 20%% + %.0f units", gSet.treeCulling ? "tested and hidden like objects" : "never touched (bTreeCulling=0)",
		gSet.treeMargin);
	Log("Actors: %s, margin 10%% + %.0f units", gSet.actorCulling ? "tested and hidden like objects" : "never touched (bActorCulling=0)",
		gSet.actorMargin);
	if (gSet.animThrottle && gSet.animInterval > 1)
		Log("Actor bones: actors behind cover or outside the view, %.0f+ units away, update every %d frames", gSet.animNearDistance,
			gSet.animInterval);
	else
		Log("Actor bones: every frame for all actors (AnimThrottle off or AnimInterval=1)");
	Log("Particles: never touched (objects holding particle systems are never hidden)");
	Log("Land: %s, height margin %.0f units", gSet.landCulling ? "quadrants tested and hidden like objects" :
		"never touched (LandCulling off)", gSet.landMargin);
	Log("Distant terrain LOD: %s", gSet.lodTerrain ? "chunks tested and hidden like land" : "never touched (TerrainLOD off)");
	Log("Grass: %s, margin %.0f units", gSet.grassCulling ? "groups tested and hidden like land" : "never touched (GrassCulling off)",
		gSet.grassMargin);
	Log("Lamps: hidden lamps %s", gSet.lampCulling ? "switched off in the main view" : "measured only (LampCulling off)");
	if (kDevTools) Log("Boxes: oriented %d, padded %.1f pixels | compare key 0x%02X", gSet.orientedBoxes, gSet.screenPad, gSet.compareKey);
	else Log("Boxes: oriented %d, padded %.1f pixels | boxes grow while moving: RevealDepth %.0f", gSet.orientedBoxes, gSet.screenPad,
		gSet.revealDepth);
	Log("Settings: enabled %d, hiding %s at start, on/off key 0x%02X | candidates: radius >= %.0f, box farther than %.0f, "
		"distant LOD %d, imposters %d | queries: %d per frame, answers up to %d frames old, visible objects retested every %d frames, guard %.1f deg / "
		"%.0f units per frame | log every %d frames, debug boxes %d", gSet.enabled, gSet.culling ? "on" : "off", gSet.toggleKey,
		gSet.minRadius, gSet.nearDistance, gSet.distantLOD, gSet.imposters, gSet.maxQueries, gSet.maxAnswerAge, gSet.visibleRetest, gSet.guardDegrees,
		gSet.guardUnits, kDevTools ? gSet.logInterval : 0, gSet.debugBoxes);
}

static void ApplyConfig(const Config& c) {
	gSet = c;
	gSet.debugBoxes = kDevTools && c.debugBoxes;
	gSet.compareKey = kDevTools ? c.compareKey : 0;
	gSet.toggleKey = kDevTools ? c.toggleKey : 0;	// players keep culling on; the on/off key is a DevTools aid only
}

static Occlusion::State gState = Occlusion::kNotInstalled;

static void InstallHooks() {
	gMainThread = GetCurrentThreadId();
	OrigAccumulate = (Accumulate_t)ReplaceCall(Game::Call_MainAccumulate, &AccumulateHook);
	if (!OrigAccumulate) {
		Log("0x%08X is not a call (E8): built-in culling not installed, nothing was patched", (unsigned)Game::Call_MainAccumulate);
		gState = Occlusion::kHookFailed;
		return;
	}
	OrigOpaque = (Opaque_t)ReplaceCall(Game::Call_MainOpaque, &OpaqueHook);
	if (!OrigOpaque) {
		ReplaceCall(Game::Call_MainAccumulate, (void*)OrigAccumulate);   // put the first one back
		OrigAccumulate = nullptr;
		Log("0x%08X is not a call (E8): built-in culling not installed, nothing was patched", (unsigned)Game::Call_MainOpaque);
		gState = Occlusion::kHookFailed;
		return;
	}
	LogSite("TESMain::DrawScene -> AccumulateScene", Game::Call_MainAccumulate, (uintptr_t)OrigAccumulate, 0x00B6BEE0);
	LogSite("TESMain::DrawScene -> RenderScenePreResolveDepth", Game::Call_MainOpaque, (uintptr_t)OrigOpaque, 0x00B6BA20);
	OrigFadeOnVisible = (OnVisible_t)ReplaceVirtual(Game::Vtbl_FadeOnVisible, &FadeOnVisibleHook);
	LogSite("BSFadeNode::OnVisible (vtable slot 53)", Game::Vtbl_FadeOnVisible, (uintptr_t)OrigFadeOnVisible, 0x00B4E490);
	OrigTreeOnVisible = (OnVisible_t)ReplaceVirtual(Game::Vtbl_TreeOnVisible, &TreeOnVisibleHook);
	LogSite("BSTreeNode::OnVisible (vtable slot 53)", Game::Vtbl_TreeOnVisible, (uintptr_t)OrigTreeOnVisible, 0x0066BF50);
	// lStewieAl's Tweaks replaces this slot with its own copy of the game's function (Rendering::InitHooks), so the
	// hook chains to whatever is there.
	OrigMultiBoundOnVisible = (OnVisible_t)ReplaceVirtual(Game::Vtbl_MultiBoundOnVisible, &MultiBoundOnVisibleHook);
	LogSite("BSMultiBoundNode::OnVisible (vtable slot 53)", Game::Vtbl_MultiBoundOnVisible, (uintptr_t)OrigMultiBoundOnVisible,
		Game::Fn_MultiBoundOnVisible);
	OrigLampTest = (LampTest_t)ReplaceCall(Game::Call_LampTest, &LampTestHook);
	LogSite("ShadowSceneNode::PreOnVisible -> TestFrustumCull", Game::Call_LampTest, (uintptr_t)OrigLampTest, 0x00B9E970);
	InstallThrottleHooks();
	gCullingOn = gSet.culling;
	gOrientedOn = gSet.orientedBoxes;
	gActorsOn = gSet.actorCulling;
	gTreesOn = gSet.treeCulling;
	gActivatorsOn = gSet.activatorCulling;
	gRevealOn = gSet.revealDepth > 0.0f;
	gAnimThrottleOn = gSet.animThrottle;
	gLandOn = gSet.landCulling;
	gGrassOn = gSet.grassCulling;
	gState = Occlusion::kInstalled;
	if (kDevTools)
		Log("Hiding starts %s; key 0x%02X switches it. A block of numbers is logged every %d frames of world view.",
			gCullingOn ? "ON" : "OFF (measuring only)", gSet.toggleKey, gSet.logInterval);
	else
		Log("Hiding starts %s; key 0x%02X switches it.", gCullingOn ? "ON" : "OFF", gSet.toggleKey);
}

} // namespace Occ

namespace Occlusion {
	void Install(const Occ::Config& config) {
		using namespace Occ;
		if (gState != kNotInstalled) return;
		kDevTools = config.devTools;
		ApplyConfig(config);
		Log("Occlusion Culling %s (Conor / mrfury97, GPL-3.0), built in (objects, actors, doors/activators, trees, land, terrain LOD, grass and hidden lamps)", kVersion);
		if (!config.enabled) { gState = kDisabled; Log("Disabled (Enabled = false): no hooks"); return; }
		if (GetModuleHandleA("OcclusionCulling.dll")) {
			gState = kStandaloneLoaded;
			Log("the standalone OcclusionCulling.dll is loaded, built-in culling stays off");
			return;
		}
		if (!QueryPerformanceFrequency(&gQpcFreq)) gQpcFreq.QuadPart = 1;
		LogSettings();
		InstallHooks();
	}

	void Reload(const Occ::Config& c) {
		using namespace Occ;
		if (gState != kInstalled) return;
		const Config old = gSet;
		ApplyConfig(c);
		gSet.enabled = old.enabled;
		if (c.culling != old.culling) gCullingOn = c.culling;
		if (c.orientedBoxes != old.orientedBoxes) gOrientedOn = c.orientedBoxes;
		if (c.actorCulling != old.actorCulling) gActorsOn = c.actorCulling;
		if (c.treeCulling != old.treeCulling) gTreesOn = c.treeCulling;
		if (c.activatorCulling != old.activatorCulling) gActivatorsOn = c.activatorCulling;
		gRevealOn = c.revealDepth > 0.0f;
		if (c.animThrottle != old.animThrottle) gAnimThrottleOn = c.animThrottle;
		if (c.landCulling != old.landCulling) gLandOn = c.landCulling;
		if (c.grassCulling != old.grassCulling) gGrassOn = c.grassCulling;
	}

	void SetCulling(bool on) { if (Occ::gState == kInstalled) { Occ::gCullingOn = on; Occ::Log("[test] hiding set %s", on ? "ON" : "OFF"); } }

	State GetState() { return Occ::gState; }

	const char* StatusText() {
		switch (Occ::gState) {
		case kDisabled: return "Built-in culling is off (Enabled = false).";
		case kInstalled: return "Built-in culling is installed.";
		case kStandaloneLoaded: return "The standalone OcclusionCulling.dll is loaded, built-in culling stays off.";
		case kHookFailed: return "A game address was not as expected (another plugin?): built-in culling not installed. See the log.";
		default: return "Built-in culling is not installed yet (starts when the game has loaded its data).";
		}
	}
}
