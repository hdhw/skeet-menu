#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "cs2_features.h"
#include "skeet_menu.h"
#include "imgui.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>

namespace cs2_features {
namespace detail {
// a2x/cs2-dumper commit 1ad41d1083489663dfba419a0ca06cb2f9e27e96.
// All client reads are gated to its build14201. Input uses ordinary SendInput;
// no button-state, view-angle, command, or other game memory is written.
constexpr int kSupportedBuild=14201;
constexpr std::uintptr_t kBuild=0x6B2D18, kList=0x27145B0;
constexpr std::uintptr_t kController=0x2536300,kPawn=0x255EAB8,kMatrix=0x25643D0;
constexpr std::uintptr_t kSensitivity=0x255BC48,kSensitivityValue=0x58;
constexpr std::uintptr_t kHealth=0x34C,kLife=0x354,kTeam=0x3E7,kFlags=0x3F4;
constexpr std::uintptr_t kMoveType=0x526,kScene=0x330,kOrigin=0xC8,kDormant=0x103;
constexpr std::uintptr_t kHandle=0x92C,kCollision=0x340,kMins=0x40,kMaxs=0x4C;
constexpr std::uintptr_t kSpottedState=0x1EB8,kSpottedMask=0xC,kImmunity=0x3538;
constexpr float kDegrees=57.29577951308232f;
struct Vec3 {float x=0,y=0,z=0;};
struct Matrix {float m[4][4]{};};
struct AimError {float yaw=0,pitch=0,angle=0;};
static_assert(sizeof(Vec3)==12); // VectorWS C8 -> next QAngle D4 in pinned schema.
bool Canonical(std::uintptr_t address,std::size_t bytes=1) noexcept {
    constexpr std::uintptr_t limit=0x00007FFFFFFFFFFFULL;
    return bytes && address>=0x10000 && address<=limit && bytes-1<=limit-address;
}
bool Copy(void* destination,const void* source,std::size_t bytes) noexcept {
    if(!destination || !source || !bytes) return false;
    __try {std::memcpy(destination,source,bytes);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER) {return false;}
}
template<class T> bool Read(std::uintptr_t address,T& value) noexcept {
    static_assert(std::is_trivially_copyable_v<T>);
    return Canonical(address,sizeof(T)) && Copy(&value,reinterpret_cast<const void*>(address),sizeof(T));
}
bool Pointer(std::uintptr_t address,std::uintptr_t& value) noexcept {
    value=0;return Read(address,value) && Canonical(value);
}
std::uintptr_t Entity(std::uintptr_t list,unsigned index,std::size_t stride) noexcept {
    if(index>0x7FFF || (stride!=0x70 && stride!=0x78))return 0;
    std::uintptr_t page=0,entity=0;
    return Pointer(list+0x10+8*(index>>9),page) && Pointer(page+stride*(index&0x1FF),entity)?entity:0;
}
std::uintptr_t PawnFor(std::uintptr_t list,std::uintptr_t controller,std::size_t stride) noexcept {
    std::uint32_t handle=0;
    if(!Read(controller+kHandle,handle) || !handle || handle==0xFFFFFFFF)return 0;
    return Entity(list,handle&0x7FFF,stride);
}
struct Layout {std::size_t stride=0;unsigned local_index=0;};
Layout FindLayout(std::uintptr_t list,std::uintptr_t controller,std::uintptr_t pawn) noexcept {
    Layout match;unsigned matches=0;
    for(const std::size_t stride:{std::size_t(0x70),std::size_t(0x78)}) {
        if(PawnFor(list,controller,stride)!=pawn)continue;
        for(unsigned i=1;i<=64;++i)if(Entity(list,i,stride)==controller) {
            match={stride,i};++matches;break;
        }
    }
    return matches==1?match:Layout{};
}
bool Finite(const Vec3& v) noexcept {
    return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z)&&
        std::fabs(v.x)<1000000&&std::fabs(v.y)<1000000&&std::fabs(v.z)<1000000;
}
// View-projection rows encode camera axes multiplied by the projection scale.
// Divide NDC by those row lengths to recover tangent angular error. This makes
// selection independent of window size, desktop DPI, and render resolution.
bool AngularError(Vec3 target,const Matrix& matrix,AimError& error) noexcept {
    if(!Finite(target))return false;
    for(const auto& row:matrix.m)for(float value:row)if(!std::isfinite(value))return false;
    const auto& m=matrix.m;
    const float w=m[3][0]*target.x+m[3][1]*target.y+m[3][2]*target.z+m[3][3];
    const float sx=std::sqrt(m[0][0]*m[0][0]+m[0][1]*m[0][1]+m[0][2]*m[0][2]);
    const float sy=std::sqrt(m[1][0]*m[1][0]+m[1][1]*m[1][1]+m[1][2]*m[1][2]);
    const float forward=std::sqrt(m[3][0]*m[3][0]+m[3][1]*m[3][1]+m[3][2]*m[3][2]);
    if(w<=.001f||sx<.01f||sy<.01f||forward<.01f||forward>100)return false;
    const float tx=(m[0][0]*target.x+m[0][1]*target.y+m[0][2]*target.z+m[0][3])/w*forward/sx;
    const float ty=(m[1][0]*target.x+m[1][1]*target.y+m[1][2]*target.z+m[1][3])/w*forward/sy;
    error={std::atan(tx)*kDegrees,-std::atan(ty)*kDegrees,std::atan(std::hypot(tx,ty))*kDegrees};
    return std::isfinite(error.angle)&&std::isfinite(error.yaw)&&std::isfinite(error.pitch);
}
bool Allowed(bool enabled,bool menu_open,bool foreground,bool alive,bool supported) noexcept {
    return enabled&&!menu_open&&foreground&&alive&&supported;
}
bool CollisionTarget(std::uintptr_t pawn,int hitbox,Vec3& target) noexcept {
    std::uintptr_t node=0,owner=0,collision=0;Vec3 origin,mins,maxs;std::uint8_t dormant=0;
    if(!Pointer(pawn+kScene,node)||!Pointer(node+0x30,owner)||owner!=pawn||
       !Read(node+kOrigin,origin)||!Read(node+kDormant,dormant)||dormant||
       !Pointer(pawn+kCollision,collision)||!Read(collision+kMins,mins)||!Read(collision+kMaxs,maxs)||
       !Finite(origin)||!Finite(mins)||!Finite(maxs))return false;
    const float height=maxs.z-mins.z;
    if(height<16||height>128||maxs.x-mins.x<1||maxs.x-mins.x>128||maxs.y-mins.y<1||maxs.y-mins.y>128)return false;
    // Collision-relative anchors support crouching; these are estimated body
    // points, not a guessed skeleton/bone layout or exact studio hitboxes.
    const float z=hitbox==0?maxs.z-std::min(8.f,height*.12f):mins.z+height*(hitbox==1?.70f:.50f);
    target={origin.x+(mins.x+maxs.x)*.5f,origin.y+(mins.y+maxs.y)*.5f,origin.z+z};
    return Finite(target);
}
bool SpottedBy(std::uintptr_t pawn,unsigned local_index) noexcept {
    if(local_index<1||local_index>64)return false;
    std::uint32_t mask[2]{};
    return Read(pawn+kSpottedState+kSpottedMask,mask)&&
        (mask[(local_index-1)/32]&(1u<<((local_index-1)%32)))!=0;
}
int VirtualKey(int key) noexcept {
    if(!key)return VK_XBUTTON1;
    if(key>=ImGuiKey_A&&key<=ImGuiKey_Z)return 'A'+key-ImGuiKey_A;
    if(key>=ImGuiKey_0&&key<=ImGuiKey_9)return '0'+key-ImGuiKey_0;
    if(key>=ImGuiKey_F1&&key<=ImGuiKey_F24)return VK_F1+key-ImGuiKey_F1;
    switch(key) {
    case ImGuiKey_MouseLeft:return VK_LBUTTON;case ImGuiKey_MouseRight:return VK_RBUTTON;
    case ImGuiKey_MouseMiddle:return VK_MBUTTON;case ImGuiKey_MouseX1:return VK_XBUTTON1;
    case ImGuiKey_MouseX2:return VK_XBUTTON2;case ImGuiKey_LeftShift:return VK_LSHIFT;
    case ImGuiKey_RightShift:return VK_RSHIFT;case ImGuiKey_LeftCtrl:return VK_LCONTROL;
    case ImGuiKey_RightCtrl:return VK_RCONTROL;case ImGuiKey_LeftAlt:return VK_LMENU;
    case ImGuiKey_RightAlt:return VK_RMENU;case ImGuiKey_Space:return VK_SPACE;
    case ImGuiKey_Tab:return VK_TAB;case ImGuiKey_CapsLock:return VK_CAPITAL;
    case ImGuiKey_Insert:return VK_INSERT;case ImGuiKey_Home:return VK_HOME;
    case ImGuiKey_End:return VK_END;case ImGuiKey_PageUp:return VK_PRIOR;
    case ImGuiKey_PageDown:return VK_NEXT;default:return 0;
    }
}
float SmoothFraction(float smoothing,float dt) noexcept {
    if(!std::isfinite(smoothing)||!std::isfinite(dt)||dt<=0)return 0;
    const float time=std::clamp(smoothing,1.f,100.f)*.004f;
    return 1-std::exp(-std::clamp(dt,.001f,.05f)/time);
}
struct MouseStep {long x=0,y=0;float remainder_x=0,remainder_y=0;};
MouseStep ComputeMouse(AimError error,float sensitivity,float smoothing,float dt,float rx,float ry) noexcept {
    MouseStep result;
    if(!std::isfinite(sensitivity)||sensitivity<.01f||sensitivity>100||
        !std::isfinite(error.yaw)||!std::isfinite(error.pitch)||!std::isfinite(rx)||!std::isfinite(ry))return result;
    const float fraction=SmoothFraction(smoothing,dt);
    if(fraction<=0)return result;
    const float x=std::clamp(error.yaw*fraction/(sensitivity*.022f)+rx,-40.f,40.f);
    const float y=std::clamp(error.pitch*fraction/(sensitivity*.022f)+ry,-40.f,40.f);
    result.x=static_cast<long>(std::trunc(x));result.y=static_cast<long>(std::trunc(y));
    result.remainder_x=x-static_cast<float>(result.x);result.remainder_y=y-static_cast<float>(result.y);
    return result;
}
} // namespace detail
namespace {
std::atomic<bool> physical_space{false};
std::atomic<unsigned> physical_press_generation{0};
bool own_space=false,hop_ground_latched=false,hop_session=false;
unsigned handled_press_generation=0;
std::uintptr_t aim_target=0;
float remainder_x=0,remainder_y=0;
char status[160]="Gameplay features disabled";
constexpr ULONG_PTR input_marker=static_cast<ULONG_PTR>(0x534B5650);
void Status(const char* text)noexcept{std::snprintf(status,sizeof(status),"%s",text);}
bool Space(bool down)noexcept {
    INPUT input{};input.type=INPUT_KEYBOARD;input.ki.wScan=0x39;
    input.ki.dwFlags=KEYEVENTF_SCANCODE|(down?0:KEYEVENTF_KEYUP);input.ki.dwExtraInfo=input_marker;
    return SendInput(1,&input,sizeof(input))==1;
}
void ReleaseSpace()noexcept {
    if(own_space&&Space(false))own_space=false;
    hop_ground_latched=false;
}
void ResetHop()noexcept {ReleaseSpace();hop_session=false;}
bool UpdateHop(bool eligible,bool grounded,unsigned press_generation)noexcept {
    if(!eligible){ResetHop();return false;}
    // Normalize the original hardware key-down before generating pulses.
    // Otherwise an already-held Space could turn our landing down into a
    // repeat instead of a fresh jump edge. Ignore synthetic events in raw input.
    if(!hop_session) {
        if(!Space(false))return false;
        own_space=false;hop_ground_latched=false;hop_session=true;
        handled_press_generation=press_generation;
    }
    if(!grounded) {
        ReleaseSpace();
        if(press_generation!=handled_press_generation) {
            if(!Space(false))return false;
            handled_press_generation=press_generation;
        }
    }else if(!hop_ground_latched) {
        own_space=Space(true);hop_ground_latched=own_space;
    }
    return true;
}
void ResetAim()noexcept{aim_target=0;remainder_x=remainder_y=0;}
}
const char* StatusText()noexcept{return status;}
void OnRawKeyboard(unsigned virtual_key,bool down)noexcept {
    if(virtual_key==VK_SPACE) {
        physical_space.store(down,std::memory_order_relaxed);
        if(down)physical_press_generation.fetch_add(1,std::memory_order_relaxed);
    }
}
void OnWindowKeyboard(unsigned virtual_key,bool down,std::uintptr_t extra_info)noexcept {
    if(extra_info==input_marker)return;
    OnRawKeyboard(virtual_key,down);
}
void Shutdown()noexcept {
    physical_space.store(false,std::memory_order_relaxed);ResetHop();ResetAim();Status("Gameplay features disabled");
}
void Tick(bool menu_open,bool foreground) {
    using namespace detail;
    const auto settings=skeet::GetGameplaySettings();
    if(!foreground){physical_space.store(false,std::memory_order_relaxed);}
    if((!settings.bunny_hop&&!settings.aimbot)||menu_open||!foreground) {
        ResetHop();ResetAim();Status(menu_open?"Gameplay paused: menu open":"Gameplay features inactive");return;
    }
    const auto engine=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(L"engine2.dll"));
    const auto client=reinterpret_cast<std::uintptr_t>(GetModuleHandleW(L"client.dll"));
    int build=0;
    if(!engine||!client||!Read(engine+kBuild,build)||build!=kSupportedBuild) {
        ResetHop();ResetAim();Status("Gameplay paused: unsupported or unavailable build");return;
    }
    std::uintptr_t pawn=0;int health=0;std::uint8_t life=0,team=0;
    if(!Pointer(client+kPawn,pawn)||!Read(pawn+kHealth,health)||!Read(pawn+kLife,life)||
       !Read(pawn+kTeam,team)||health<=0||health>1000||life||team<2||team>3) {
        ResetHop();ResetAim();Status("Gameplay paused: no living local player");return;
    }
    // Bunny hop pulses normal Space input. Hardware raw events are tracked
    // separately because our generated key-up must not masquerade as release
    // of the physical key. No engine button storage is touched.
    bool hopping=false;
    if(settings.bunny_hop&&physical_space.load(std::memory_order_relaxed)) {
        std::uint32_t flags=0;std::uint8_t movement=0;
        if(Read(pawn+kFlags,flags)&&Read(pawn+kMoveType,movement)&&movement==2) {
            const bool grounded=(flags&1u)!=0;
            hopping=UpdateHop(true,grounded,physical_press_generation.load(std::memory_order_relaxed));
        }else ResetHop();
    }else ResetHop();
    const int activation=VirtualKey(settings.activation_key);
    if(!settings.aimbot||!activation||(GetAsyncKeyState(activation)&0x8000)==0) {
        ResetAim();Status(hopping?"Bunny hop active | hold aim key for aim assist":"Hold physical Space / aim key");return;
    }
    std::uintptr_t controller=0,list=0,sensitivity_ptr=0;Matrix matrix;float sensitivity=0;
    if(!Pointer(client+kController,controller)||!Pointer(client+kList,list)||!Read(client+kMatrix,matrix)||
       !Pointer(client+kSensitivity,sensitivity_ptr)||!Read(sensitivity_ptr+kSensitivityValue,sensitivity)||
       !std::isfinite(sensitivity)||sensitivity<.01f||sensitivity>100) {
        ResetAim();Status("Aim paused: camera or sensitivity unavailable");return;
    }
    const auto layout=FindLayout(list,controller,pawn);
    if(!layout.stride){ResetAim();Status("Aim paused: entity layout unverified");return;}
    float best=std::isfinite(settings.fov_degrees)?std::clamp(settings.fov_degrees,0.f,30.f):0;
    std::uintptr_t selected=0;AimError selected_error;
    for(unsigned i=1;i<=64;++i) {
        const auto enemy_controller=Entity(list,i,layout.stride);
        if(!enemy_controller||enemy_controller==controller)continue;
        const auto enemy=PawnFor(list,enemy_controller,layout.stride);
        if(!enemy||enemy==pawn)continue;
        int enemy_health=0;std::uint8_t enemy_life=0,enemy_team=0,immune=0;
        if(!Read(enemy+kHealth,enemy_health)||!Read(enemy+kLife,enemy_life)||!Read(enemy+kTeam,enemy_team)||
           !Read(enemy+kImmunity,immune)||enemy_health<=0||enemy_health>1000||enemy_life||
           enemy_team<2||enemy_team>3||enemy_team==team||immune||
           (settings.visible_only&&!SpottedBy(enemy,layout.local_index)))continue;
        const int first=settings.target_hitbox==3?0:std::clamp(settings.target_hitbox,0,2);
        const int last=settings.target_hitbox==3?2:first;
        for(int hitbox=first;hitbox<=last;++hitbox) {
            Vec3 target;AimError error;
            if(CollisionTarget(enemy,hitbox,target)&&AngularError(target,matrix,error)&&error.angle<best) {
                best=error.angle;selected=enemy;selected_error=error;
            }
        }
    }
    if(!selected){ResetAim();Status("Aim held: no eligible target within FOV");return;}
    if(selected!=aim_target){remainder_x=remainder_y=0;aim_target=selected;}
    const auto step=ComputeMouse(selected_error,sensitivity,settings.smoothing,ImGui::GetIO().DeltaTime,remainder_x,remainder_y);
    remainder_x=step.remainder_x;remainder_y=step.remainder_y;
    if(step.x||step.y) {
        INPUT input{};input.type=INPUT_MOUSE;input.mi.dx=step.x;input.mi.dy=step.y;
        input.mi.dwFlags=MOUSEEVENTF_MOVE;input.mi.dwExtraInfo=input_marker;
        if(SendInput(1,&input,sizeof(input))!=1){ResetAim();Status("Aim input was not accepted");return;}
    }
    std::snprintf(status,sizeof(status),"Aim assist active: %.2f degrees%s",best,hopping?" | bunny hop":"");
}
} // namespace cs2_features
