#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "cs2_overlay.h"
#include "skeet_menu.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <type_traits>

namespace cs2_overlay {
namespace detail {
// a2x/cs2-dumper commit 1ad41d1083489663dfba419a0ca06cb2f9e27e96.
// Build 14201, generated 2026-12-08. See docs/internal.md for source links.
constexpr int kSupportedBuild = 14201;
constexpr std::uintptr_t kBuildNumber = 0x6B2D18; // engine2.dll
constexpr std::uintptr_t kEntityList = 0x27145B0; // client.dll below
constexpr std::uintptr_t kLocalController = 0x2536300;
constexpr std::uintptr_t kLocalPawn = 0x255EAB8;
constexpr std::uintptr_t kViewMatrix = 0x25643D0;
constexpr std::uintptr_t kHealth = 0x34C, kMaxHealth = 0x348;
constexpr std::uintptr_t kTeam = 0x3E7, kLifeState = 0x354;
constexpr std::uintptr_t kSceneNode = 0x330, kCollision = 0x340;
constexpr std::uintptr_t kSceneOwner = 0x30; // CGameSceneNode::m_pOwner
constexpr std::uintptr_t kAbsOrigin = 0xC8, kDormant = 0x103;
constexpr std::uintptr_t kPawnHandle = 0x92C, kPlayerName = 0x6FC;
constexpr std::uintptr_t kMins = 0x40, kMaxs = 0x4C; // CCollisionProperty
struct Vec3 { float x = 0, y = 0, z = 0; };
struct Matrix { float m[4][4]{}; };
// VectorWS here is three float32 values, not doubles: m_vecAbsOrigin starts
// at 0xC8 and m_angAbsRotation starts at 0xD4. The pinned dumper's
// src/analysis/offsets.rs::local_pawn test also reads x/y/z as f32.
static_assert(sizeof(Vec3) == 0xD4 - kAbsOrigin);
static_assert(sizeof(Matrix) == 16 * sizeof(float));
struct Box { float left = 0, top = 0, right = 0, bottom = 0; };
enum class LayoutState { unavailable, unique, ambiguous };
struct Layout {
    LayoutState state = LayoutState::unavailable;
    std::size_t stride = 0;
    unsigned controller_index = 0;
};
bool Canonical(std::uintptr_t address, std::size_t bytes = 1) noexcept {
    constexpr std::uintptr_t maximum = 0x00007FFFFFFFFFFFULL;
    return bytes > 0 && address >= 0x10000 && address <= maximum &&
           bytes - 1 <= maximum - address;
}
// No objects requiring C++ unwinding in this SEH function. A pointer may
// become invalid during a map transition even after VirtualQuery succeeds.
bool GuardedCopy(void* destination, const void* source, std::size_t bytes) noexcept {
    if (!destination || !source || !bytes) return false;
    __try { std::memcpy(destination, source, bytes); return true; }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
template<class T> bool Read(std::uintptr_t address, T& value) noexcept {
    static_assert(std::is_trivially_copyable_v<T>);
    return Canonical(address, sizeof(T)) &&
        GuardedCopy(&value, reinterpret_cast<const void*>(address), sizeof(T));
}
bool ReadPointer(std::uintptr_t address, std::uintptr_t& value) noexcept {
    value = 0;
    return Read(address, value) && Canonical(value);
}
std::uintptr_t ResolveEntity(std::uintptr_t list, unsigned index, std::size_t stride) noexcept {
    if (!Canonical(list) || index > 0x7FFF || (stride != 0x70 && stride != 0x78)) return 0;
    std::uintptr_t page = 0, entity = 0;
    if (!ReadPointer(list + 0x10 + sizeof(std::uintptr_t) * (index >> 9), page) ||
        !ReadPointer(page + stride * (index & 0x1FF), entity)) return 0;
    return entity;
}
std::uintptr_t ResolveHandle(std::uintptr_t list, std::uint32_t handle, std::size_t stride) noexcept {
    if (!handle || handle == 0xFFFFFFFFU) return 0;
    const unsigned index = handle & 0x7FFFU;
    return index ? ResolveEntity(list, index, stride) : 0;
}
// Candidate entry strides are hypotheses, not certified by the dumper.
// Require two independent local pointers to corroborate exactly one layout.
Layout FindLayout(std::uintptr_t list, std::uintptr_t controller, std::uintptr_t pawn) noexcept {
    Layout result;
    std::uint32_t handle = 0;
    if (!Canonical(controller) || !Canonical(pawn) || !Read(controller + kPawnHandle, handle)) return result;
    unsigned matches = 0;
    for (const std::size_t stride : {std::size_t(0x70), std::size_t(0x78)}) {
        if (ResolveHandle(list, handle, stride) != pawn) continue;
        unsigned witness = 0;
        for (unsigned i = 1; i <= 64; ++i)
            if (ResolveEntity(list, i, stride) == controller) { witness = i; break; }
        if (!witness) continue;
        ++matches; result.stride = stride; result.controller_index = witness;
    }
    if (matches == 1) result.state = LayoutState::unique;
    else if (matches > 1) { result = {}; result.state = LayoutState::ambiguous; }
    return result;
}
bool Finite(const Vec3& v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z) &&
        std::fabs(v.x) < 1000000 && std::fabs(v.y) < 1000000 && std::fabs(v.z) < 1000000;
}
bool Finite(const Matrix& matrix) noexcept {
    for (const auto& row : matrix.m) for (float value : row) if (!std::isfinite(value)) return false;
    return true;
}
bool Project(const Vec3& world, const Matrix& matrix, ImVec2 viewport, ImVec2& screen) noexcept {
    if (!Finite(world) || !Finite(matrix) || !std::isfinite(viewport.x) || !std::isfinite(viewport.y) ||
        viewport.x < 1 || viewport.y < 1) return false;
    const auto& m = matrix.m;
    // Keep dot products in double precision so world translation cancellation
    // cannot amplify float rounding before the perspective divide. Memory
    // remains the verified float32 game layout.
    const double w = double(m[3][0])*world.x + double(m[3][1])*world.y + double(m[3][2])*world.z + m[3][3];
    if (!std::isfinite(w) || w <= .001f) return false;
    const double x = (double(m[0][0])*world.x + double(m[0][1])*world.y + double(m[0][2])*world.z + m[0][3]) / w;
    const double y = (double(m[1][0])*world.x + double(m[1][1])*world.y + double(m[1][2])*world.z + m[1][3]) / w;
    if (!std::isfinite(x) || !std::isfinite(y) || std::fabs(x)>32768 || std::fabs(y)>32768) return false;
    screen = ImVec2(static_cast<float>((x+1)*viewport.x*.5), static_cast<float>((1-y)*viewport.y*.5));
    return std::isfinite(screen.x) && std::isfinite(screen.y);
}
bool ScreenBounds(const Vec3& origin, const Vec3& mins, const Vec3& maxs,
                  const Matrix& matrix, ImVec2 viewport, Box& box) noexcept {
    if (!Finite(origin) || !Finite(mins) || !Finite(maxs)) return false;
    const Vec3 extent{maxs.x-mins.x, maxs.y-mins.y, maxs.z-mins.z};
    if (extent.x<1 || extent.y<1 || extent.z<1 || extent.x>256 || extent.y>256 || extent.z>256) return false;
    box.left = box.top = std::numeric_limits<float>::max();
    box.right = box.bottom = std::numeric_limits<float>::lowest();
    for (unsigned i=0; i<8; ++i) {
        const Vec3 corner{origin.x+((i&1)?maxs.x:mins.x), origin.y+((i&2)?maxs.y:mins.y),
                          origin.z+((i&4)?maxs.z:mins.z)};
        ImVec2 point;
        if (!Project(corner,matrix,viewport,point)) return false;
        box.left=std::min(box.left,point.x); box.top=std::min(box.top,point.y);
        box.right=std::max(box.right,point.x); box.bottom=std::max(box.bottom,point.y);
    }
    const float width=box.right-box.left, height=box.bottom-box.top;
    return width>=2 && height>=4 && width<=viewport.x*4 && height<=viewport.y*4 &&
        box.right>0 && box.bottom>0 && box.left<viewport.x && box.top<viewport.y;
}
bool ReadScene(std::uintptr_t pawn, Vec3& origin, bool& dormant) noexcept {
    std::uintptr_t node=0, owner=0; std::uint8_t sleeping=0;
    if (!ReadPointer(pawn+kSceneNode,node) || !ReadPointer(node+kSceneOwner,owner) || owner!=pawn ||
        !Read(node+kAbsOrigin,origin) ||
        !Read(node+kDormant,sleeping) || !Finite(origin)) return false;
    dormant=sleeping!=0; return true;
}
bool ReadCollision(std::uintptr_t pawn, Vec3& mins, Vec3& maxs) noexcept {
    std::uintptr_t collision=0;
    return ReadPointer(pawn+kCollision,collision) && Read(collision+kMins,mins) && Read(collision+kMaxs,maxs);
}
bool PlayerName(std::uintptr_t controller, char (&output)[129]) noexcept {
    char input[128]{}; output[0]='\0';
    if (!Canonical(controller+kPlayerName,sizeof(input)) ||
        !GuardedCopy(input,reinterpret_cast<const void*>(controller+kPlayerName),sizeof(input))) return false;
    std::size_t length=0;
    for (std::size_t i=0; i<sizeof(input) && input[i]; ++i) {
        const auto c=static_cast<unsigned char>(input[i]);
        if (c<32 || c==127) continue;
        output[length++]=c<128?static_cast<char>(c):'?';
    }
    output[length]='\0'; return length>0;
}
ImU32 Color(const float (&rgb)[3]) noexcept {
    float safe[3];
    for (int i=0; i<3; ++i) safe[i]=std::isfinite(rgb[i])?std::clamp(rgb[i],0.f,1.f):1.f;
    return ImGui::ColorConvertFloat4ToU32(ImVec4(safe[0],safe[1],safe[2],1));
}
void CenteredText(ImDrawList* draw, float x, float y, ImU32 color, const char* text) {
    const auto size=ImGui::CalcTextSize(text);
    const ImVec2 pos(std::floor(x-size.x*.5f),std::floor(y));
    draw->AddText(ImVec2(pos.x+1,pos.y+1),IM_COL32(0,0,0,235),text); draw->AddText(pos,color,text);
}
} // namespace detail
namespace {
char status[160] = "Waiting for CS2";
void SetStatus(const char* text) noexcept { std::snprintf(status,sizeof(status),"%s",text); }
}
const char* StatusText() noexcept { return status; }
void Render() {
    using namespace detail;
    if (!ImGui::GetCurrentContext()) { SetStatus("Waiting for ImGui"); return; }
    const auto settings=skeet::GetEspSettings();
    if (!settings.enabled) { SetStatus("ESP disabled"); return; }
    const auto engine=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(L"engine2.dll"));
    const auto client=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(L"client.dll"));
    if (!engine || !client) { SetStatus("Waiting for client.dll / engine2.dll"); return; }
    int build=0;
    if (!Read(engine+kBuildNumber,build)) { SetStatus("Could not verify CS2 build"); return; }
    if (build!=kSupportedBuild) {
        std::snprintf(status,sizeof(status),"Unsupported CS2 build %d; expected %d",build,kSupportedBuild); return;
    }
    // The verified build precedes all client layout accesses.
    std::uintptr_t list=0, controller=0, pawn=0;
    if (!ReadPointer(client+kEntityList,list) || !ReadPointer(client+kLocalController,controller) ||
        !ReadPointer(client+kLocalPawn,pawn)) { SetStatus("Waiting for a local player"); return; }
    const auto layout=FindLayout(list,controller,pawn);
    if (layout.state!=LayoutState::unique) {
        SetStatus(layout.state==LayoutState::ambiguous?"Entity layout ambiguous; ESP paused":"Entity layout unverified; ESP paused"); return;
    }
    std::uint8_t local_team=0; Matrix matrix;
    if (!Read(pawn+kTeam,local_team) || local_team<2 || local_team>3 ||
        !Read(client+kViewMatrix,matrix) || !Finite(matrix)) {
        SetStatus("Waiting for valid player/camera data"); return;
    }
    const auto viewport=ImGui::GetIO().DisplaySize;
    if (!std::isfinite(viewport.x) || !std::isfinite(viewport.y) || viewport.x<1 || viewport.y<1) {
        SetStatus("Waiting for a viewport"); return;
    }
    Vec3 local_origin; bool local_dormant=false;
    const bool have_local_origin=ReadScene(pawn,local_origin,local_dormant);
    auto* draw=ImGui::GetBackgroundDrawList(); draw->PushClipRect(ImVec2(0,0),viewport,true);
    const auto box_color=Color(settings.box_color), name_color=Color(settings.name_color);
    unsigned rendered=0;
    for (unsigned i=1; i<=64; ++i) {
        const auto other_controller=ResolveEntity(list,i,layout.stride);
        if (!other_controller || other_controller==controller) continue;
        std::uint32_t handle=0;
        if (!Read(other_controller+kPawnHandle,handle)) continue;
        const auto other_pawn=ResolveHandle(list,handle,layout.stride);
        if (!other_pawn || other_pawn==pawn) continue;
        int health=0,max_health=0; std::uint8_t life=0,team=0;
        if (!Read(other_pawn+kHealth,health) || !Read(other_pawn+kMaxHealth,max_health) ||
            !Read(other_pawn+kLifeState,life) || !Read(other_pawn+kTeam,team) ||
            life!=0 || health<=0 || health>1000 || max_health<=0 || max_health>1000 ||
            team<2 || team>3 || (!settings.teammates && team==local_team)) continue;
        Vec3 origin,mins,maxs; bool dormant=false;
        if (!ReadScene(other_pawn,origin,dormant) || (!settings.dormant && dormant) ||
            !ReadCollision(other_pawn,mins,maxs)) continue;
        Box box; if (!ScreenBounds(origin,mins,maxs,matrix,viewport,box)) continue;
        box.left=std::floor(box.left); box.top=std::floor(box.top);
        box.right=std::floor(box.right); box.bottom=std::floor(box.bottom);
        if (settings.box) {
            draw->AddRect(ImVec2(box.left-1,box.top-1),ImVec2(box.right+1,box.bottom+1),IM_COL32(0,0,0,220));
            draw->AddRect(ImVec2(box.left+1,box.top+1),ImVec2(box.right-1,box.bottom-1),IM_COL32(0,0,0,220));
            draw->AddRect(ImVec2(box.left,box.top),ImVec2(box.right,box.bottom),box_color);
        }
        if (settings.health) {
            const float fraction=std::clamp(static_cast<float>(health)/static_cast<float>(max_health),0.f,1.f);
            const float fill_y=box.bottom-(box.bottom-box.top)*fraction;
            draw->AddRectFilled(ImVec2(box.left-6,box.top-1),ImVec2(box.left-2,box.bottom+1),IM_COL32(0,0,0,225));
            draw->AddRectFilled(ImVec2(box.left-5,fill_y),ImVec2(box.left-3,box.bottom),
                IM_COL32(static_cast<int>(255*(1-fraction)),static_cast<int>(220*fraction),40,255));
        }
        if (settings.name) {
            char name[129];
            if (PlayerName(other_controller,name))
                CenteredText(draw,(box.left+box.right)*.5f,box.top-ImGui::GetFontSize()-3,name_color,name);
        }
        if (settings.distance && have_local_origin) {
            const float dx=origin.x-local_origin.x,dy=origin.y-local_origin.y,dz=origin.z-local_origin.z;
            const float meters=std::sqrt(dx*dx+dy*dy+dz*dz)*.0254f;
            if (std::isfinite(meters)) {
                char distance[32]; std::snprintf(distance,sizeof(distance),"%.0fm",meters);
                CenteredText(draw,(box.left+box.right)*.5f,box.bottom+3,name_color,distance);
            }
        }
        ++rendered;
    }
    draw->PopClipRect();
    std::snprintf(status,sizeof(status),"CS2 %d | %u players | layout 0x%zX | draw %.0fx%.0f",
                  build,rendered,layout.stride,viewport.x,viewport.y);
}
} // namespace cs2_overlay
