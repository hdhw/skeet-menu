#include "skeet_menu.h"
#include "sidebar_icons.h"
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <string>
#include <unordered_map>
#include <vector>

namespace skeet {
namespace {
constexpr float kWidth = 660, kHeight = 560;
constexpr ImU32 RGB(int r, int g, int b) { return IM_COL32(r,g,b,255); }
constexpr ImU32 kText = RGB(190,190,190);
constexpr ImU32 kDim = RGB(113,113,113);
ImFont *font = nullptr, *bold = nullptr, *small = nullptr;
ImDrawList* dl = nullptr;
ImVec2 origin;
int tab = 0;
int weapon = 0;
float accent[3] = {0.61f, 0.75f, 0.22f};
std::string section;
struct Value { bool b = false; int i = 0; float f = 0; int key = 0; float color[3] = {.61f,.75f,.22f}; };
std::unordered_map<std::string,Value> values;
std::string listening;
std::string notice;
double notice_until = 0;
int profile = 0;
std::filesystem::path config_directory = "configs";
const char* tabs[] = {"Rage","Legit","Anti-aim","Visuals","Misc","Skins","Players","Config"};

ImVec2 P(float x, float y) { return ImVec2(origin.x+x,origin.y+y); }
ImU32 Green(float shade = 1.0f) {
    return RGB(int(accent[0]*255*shade),int(accent[1]*255*shade),int(accent[2]*255*shade));
}
std::string ID(const char* label) {
    return std::string(tabs[tab])+"/"+section+"/"+label;
}
Value& Get(const char* label, bool b = false, int i = 0, float f = 0) {
    auto result = values.emplace(ID(label),Value{b,i,f,0});
    return result.first->second;
}
void Rect(float x,float y,float w,float h,ImU32 color) { dl->AddRectFilled(P(x,y),P(x+w,y+h),color); }
void Outline(float x,float y,float w,float h,ImU32 color) {
    dl->AddRect(P(x+.5f,y+.5f),P(x+w-.5f,y+h-.5f),color);
}
void Gradient(float x,float y,float w,float h,ImU32 top,ImU32 bottom) {
    dl->AddRectFilledMultiColor(P(x,y),P(x+w,y+h),top,top,bottom,bottom);
}
float TextWidth(const char* text, ImFont* f = nullptr, float spacing = .6f) {
    if (!f) f = font;
    float w = 0;
    for (auto p = text; *p; ++p) {
        if ((unsigned char)*p==0xc2 && (unsigned char)p[1]==0xb0) ++p;
        const auto glyph = f->FindGlyph((ImWchar)(unsigned char)*p);
        w += (glyph ? glyph->AdvanceX : 5)+spacing;
    }
    return w > 0 ? w-spacing : 0;
}
void Text(float x,float y,const char* text, ImU32 color = kText, ImFont* f = nullptr, float spacing = .6f) {
    if (!f) f = font;
    x = std::floor(x); y = std::floor(y)-(f==small?0:3);
    for (auto p = text; *p; ++p) {
        if ((unsigned char)*p==0xc2 && (unsigned char)p[1]==0xb0) ++p;
        char ch[3] = {*p,0,0};
        if((unsigned char)*p==0xb0) { const char degree[] = "°"; ch[0]=degree[0]; ch[1]=degree[1]; }
        dl->AddText(f,f->FontSize,P(x+1,y+1),RGB(0,0,0),ch);
        dl->AddText(f,f->FontSize,P(x,y),color,ch);
        const auto glyph = f->FindGlyph((ImWchar)(unsigned char)*p);
        x += (glyph ? glyph->AdvanceX : 5)+spacing;
    }
}
bool Hit(const char* label,float x,float y,float w,float h) {
    ImGui::SetCursorScreenPos(P(x,y));
    return ImGui::InvisibleButton(label,ImVec2(w,h),ImGuiButtonFlags_EnableNav);
}
void Texture(float x,float y,float w,float h) {
    Rect(x,y,w,h,RGB(21,21,21));
    // Four-pixel woven tile: deterministic, crisp, and renderer independent.
    for (int yy = int(y); yy < int(y+h); yy+=4)
        for (int xx = int(x); xx < int(x+w); xx+=4) {
            Rect(float(xx),float(yy),1,1,RGB(29,29,29));
            if (xx+2 < x+w && yy+2 < y+h) Rect(float(xx+2),float(yy+2),1,1,RGB(26,26,26));
        }
}
void Panel(float x,float y,float w,float h,const char* title) {
    Texture(x+1,y+1,w-2,h-2);
    Outline(x,y,w,h,RGB(10,10,10));
    Outline(x+1,y+1,w-2,h-2,RGB(47,47,47));
    const float tw = TextWidth(title,bold,.0f);
    Rect(x+10,y-1,tw+8,5,RGB(21,21,21));
    Text(x+14,y-5,title,kText,bold,0);
    section = title;
}
void Bind(const char* label,float x,float y) {
    auto& v = Get(label);
    const std::string id = ID(label);
    std::string caption = "[-]";
    if (listening == id) caption = "[...]";
    else if (v.key) {
        caption = "[";
        caption += ImGui::GetKeyName((ImGuiKey)v.key);
        caption += "]";
    }
    Text(x-TextWidth(caption.c_str(),small,0),y+1,caption.c_str(),listening==id?Green():kDim,small,0);
    ImGui::PushID((std::string("bind")+id).c_str());
    if (Hit("##key",x-28,y-2,30,14)) listening = id;
    if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) ImGui::OpenPopup("mode");
    if (ImGui::BeginPopup("mode")) {
        if (ImGui::Selectable("Clear binding")) v.key = 0;
        ImGui::EndPopup();
    }
    ImGui::PopID();
}
void Check(float x,float y,const char* label,bool initial=false,bool bind=false,bool yellow=false) {
    Value& v = Get(label,initial);
    const std::string id = ID(label);
    if (Hit(id.c_str(),x+17,y-2,181,16)) v.b = !v.b;
    bool hover = ImGui::IsItemHovered();
    Gradient(x+20,y+3,6,6,v.b?Green():RGB(77,77,77),v.b?Green(.6f):RGB(43,43,43));
    Outline(x+19,y+2,8,8,RGB(5,5,5));
    Text(x+39,y,label, yellow?RGB(210,210,104):(hover?RGB(225,225,225):kText));
    if (bind) Bind(label,x+235,y);
}
bool PopupBegin(const char* id,float x,float y,float w) {
    ImGui::SetNextWindowPos(P(x,y));
    ImGui::SetNextWindowSize(ImVec2(w,0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(4,3));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing,ImVec2(0,1));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,1);
    ImGui::PushStyleColor(ImGuiCol_PopupBg,ImVec4(.08f,.08f,.08f,1));
    ImGui::PushStyleColor(ImGuiCol_Border,ImVec4(.22f,.22f,.22f,1));
    ImGui::PushStyleColor(ImGuiCol_Header,ImVec4(.16f,.16f,.16f,1));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered,ImVec4(.21f,.21f,.21f,1));
    bool result = ImGui::BeginPopup(id);
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(3);
    return result;
}
void Combo(float x,float y,const char* label,std::initializer_list<const char*> items,int initial=0,bool multi=false,bool binding=false) {
    auto& v = Get(label,false,initial);
    std::vector<const char*> options(items);
    const auto id = ID(label);
    const float bx=x+39, by=y+13, bw=155;
    Text(bx,y,label);
    bool click = Hit(id.c_str(),bx,by,bw,20);
    const bool hover = ImGui::IsItemHovered();
    Gradient(bx+1,by+1,bw-2,18,RGB(34+hover*5,34+hover*5,34+hover*5),RGB(27,27,27));
    Outline(bx,by,bw,20,RGB(7,7,7));
    Outline(bx+1,by+1,bw-2,18,RGB(43,43,43));
    std::string text;
    if (multi) {
        for (int i=0;i<int(options.size());++i) if (v.i & (1<<i)) { if (!text.empty()) text+=", "; text+=options[i]; }
        if (text.empty()) text = "-";
    } else text = options[std::clamp(v.i,0,int(options.size())-1)];
    dl->PushClipRect(P(bx+5,by),P(bx+bw-16,by+20),true);
    Text(bx+7,by+5,text.c_str(),RGB(157,157,157),font,0);
    dl->PopClipRect();
    dl->AddTriangleFilled(P(bx+bw-12,by+8),P(bx+bw-7,by+8),P(bx+bw-9.5f,by+11),RGB(158,158,158));
    if (binding) Bind(label,x+235,y);
    if (click) ImGui::OpenPopup(id.c_str());
    if (PopupBegin(id.c_str(),bx,by+20,bw)) {
        ImGui::PushStyleColor(ImGuiCol_Header,ImVec4(.16f,.16f,.16f,1));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered,ImVec4(.21f,.21f,.21f,1));
        for (int i=0;i<int(options.size());++i) {
            bool selected = multi ? (v.i & (1<<i))!=0 : v.i==i;
            ImGui::PushStyleColor(ImGuiCol_Text, selected ? ImGui::ColorConvertU32ToFloat4(Green()) : ImVec4(.74f,.74f,.74f,1));
            if (ImGui::Selectable(options[i],selected,multi?ImGuiSelectableFlags_DontClosePopups:0,ImVec2(0,16))) {
                if (multi) v.i ^= (1<<i); else v.i=i;
            }
            ImGui::PopStyleColor();
        }
        ImGui::PopStyleColor(2);
        ImGui::EndPopup();
    }
}
void Slider(float x,float y,const char* label,int initial,int lo,int hi,const char* suffix="") {
    auto& v=Get(label,false,initial);
    v.i=std::clamp(v.i,lo,hi);
    float bx=x+39, by=y+13;
    Text(bx,y,label);
    const auto id=ID(label);
    Hit(id.c_str(),bx-4,by-3,163,17);
    if (ImGui::IsItemActive() && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        const float t=std::clamp((ImGui::GetIO().MousePos.x-(origin.x+bx))/155.0f,0.0f,1.0f);
        v.i = lo+int(std::round(t*float(hi-lo)));
    }
    if (ImGui::IsItemFocused()) {
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) v.i=std::max(lo,v.i-1);
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) v.i=std::min(hi,v.i+1);
    }
    Outline(bx,by,155,7,RGB(4,4,4));
    Gradient(bx+1,by+1,153,5,RGB(41,41,41),RGB(28,28,28));
    float filled=153.0f*float(v.i-lo)/float(hi-lo);
    Gradient(bx+1,by+1,filled,5,Green(),Green(.55f));
    char buffer[32]; std::snprintf(buffer,sizeof(buffer),"%d%s",v.i,suffix);
    float tx=std::clamp(bx+filled-TextWidth(buffer,bold,0)/2,bx+2,bx+155-TextWidth(buffer,bold,0));
    Text(tx,by+2,buffer,RGB(200,200,200),bold,0);
}
bool Button(float x,float y,float w,const char* label) {
    const auto id=ID(label);
    bool clicked=Hit(id.c_str(),x,y,w,25);
    bool hovered=ImGui::IsItemHovered(), held=ImGui::IsItemActive();
    Gradient(x+1,y+1,w-2,23,RGB(held?29:hovered?47:38,held?29:hovered?47:38,held?29:hovered?47:38),RGB(22,22,22));
    Outline(x,y,w,25,RGB(5,5,5));
    Outline(x+1,y+1,w-2,23,RGB(48,48,48));
    Text(x+(w-TextWidth(label,font,0))/2,y+7,label,hovered?Green():kText,font,0);
    return clicked;
}
void Rage() {
    Panel(103,31,254,49,"Weapon type");
    const char* weapons[] = {"Global","Pistols","Heavy pistols","Scout","AWP","Auto-snipers","Rifles","SMGs","Shotguns"};
    Rect(123,52,6,6,Green(.7f));
    Rect(123,52,6,2,Green());
    Text(142,49,weapons[weapon],kText,bold,0);
    assets::DrawWeaponIcon(dl,P(289,40),RGB(204,204,204));
    dl->AddTriangleFilled(P(345,54),P(350,54),P(347.5f,57),kDim);
    if (Hit("weapon",119,44,233,25)) ImGui::OpenPopup("weapons");
    if(PopupBegin("weapons",119,69,233)) {
        for(int i=0;i<9;++i) if(ImGui::Selectable(weapons[i],weapon==i,0,ImVec2(0,16))) weapon=i;
        ImGui::EndPopup();
    }
    Panel(103,101,254,433,"Aimbot");
    Check(103,122,"Enabled",false,true);
    Combo(103,140,"Target selection",{"Cycle","Cycle (2x)","Near crosshair","Highest damage","Lowest ping","Best K/D ratio","Best hit chance"});
    Combo(103,180,"Target hitbox",{"Head","Chest","Stomach","Arms","Legs","Feet"},1,true);
    Combo(103,220,"Multi-point",{"Head","Chest","Stomach","Arms","Legs","Feet"},0,true,true);
    Slider(103,260,"Minimum hit chance",50,0,100,"%");
    Slider(103,290,"Minimum damage",10,0,126);
    Check(103,318,"Minimum damage override",false,true);
    Check(103,336,"Prefer safe point");
    Text(142,354,"Force safe point"); Bind("Force safe point",338,354);
    Combo(103,372,"Avoid unsafe hitboxes",{"Head","Chest","Stomach","Arms","Legs","Feet"},0,true);
    Text(142,412,"Force body aim"); Bind("Force body aim",338,412);
    Check(103,430,"Force body aim on peek",false,true);
    Check(103,448,"Quick stop",false,true);
    Check(103,466,"Double tap",false,true,true);
    Check(103,484,"Automatic scope");
    Panel(378,31,255,503,"Other");
    Combo(378,52,"Accuracy boost",{"Low","Medium","High","Maximum"});
    Check(378,91,"Anti-aim correction");
    Check(378,109,"Automatic fire");
    Check(378,127,"Automatic penetration");
    Check(378,145,"Silent aim");
    Check(378,163,"Remove recoil");
    Check(378,181,"Delay shot");
    Check(378,199,"Quick peek assist",false,true);
    Text(417,217,"Duck peek assist"); Bind("Duck peek assist",613,217);
    Check(378,235,"Reduce aim step");
    Slider(378,253,"Maximum FOV",180,1,180,"°");
    Check(378,282,"Log misses due to spread",true);
    Combo(378,300,"Low FPS mitigations",{"Force low accuracy boost","Disable multipoint","Disable hitbox optimization"},0,true);
}
void Legit() {
    Panel(103,31,254,503,"Aimbot");
    Check(103,52,"Enabled",false,true);
    Combo(103,70,"Weapon type",{"Global","Pistols","Snipers","Rifles","SMGs","Shotguns"});
    Combo(103,110,"Activation type",{"Hold key (Mouse 4 default)"});
    Combo(103,150,"Target hitbox",{"Head","Chest","Stomach","Nearest"});
    Slider(103,190,"Maximum FOV",3,1,30,"°");
    Slider(103,220,"Smooth aim",25,1,100,"%");
    Slider(103,250,"Recoil compensation",50,0,100,"%");
    Check(103,283,"Automatic fire");
    Check(103,301,"Automatic penetration");
    Check(103,319,"Smoke check",true);
    Check(103,337,"Flash check",true);
    Check(103,355,"Spotted by you",true);
    Panel(378,31,255,285,"Triggerbot");
    Check(378,52,"Enabled",false,true);
    Combo(378,70,"Target hitbox",{"Head","Chest","Stomach","Arms","Legs"},1,true);
    Slider(378,110,"Minimum hit chance",75,0,100,"%");
    Slider(378,140,"Reaction time",100,0,500,"ms");
    Check(378,173,"Automatic penetration");
    Check(378,191,"Burst fire");
    Panel(378,336,255,198,"Other");
    Check(378,357,"Standalone recoil control");
    Check(378,375,"Quick stop");
    Check(378,393,"Backtrack");
    Slider(378,416,"Backtrack time",100,0,200,"ms");
}
void AntiAim() {
    Panel(103,31,254,365,"Anti-aimbot angles");
    Check(103,52,"Enabled");
    Combo(103,70,"Pitch",{"Off","Default","Up","Down","Minimal","Random"});
    Combo(103,110,"Yaw base",{"Local view","At targets"});
    Combo(103,150,"Yaw",{"Off","180","Spin","Static","180 Z","Crosshair"});
    Slider(103,190,"Yaw offset",0,-180,180,"°");
    Combo(103,220,"Yaw jitter",{"Off","Offset","Center","Random","Skitter"});
    Slider(103,260,"Yaw jitter offset",0,-180,180,"°");
    Combo(103,290,"Body yaw",{"Off","Opposite","Jitter","Static"});
    Check(103,333,"Freestanding body yaw");
    Panel(103,416,254,118,"Fake lag");
    Check(103,437,"Enabled",true);
    Combo(103,455,"Amount",{"Dynamic","Maximum","Fluctuate"});
    Slider(103,495,"Limit",14,1,16);
    Panel(378,31,255,503,"Other");
    Combo(378,52,"Leg movement",{"Off","Always slide","Never slide"});
    Check(378,94,"Slow motion",false,true);
    Check(378,112,"Infinite duck");
    Check(378,130,"On shot anti-aim",false,true);
    Check(378,148,"Fake peek",false,true);
    Check(378,166,"Edge yaw");
    Combo(378,184,"Freestanding",{"Default","Always on","On key"});
    Slider(378,224,"Fake yaw limit",60,0,60,"°");
}
void Swatch(float x,float y,const char* label) {
    const auto id=ID(label)+"color";
    float* color=std::string(label)=="Menu color"?accent:Get((std::string(label)+" color").c_str()).color;
    ImU32 tint=RGB(int(color[0]*255),int(color[1]*255),int(color[2]*255));
    Rect(x,y,17,8,tint); Outline(x-1,y-1,19,10,RGB(0,0,0));
    if(Hit(id.c_str(),x-1,y-2,20,13)) ImGui::OpenPopup(id.c_str());
    if(PopupBegin(id.c_str(),x-150,y+14,180)) {
        ImGui::ColorPicker3("##color",color,ImGuiColorEditFlags_NoSidePreview|ImGuiColorEditFlags_NoSmallPreview);
        ImGui::EndPopup();
    }
}
void Visuals() {
    Panel(103,31,254,330,"Player ESP");
    Check(103,52,"Activation type",true,true);
    Check(103,70,"Teammates");
    Check(103,88,"Dormant");
    Check(103,106,"Bounding box",true); Swatch(317,109,"Bounding box");
    Check(103,124,"Health bar",true);
    Check(103,142,"Name",true); Swatch(317,145,"Name");
    Combo(103,160,"Flags",{"Money","Armor","Scoped","Flashed","Reloading","Bomb"},0,true);
    Check(103,201,"Weapon text");
    Check(103,219,"Weapon icon"); Swatch(317,222,"Weapon icon");
    Check(103,237,"Ammo"); Swatch(317,240,"Ammo");
    Check(103,255,"Distance");
    Check(103,273,"Glow"); Swatch(317,276,"Glow");
    Check(103,291,"Hit marker");
    Check(103,309,"Hit sound");
    Panel(103,381,254,153,"Colored models");
    Check(103,402,"Player"); Swatch(317,405,"Player");
    Combo(103,420,"Player model",{"Default","Flat","Metallic","Glow"});
    Check(103,461,"Player behind wall");
    Check(103,479,"Teammates");
    Check(103,497,"Hands");
    Panel(378,31,255,503,"Other ESP");
    Combo(378,52,"Dropped weapons",{"Text","Icon","Glow"},0,true);
    Check(378,93,"Grenades"); Swatch(592,96,"Grenades");
    Check(378,111,"Bomb");
    Check(378,129,"Radar");
    Check(378,147,"Grenade trajectory"); Swatch(592,150,"Grenade trajectory");
    Check(378,165,"Spectators");
    Check(378,183,"Penetration reticle");
    Check(378,201,"Spread");
    Check(378,219,"Force third person",false,true);
    Slider(378,242,"Field of view",90,60,140,"°");
    Slider(378,272,"Viewmodel FOV",68,40,120,"°");
    Combo(378,302,"World modulation",{"Off","Night mode","Full bright"});
    Check(378,343,"Remove fog");
    Check(378,361,"Remove skybox");
    Check(378,379,"Remove visual recoil");
    Check(378,397,"Remove scope overlay");
    Check(378,415,"Remove smoke grenades");
    Check(378,433,"Remove flashbang effects");
}
void Misc() {
    Panel(103,31,254,503,"Miscellaneous");
    Check(103,52,"Bunny hop");
    Check(103,70,"Air strafe");
    Combo(103,88,"Air strafe direction",{"View angles","Movement keys"});
    Check(103,129,"Fast walk");
    Check(103,147,"Quick stop");
    Check(103,165,"Slide walk");
    Check(103,183,"Clan tag spammer");
    Check(103,201,"Log weapon purchases");
    Check(103,219,"Log damage dealt",true);
    Check(103,237,"Automatic grenade release");
    Check(103,255,"Automatic weapons");
    Check(103,273,"Automatic knife");
    Check(103,291,"Automatic zeus");
    Check(103,309,"Automatic defuse");
    Check(103,327,"Reveal competitive ranks");
    Check(103,345,"Auto accept matchmaking");
    Panel(378,31,255,271,"Settings");
    Combo(378,52,"Menu key",{"Insert"});
    Text(417,97,"Menu color"); Swatch(592,100,"Menu color");
    Check(378,119,"Show keybinds");
    Check(378,137,"Show watermark");
    Check(378,155,"Unlock inventory");
    Check(378,173,"Preserve killfeed");
    Panel(378,322,255,212,"Movement");
    Text(417,343,"Edge jump"); Bind("Edge jump",613,343);
    Text(417,361,"Jump bug"); Bind("Jump bug",613,361);
    Text(417,379,"Block bot"); Bind("Block bot",613,379);
    Slider(378,405,"Air strafe smoothing",0,0,100,"%");
}
void Skins() {
    Panel(103,31,254,503,"Skin changer");
    Check(103,52,"Enabled");
    Combo(103,70,"Weapon",{"AK-47","M4A4","M4A1-S","AWP","Desert Eagle","Glock-18","USP-S"});
    Combo(103,110,"Paint kit",{"Default","Redline","Asiimov","Fade","Case Hardened","Doppler"});
    Slider(103,150,"Wear",1,0,100,"%");
    Slider(103,180,"Seed",1,0,1000);
    Check(103,213,"StatTrak");
    Slider(103,236,"StatTrak count",0,0,9999);
    if(Button(142,283,155,"Apply")) { notice="Preview applied"; notice_until=ImGui::GetTime()+3; }
    Panel(378,31,255,503,"Knife & gloves");
    Check(378,52,"Override knife");
    Combo(378,70,"Knife model",{"Default","Bayonet","Karambit","M9 Bayonet","Butterfly","Flip knife","Talon"});
    Combo(378,110,"Knife finish",{"Default","Doppler","Fade","Slaughter","Tiger Tooth","Marble Fade"});
    Check(378,153,"Override gloves");
    Combo(378,171,"Glove model",{"Default","Sport","Driver","Specialist","Hand wraps"});
    Combo(378,211,"Glove finish",{"Default","Pandora's Box","Vice","Crimson Kimono","Slaughter"});
    Slider(378,251,"Glove wear",1,0,100,"%");
}
void Players() {
    Panel(103,31,254,503,"Player list");
    Text(142,57,"No players connected",kDim,font,0);
    Outline(122,81,216,389,RGB(8,8,8));
    Rect(123,82,214,387,RGB(17,17,17));
    Text(141,98,"Local preview",Green(),font,0);
    Panel(378,31,255,503,"Adjustments");
    Check(378,52,"Whitelist");
    Check(378,70,"Allow shared ESP");
    Check(378,88,"Disable visuals");
    Check(378,106,"High priority");
    Check(378,124,"Force body aim");
    Check(378,142,"Force safe point");
    Combo(378,160,"Override prefer body aim",{"Default","On","Off"});
    Check(378,201,"Override minimum hit chance");
    Slider(378,224,"Minimum hit chance",50,0,100,"%");
    if(Button(417,283,155,"Reset adjustments")) {
        for(auto it=values.begin();it!=values.end();) {
            if(it->first.rfind("Players/",0)==0) it=values.erase(it); else ++it;
        }
    }
}
std::filesystem::path ProfilePath() {
    return config_directory/("profile_"+std::to_string(profile+1)+".cfg");
}
void Save() {
    std::error_code error; std::filesystem::create_directories(config_directory,error);
    std::ofstream out(ProfilePath());
    if(out) {
        out << "skeet-imgui 2\n" << accent[0] << ' ' << accent[1] << ' ' << accent[2] << ' ' << weapon << '\n';
        for(const auto& entry:values) out << entry.first << '\t' << entry.second.b << ' ' << entry.second.i << ' ' << entry.second.f << ' ' << entry.second.key << ' ' << entry.second.color[0] << ' ' << entry.second.color[1] << ' ' << entry.second.color[2] << '\n';
    }
    notice=out ? "Configuration saved" : "Could not save configuration";
    notice_until=ImGui::GetTime()+4;
}
void Load() {
    std::ifstream in(ProfilePath()); std::string header;
    if(in && std::getline(in,header) && header=="skeet-imgui 2") {
        float r,g,b;
        int saved_weapon=0;
        if(in>>r>>g>>b>>saved_weapon) { accent[0]=std::clamp(r,0.f,1.f); accent[1]=std::clamp(g,0.f,1.f); accent[2]=std::clamp(b,0.f,1.f); weapon=std::clamp(saved_weapon,0,8); }
        in.ignore(4096,'\n');
        values.clear();
        std::string id;
        while(std::getline(in,id,'\t')) {
            Value v; if(!(in>>v.b>>v.i>>v.f>>v.key>>v.color[0]>>v.color[1]>>v.color[2])) break;
            if(v.key && (v.key<ImGuiKey_NamedKey_BEGIN || v.key>=ImGuiKey_NamedKey_END)) v.key=0;
            for(auto& channel:v.color) channel=std::clamp(channel,0.f,1.f);
            values[id]=v; in.ignore(4096,'\n');
        }
        notice="Configuration loaded";
    } else notice="No saved configuration in this slot";
    notice_until=ImGui::GetTime()+4;
}
void Config() {
    Panel(103,31,254,503,"Configuration");
    Combo(103,52,"Preset",{"Default","Slot 2","Slot 3","Slot 4","Slot 5","Slot 6"});
    profile=Get("Preset").i;
    if(Button(142,105,155,"Load")) Load();
    if(Button(142,140,155,"Save")) Save();
    if(Button(142,175,155,"Reset to defaults")) {
        values.clear(); weapon=0; accent[0]=.61f; accent[1]=.75f; accent[2]=.22f;
        notice="Defaults restored"; notice_until=ImGui::GetTime()+4;
    }
    if(!notice.empty() && ImGui::GetTime()<notice_until) Text(127,221,notice.c_str(),Green(),font,0);
    Panel(378,31,255,503,"Menu");
    Text(417,54,"Menu color"); Swatch(592,57,"Menu color");
    Text(417,89,"660 x 560",kText,bold,0);
    Text(417,109,"Visibility controlled by host",kDim,font,0);
    Text(417,149,"Drag the outer frame to move",kDim,font,0);
    Text(417,169,"Click a [-] field to bind a key",kDim,font,0);
    Text(417,189,"Backspace clears a binding",kDim,font,0);
    Text(417,209,"Right-click a bind for options",kDim,font,0);
    Text(417,483,"Dear ImGui / C++17",kDim,font,0);
    Text(417,501,"Classic menu reconstruction",kDim,font,0);
}
void Frame() {
    Rect(0,0,660,560,RGB(5,5,5));
    Outline(1,1,658,558,RGB(65,65,65));
    Outline(2,2,656,556,RGB(39,39,39));
    Outline(3,3,654,554,RGB(39,39,39));
    Outline(4,4,652,552,RGB(39,39,39));
    Outline(5,5,650,550,RGB(4,4,4));
    Texture(6,10,648,544);
    // Cyan / violet / pink / orange / lime rainbow, under a dark glass edge.
    const ImU32 colors[]={RGB(85,183,219),RGB(111,123,216),RGB(198,100,200),RGB(217,108,137),RGB(209,172,89),RGB(159,193,78)};
    for(int i=0;i<5;++i) {
        dl->AddRectFilledMultiColor(P(6+i*129.6f,7),P(6+(i+1)*129.6f,9),colors[i],colors[i+1],colors[i+1],colors[i]);
    }
    Rect(6,9,648,1,RGB(4,4,4));
    Rect(6,10,74,544,RGB(12,12,12));
    // The selected tile opens into the main texture at its right edge.
    for(int i=0;i<8;++i) {
        const float y=19.0f+64.0f*i;
        ImGui::PushID(i);
        if(Hit("##tab",6,y,74,64)) { tab=i; listening.clear(); }
        bool hovered=ImGui::IsItemHovered();
        if(i==tab) {
            Texture(6,y,74,64);
            Rect(6,y,74,1,RGB(42,42,42));
            Rect(6,y+63,74,1,RGB(42,42,42));
        }
        assets::DrawSidebarIcon(dl,P(16,26+64.0f*i),i,i==tab?RGB(215,215,215):hovered?RGB(132,132,132):RGB(87,87,87));
        ImGui::PopID();
    }
    Rect(80,10,1,9.0f+64*tab,RGB(43,43,43));
    Rect(80,83.0f+64*tab,1,471.0f-64*tab,RGB(43,43,43));
}
} // namespace

void InitializeFonts() {
    ImGuiIO& io=ImGui::GetIO();
    ImFontConfig config;
    config.OversampleH=1; config.OversampleV=1; config.PixelSnapH=true;
    config.RasterizerMultiply=1.15f;
    std::string windows="C:/Windows";
#ifdef _MSC_VER
    char* windows_env=nullptr; size_t env_size=0;
    if(_dupenv_s(&windows_env,&env_size,"WINDIR")==0 && windows_env) { windows=windows_env; std::free(windows_env); }
#else
    if(const char* windows_env=std::getenv("WINDIR")) windows=windows_env;
#endif
    std::filesystem::path fontdir=std::filesystem::path(windows)/"Fonts";
    auto regular=(fontdir/"tahoma.ttf").string();
    auto heavy=(fontdir/"tahomabd.ttf").string();
    if(std::filesystem::exists(regular)) {
        font=io.Fonts->AddFontFromFileTTF(regular.c_str(),12,&config,io.Fonts->GetGlyphRangesDefault());
        small=io.Fonts->AddFontFromFileTTF(regular.c_str(),9,&config,io.Fonts->GetGlyphRangesDefault());
    }
    if(std::filesystem::exists(heavy)) bold=io.Fonts->AddFontFromFileTTF(heavy.c_str(),12,&config);
    if(!font) { config.SizePixels=12; font=io.Fonts->AddFontDefault(&config); }
    if(!small) small=font;
    if(!bold) bold=font;
}
void Render(bool* open) {
    if(open && !*open) return;
    IM_ASSERT(font && "Call skeet::InitializeFonts() before your renderer initializes its font atlas.");
    ImGui::PushFont(font);
    ImGui::SetNextWindowSize(ImVec2(kWidth,kHeight),ImGuiCond_Always);
    const auto display=ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(std::floor((display.x-kWidth)*.5f),std::floor((display.y-kHeight)*.5f)),ImGuiCond_FirstUseEver);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(0,0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,0);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding,0);
    const auto flags=ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoBackground|ImGuiWindowFlags_NoSavedSettings|ImGuiWindowFlags_NoScrollWithMouse;
    if(ImGui::Begin("##skeet_menu",open,flags)) {
        origin=ImGui::GetWindowPos(); dl=ImGui::GetWindowDrawList();
        Frame();
        switch(tab) { case 0:Rage();break;case 1:Legit();break;case 2:AntiAim();break;case 3:Visuals();break;case 4:Misc();break;case 5:Skins();break;case 6:Players();break;case 7:Config();break; }
        if(!listening.empty()) {
            for(int key=ImGuiKey_NamedKey_BEGIN;key<ImGuiKey_NamedKey_END;++key) {
                if(key>=ImGuiKey_MouseLeft && key<=ImGuiKey_MouseWheelY) continue;
                if(ImGui::IsKeyPressed((ImGuiKey)key,false)) {
                    values[listening].key=key==ImGuiKey_Backspace||key==ImGuiKey_Delete?0:key;
                    listening.clear(); break;
                }
            }
        }
        // Empty frame areas retain Dear ImGui's native dragging behavior.
    }
    ImGui::End(); ImGui::PopStyleVar(5); ImGui::PopFont();
}
bool IsBindingKey() { return !listening.empty(); }
GameplaySettings GetGameplaySettings() {
    GameplaySettings result;
    const auto value = [](const char* id, Value initial = {}) {
        const auto entry = values.find(id);
        return entry == values.end() ? initial : entry->second;
    };
    const auto aim = value("Legit/Aimbot/Enabled");
    result.bunny_hop = value("Misc/Miscellaneous/Bunny hop").b;
    result.aimbot = aim.b;
    result.activation_key = aim.key;
    result.target_hitbox = std::clamp(value("Legit/Aimbot/Target hitbox").i, 0, 3);
    result.fov_degrees = static_cast<float>(std::clamp(
        value("Legit/Aimbot/Maximum FOV", Value{false,3}).i, 1, 30));
    result.smoothing = static_cast<float>(std::clamp(
        value("Legit/Aimbot/Smooth aim", Value{false,25}).i, 1, 100));
    result.visible_only = value("Legit/Aimbot/Spotted by you", Value{true}).b;
    return result;
}
EspSettings GetEspSettings() {
    EspSettings result;
    const auto value = [](const char* label, bool initial = false) {
        const auto entry = values.find(std::string("Visuals/Player ESP/") + label);
        return entry == values.end() ? Value{initial,0,0,0} : entry->second;
    };
    const auto activation = value("Activation type", true);
    result.enabled = activation.b;
    if (result.enabled && activation.key >= ImGuiKey_NamedKey_BEGIN &&
        activation.key < ImGuiKey_NamedKey_END)
        result.enabled = ImGui::IsKeyDown(static_cast<ImGuiKey>(activation.key));
    result.teammates = value("Teammates").b;
    result.dormant = value("Dormant").b;
    result.box = value("Bounding box", true).b;
    result.health = value("Health bar", true).b;
    result.name = value("Name", true).b;
    result.distance = value("Distance").b;
    const auto box_color = value("Bounding box color");
    const auto name_color = value("Name color");
    std::copy(std::begin(box_color.color), std::end(box_color.color), result.box_color);
    std::copy(std::begin(name_color.color), std::end(name_color.color), result.name_color);
    return result;
}
void SetConfigDirectory(const std::filesystem::path& directory) {
    if (!directory.empty()) config_directory = directory;
}
} // namespace skeet
