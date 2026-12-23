// SPDX-License-Identifier: GPL-3.0-or-later
#include "CustomViewer.hpp"
#include "../ThirdParty/nlohmann/json.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>
#include <utility>
namespace flatheadset::custom {
namespace {
using Json=nlohmann::json;
bool finite(const Geometry& g){for(double v:{g.left,g.right,g.top,g.bottom,g.middle,g.gap,g.k1,g.k2})if(!std::isfinite(v))return false;return true;}
std::string number(double v){char text[32];std::snprintf(text,sizeof(text),"%.1f",v);return text;}
}
Geometry starting(int panelWidth,int panelHeight) {
    Geometry g;g.panelWidth=panelWidth;g.panelHeight=panelHeight;
    g.left=0;g.right=panelWidth;g.top=0;g.bottom=panelHeight;g.middle=panelWidth/2.0;g.gap=0;
    return g;
}
Layout layout(const Geometry& g) {
    Layout out;
    const double ew=g.panelWidth/2.0,eh=g.panelHeight;
    if(!(ew>0) || !(eh>0))return out;
    const double inner[2]={g.middle-g.gap/2,g.middle+g.gap/2};
    const double wide[2]={inner[0]-g.left,g.right-inner[1]},high=g.bottom-g.top;
    // One factor for both eyes and both directions: the largest picture that fits both eyes' spaces.
    const double scale=std::max(0.0,std::min({wide[0]/ew,wide[1]/ew,high/eh}));
    const double pw=scale*ew,ph=scale*eh;
    out.scale=scale;
    out.eyes[0]={g.left+(wide[0]-pw)/2,g.top+(high-ph)/2,pw,ph};
    out.eyes[1]={inner[1]+(wide[1]-pw)/2,g.top+(high-ph)/2,pw,ph};
    return out;
}
FHCustom fit(const Geometry& g) {
    const auto l=layout(g);const double ew=g.panelWidth/2.0;
    return {static_cast<float>(l.eyes[0].x),static_cast<float>(l.eyes[1].x),static_cast<float>(l.eyes[0].y),static_cast<float>(l.eyes[0].width),
            static_cast<float>(l.eyes[0].height),static_cast<float>(g.k1),static_cast<float>(g.k2),static_cast<float>(4.0/(ew*ew+double(g.panelHeight)*g.panelHeight))};
}
std::string problem(const Geometry& g) {
    if(g.panelWidth<2 || g.panelWidth%2 || g.panelHeight<1 || g.panelWidth>16384 || g.panelHeight>16384)return "the panel's size is not one this app shows";
    if(!finite(g))return "a number is not finite";
    const double w=g.panelWidth,h=g.panelHeight,minW=MinimumEyeWidth*w,minH=MinimumHeight*h;
    if(g.left<0 || g.right>w)return "the left and right borders must lie on the panel, from 0 to "+number(w);
    if(g.top<0 || g.bottom>h)return "the top and bottom borders must lie on the panel, from 0 to "+number(h);
    if(g.gap<0)return "the middle's spacing is below zero";
    if(g.middle-g.gap/2-g.left<minW-1e-9)return "the left eye's space is narrower than a tenth of the panel's width";
    if(g.right-(g.middle+g.gap/2)<minW-1e-9)return "the right eye's space is narrower than a tenth of the panel's width";
    if(g.bottom-g.top<minH-1e-9)return "the space between the top and bottom borders is less than a fifth of the panel's height";
    if(std::fabs(g.k1)>1 || std::fabs(g.k2)>1)return "the curve's numbers must be from -1 to 1";
    return {};
}
const char* targetName(Target t) {
    switch(t){case Target::None:return "nothing";case Target::Middle:return "the middle's place";case Target::Spacing:return "the middle's spacing";
        case Target::Left:return "the left border";case Target::Right:return "the right border";case Target::Top:return "the top border";case Target::Bottom:return "the bottom border";}
    return "nothing";
}
Editor::Editor(Geometry g,double line):g_(g),start_(g),line_(line){}
Target Editor::begin(double x,double y) {
    start_=g_;x0_=x;y0_=y;target_=Target::None;
    const auto& g=g_;
    if(x<0 || y<0 || x>g.panelWidth || y>g.panelHeight)return target_;
    if(std::fabs(x-g.middle)<=line_)target_=Target::Middle;
    else if(std::fabs(x-g.left)<=line_)target_=Target::Left;
    else if(std::fabs(x-g.right)<=line_)target_=Target::Right;
    else if(std::fabs(y-g.top)<=line_)target_=Target::Top;
    else if(std::fabs(y-g.bottom)<=line_)target_=Target::Bottom;
    else if(std::fabs(x-g.middle)<=g.panelWidth/4.0 && x>g.left && x<g.right && y>g.top && y<g.bottom){target_=Target::Spacing;side_=x>g.middle?1:-1;}
    return target_;
}
void Editor::move(double x,double y) {
    const double dx=x-x0_,dy=y-y0_,w=g_.panelWidth,h=g_.panelHeight;
    // The pages' own minimum picture (round 5, N7), never more than the slide's start already has, so a geometry made
    // smaller elsewhere can still grow.
    const double pageH=line_*PagePicturePoints/PageLinePoints,pageW=pageH*(w/2)/h;
    const double nowW=std::min(start_.middle-start_.gap/2-start_.left,start_.right-(start_.middle+start_.gap/2)),nowH=start_.bottom-start_.top;
    const double minW=std::max(MinimumEyeWidth*w,std::min(pageW,nowW)),minH=std::max(MinimumHeight*h,std::min(pageH,nowH));
    Geometry n=start_;
    auto clamp=[](double v,double lo,double hi){return hi<lo?lo:std::min(hi,std::max(lo,v));};
    switch(target_) {
        case Target::None:return;
        // Only the middle moves: the outer borders stay, each eye's picture is centred again in its own space.
        case Target::Middle:n.middle=clamp(start_.middle+dx,n.left+n.gap/2+minW,n.right-n.gap/2-minW);break;
        // Only the spacing changes, even about the middle; the outer borders stay.
        case Target::Spacing:n.gap=clamp(start_.gap+2*side_*dx,0,2*std::min(n.middle-n.left-minW,n.right-n.middle-minW));break;
        case Target::Left:n.left=clamp(start_.left+dx,0,n.middle-n.gap/2-minW);break;
        case Target::Right:n.right=clamp(start_.right+dx,n.middle+n.gap/2+minW,w);break;
        case Target::Top:n.top=clamp(start_.top+dy,0,n.bottom-minH);break;
        case Target::Bottom:n.bottom=clamp(start_.bottom+dy,n.top+minH,h);break;
    }
    if(problem(n).empty())g_=n;
}
void Editor::end(){target_=Target::None;}
bool pageFits(const Geometry& g,double line){return problem(g).empty() && layout(g).eyes[0].height>=line*PagePicturePoints/PageLinePoints-1e-6;}

bool drawCalibrationScene(std::uint32_t width,std::uint32_t height,std::uint8_t* rgba,std::size_t stride,std::size_t capacity) {
    if(!rgba || width<2 || (width&1) || !height || stride<static_cast<std::size_t>(width)*4 || height>std::numeric_limits<std::size_t>::max()/stride || capacity<stride*height)return false;
    const double ew=width/2.0,k=height/1080.0;
    auto put=[&](long x,long y,std::uint8_t r,std::uint8_t g,std::uint8_t b){
        if(x<0 || y<0 || x>=static_cast<long>(width) || y>=static_cast<long>(height))return;
        auto* p=rgba+static_cast<std::size_t>(y)*stride+static_cast<std::size_t>(x)*4;p[0]=r;p[1]=g;p[2]=b;p[3]=255;
    };
    // The clip's background and its grid, a line every 90 pixels of a 1080-line eye from the eye's own top left.
    const double cell=90*k;
    for(std::uint32_t y=0;y<height;++y)for(std::uint32_t x=0;x<width;++x) {
        const double lx=std::fmod(x,ew),ly=y;
        const bool grid=std::fmod(lx,cell)<1 || std::fmod(ly,cell)<1;
        if(grid)put(x,y,45,52,63);else put(x,y,28,32,40);
    }
    // Its three spheres at the 3-second frame: blue behind the grid (z 4), amber at it (z 3, no disparity), green in
    // front; each eye from its own camera 0.065 apart, 700 pixels of focal length for a 1080-line eye.
    const double t=3.0;
    struct Ball { double z,x,y; std::uint8_t r,g,b; };
    const Ball balls[3]={{4.0,-.6,.25,80,160,240},{3.0,.6,-.3,245,180,75},{1.7+.35*std::sin(t*.6),.4*std::sin(t*.8),.2*std::cos(t*.8),160,220,155}};
    for(unsigned eye=0;eye<2;++eye) {
        const double origin=eye*ew;
        for(const auto& b:balls) {
            const double focal=700*k,disparity=focal*.065*(1/b.z-1/3.0);
            const double cx=origin+ew/2+focal*b.x/b.z+(eye==0?1:-1)*disparity/2,cy=height/2.0+focal*b.y/b.z,r=focal*.24/b.z;
            const double hx=cx-r*.325,hy=cy-r*.325,hr=r*.225,ring=std::max(1.0,3*k);
            for(long y=static_cast<long>(cy-r)-1;y<=static_cast<long>(cy+r)+1;++y)for(long x=static_cast<long>(cx-r)-1;x<=static_cast<long>(cx+r)+1;++x) {
                if(x<origin || x>=origin+ew)continue; // Each eye's own half only.
                const double d=std::hypot(x+.5-cx,y+.5-cy);
                if(d>r)continue;
                if(d>r-ring)put(x,y,230,230,230);
                else if(std::hypot(x+.5-hx,y+.5-hy)<=hr)put(x,y,std::min(255,b.r+25),std::min(255,b.g+25),std::min(255,b.b+25));
                else put(x,y,b.r,b.g,b.b);
            }
        }
        // The eye's mark, L or R, as the test picture draws it (Pattern.cpp): language-independent.
        const std::uint8_t letters[2][7]={{16,16,16,16,16,16,31},{30,17,17,30,20,18,17}};
        const long scale=std::max(1L,static_cast<long>(std::lround(6*k)));
        for(long gy=0;gy<7;++gy)for(long gx=0;gx<5;++gx)if(letters[eye][gy]&(1u<<(4-gx)))
            for(long y=0;y<scale;++y)for(long x=0;x<scale;++x)put(static_cast<long>(origin+160*k)+gx*scale+x,static_cast<long>(100*k)+gy*scale+y,225,225,225);
    }
    return true;
}
int curveBeyond(double k1){return k1<CurveLeast-1e-9?-1:k1>CurveMost+1e-9?1:0;}
double stepCurve(double k1,int steps) {
    const double v=std::round((k1+steps*CurveStep)*100)/100;
    // Outside the buttons' range only a press toward it moves the curve (round 6, finding 8).
    if(const int beyond=curveBeyond(k1);beyond!=0) {
        if(steps==0 || (steps>0)==(beyond>0))return k1;
        return beyond<0?std::min(CurveMost,v):std::max(CurveLeast,v);
    }
    return std::min(CurveMost,std::max(CurveLeast,v));
}
bool curveAtLimit(double k1,int steps) {
    if(steps==0)return false;
    if(const int beyond=curveBeyond(k1);beyond!=0)return (steps>0)==(beyond>0);
    return stepCurve(k1,steps)==std::round(k1*100)/100 && (k1<=CurveLeast+1e-9 || k1>=CurveMost-1e-9);
}
std::string curveValue(double k1) {
    char text[32];
    const double v=std::round(k1*100)/100;
    std::snprintf(text,sizeof(text),v==0?"%.2f":"%+.2f",v==0?0.0:v);
    return text;
}
std::string curveLabel(double k1) {
    const double v=std::round(k1*100)/100;
    const struct {double k;const char* letter;} october[]={{0,"A"},{.12,"B"},{-.12,"C"},{.13,"D"},{.14,"E"}};
    for(const auto& o:october)if(std::fabs(v-o.k)<1e-9)return curveValue(k1)+" ("+o.letter+")";
    return curveValue(k1);
}
const char* orientationName(Orientation o){return o==Orientation::LandscapeLeft?"landscapeLeft":"landscapeRight";}
const char* reasonName(Reason r) {
    switch(r) {
        case Reason::None:return "none";
        case Reason::FileTooLarge:return "the file is larger than 1 MiB";
        case Reason::FileNotText:return "the file is not UTF-8 text";
        case Reason::FileNotJson:return "the file is not JSON";
        case Reason::FileNotProfiles:return "the file is not a viewer profiles file";
        case Reason::FileNewer:return "the file was written by a newer version of the app";
        case Reason::FileFolder:return "a folder has the file's name";
        case Reason::FileUnreadable:return "the file cannot be opened";
        case Reason::Entries:return "its entries are not the app's";
        case Reason::Name:return "its name is not 1 to 64 characters of text";
        case Reason::Phone:return "its phone model is missing or not text";
        case Reason::PhoneLong:return "its phone model is longer than 64 bytes";
        case Reason::Panel:return "its panel size is not one this app shows";
        case Reason::Room:return "its borders leave an eye too little room";
        case Reason::Curve:return "its curve is outside -1 to 1";
        case Reason::OrientationUnknown:return "its orientation is not landscapeLeft or landscapeRight";
        case Reason::Twice:return "an earlier profile of this phone for the same side has the same name";
        case Reason::Beyond:return "the file holds more than 100 profiles";
        case Reason::EntryNotJson:return "it is not JSON this app can read (a number too large, a broken value)";
        case Reason::EntryLarge:return "it is longer than 64 KiB";
        case Reason::EntryDeep:return "it nests more than 16 levels";
        case Reason::Missing:return "this phone keeps no profile of that name";
        case Reason::OtherPanel:return "it was made on a screen of another size";
        case Reason::OtherPhone:return "it was made on another phone model";
        case Reason::OtherOrientation:return "it was made with the phone turned the other way";
        case Reason::Full:return "this phone keeps 100 profiles already";
        case Reason::SaveTooLarge:return "the file would be larger than 1 MiB";
    }
    return "unknown";
}
namespace {
// The code points of TEXT, or -1 when it is not UTF-8 or holds a control character (C0, DEL, C1).
long long characters(const std::string& text) {
    long long count=0;std::size_t i=0;
    const auto* p=reinterpret_cast<const unsigned char*>(text.data());
    while(i<text.size()) {
        const unsigned lead=p[i++];unsigned extra=0;std::uint32_t cp=lead;
        if(lead<0x80){}
        else if(lead>=0xc2 && lead<=0xdf){extra=1;cp=lead&0x1f;}
        else if(lead>=0xe0 && lead<=0xef){extra=2;cp=lead&0x0f;}
        else if(lead>=0xf0 && lead<=0xf4){extra=3;cp=lead&0x07;}
        else return -1;
        if(i+extra>text.size())return -1;
        for(unsigned k=0;k<extra;++k){const unsigned c=p[i++];if((c&0xc0)!=0x80)return -1;cp=(cp<<6)|(c&0x3f);}
        if((extra==2 && cp<0x800) || (extra==3 && (cp<0x10000 || cp>0x10ffff)) || (cp>=0xd800 && cp<=0xdfff))return -1;
        if(cp<0x20 || cp==0x7f || (cp>=0x80 && cp<0xa0))return -1;
        ++count;
    }
    return count;
}
// Whether TEXT is well-formed UTF-8. Control characters are a matter for the entry that holds them (its name fails the
// name rule), never for the whole file (round 5, N4: one escaped DEL must not lock out every profile).
bool utf8(const std::string& text) {
    std::size_t i=0;const auto* p=reinterpret_cast<const unsigned char*>(text.data());
    while(i<text.size()) {
        const unsigned lead=p[i++];unsigned extra=0;std::uint32_t cp=lead;
        if(lead<0x80)continue;
        if(lead>=0xc2 && lead<=0xdf){extra=1;cp=lead&0x1f;}
        else if(lead>=0xe0 && lead<=0xef){extra=2;cp=lead&0x0f;}
        else if(lead>=0xf0 && lead<=0xf4){extra=3;cp=lead&0x07;}
        else return false;
        if(i+extra>text.size())return false;
        for(unsigned k=0;k<extra;++k){const unsigned c=p[i++];if((c&0xc0)!=0x80)return false;cp=(cp<<6)|(c&0x3f);}
        if((extra==2 && cp<0x800) || (extra==3 && (cp<0x10000 || cp>0x10ffff)) || (cp>=0xd800 && cp<=0xdfff))return false;
    }
    return true;
}
// The file's structure, read by its bytes with no recursion (round 5, N1, N4, N5): JSON whitespace, a string's end, a
// value's end and how deeply it nests. A value's own text is checked by the JSON library afterwards, entry by entry.
constexpr std::size_t Npos=std::string::npos;
bool space(char c){return c==' ' || c=='\t' || c=='\n' || c=='\r';}
std::size_t blank(const std::string& t,std::size_t i){while(i<t.size() && space(t[i]))++i;return i;}
// The bytes that are structure: the bracket pass counts the quotes and brackets, and a plain value (a number, true, false,
// null, or bytes that are none of these) ends at any of them, so the pass that finds a value's end and the pass that
// splits a list into entries cut at the same bytes (round 6, finding 1: "x[" had been one entry to one pass and part of
// a nested array to the other). They are RFC 8259's six structural characters (section 2), the quotation mark that
// begins a string, and whitespace.
bool structure(char c){return c==',' || c==':' || c=='{' || c=='}' || c=='[' || c==']' || c=='"' || space(c);}
std::size_t stringEnd(const std::string& t,std::size_t i) {
    for(++i;i<t.size();++i){if(t[i]=='\\'){++i;continue;}if(t[i]=='"')return i+1;}
    return Npos;
}
// The end of the value at I, or Npos with STOP at the byte where it could not go on (a closing bracket of the wrong kind,
// or the end of the text), so a refusal names the byte where reading stopped.
std::size_t valueEnd(const std::string& t,std::size_t i,std::size_t& depth,std::size_t& stop) {
    depth=0;stop=i;
    if(i>=t.size())return Npos;
    if(t[i]=='"'){const auto e=stringEnd(t,i);if(e==Npos)stop=t.size();return e;}
    if(t[i]=='{' || t[i]=='[') {
        std::vector<char> open;
        for(;i<t.size();++i) {
            const char c=t[i];
            if(c=='"'){const auto e=stringEnd(t,i);if(e==Npos){stop=t.size();return Npos;}i=e-1;}
            else if(c=='{' || c=='['){open.push_back(c);depth=std::max(depth,open.size());}
            else if(c=='}' || c==']'){if(open.empty() || (c=='}')!=(open.back()=='{')){stop=i;return Npos;}open.pop_back();if(open.empty())return i+1;}
        }
        stop=t.size();
        return Npos;
    }
    const auto start=i;
    while(i<t.size() && !structure(t[i]))++i;
    return i==start?Npos:i;
}
struct Span { std::size_t begin=0,end=0,depth=0; };
struct Bad { Reason reason; };
const Json& member(const Json& object,const char* name){if(!object.is_object() || !object.contains(name))throw Bad{Reason::Entries};return object.at(name);}
void only(const Json& object,std::initializer_list<const char*> names) {
    if(!object.is_object() || object.size()!=names.size())throw Bad{Reason::Entries};
    for(const char* n:names)if(!object.contains(n))throw Bad{Reason::Entries};
}
double real(const Json& object,const char* name) {
    const auto& v=member(object,name);
    if(!v.is_number())throw Bad{Reason::Entries};
    const double d=v.get<double>();if(!std::isfinite(d))throw Bad{Reason::Entries};
    return d;
}
// One profile of the file into OUT, or the reason it cannot be taken.
Reason readOne(const Json& p,Profile& out) {
    try {
        only(p,{"viewer","phone","orientation","outer","middle","curve"});
        if(!p.at("viewer").is_string())throw Bad{Reason::Entries};
        out.viewer=p.at("viewer").get<std::string>();
        if(const auto why=nameReason(out.viewer);why!=Reason::None)throw Bad{why};
        const auto& phone=p.at("phone");only(phone,{"model","panelWidth","panelHeight"});
        if(!phone.at("model").is_string())throw Bad{Reason::Entries};
        out.phone=phone.at("model").get<std::string>();
        if(out.phone.size()>MaxModelBytes)throw Bad{Reason::PhoneLong};
        if(out.phone.empty() || characters(out.phone)<0)throw Bad{Reason::Phone};
        if(!phone.at("panelWidth").is_number_integer() || !phone.at("panelHeight").is_number_integer())throw Bad{Reason::Entries};
        const auto pw=phone.at("panelWidth").get<long long>(),ph=phone.at("panelHeight").get<long long>();
        if(pw<2 || pw>16384 || ph<1 || ph>16384)throw Bad{Reason::Panel};
        auto& g=out.geometry;g.panelWidth=static_cast<int>(pw);g.panelHeight=static_cast<int>(ph);
        if(!p.at("orientation").is_string())throw Bad{Reason::Entries};
        const auto o=p.at("orientation").get<std::string>();
        if(o=="landscapeLeft")out.orientation=Orientation::LandscapeLeft;else if(o=="landscapeRight")out.orientation=Orientation::LandscapeRight;
        else throw Bad{Reason::OrientationUnknown};
        const auto& outer=p.at("outer");only(outer,{"left","right","top","bottom"});
        g.left=real(outer,"left");g.right=real(outer,"right");g.top=real(outer,"top");g.bottom=real(outer,"bottom");
        const auto& middle=p.at("middle");only(middle,{"place","spacing"});
        g.middle=real(middle,"place");g.gap=real(middle,"spacing");
        const auto& curve=p.at("curve");only(curve,{"k1","k2"});
        g.k1=real(curve,"k1");g.k2=real(curve,"k2");
        return geometryReason(g);
    } catch(const Bad& bad) {return bad.reason;}
}
}
Reason nameReason(const std::string& name) {
    const auto n=characters(name);
    return n<1 || static_cast<std::size_t>(n)>MaxNameCharacters?Reason::Name:Reason::None;
}
Reason geometryReason(const Geometry& g) {
    if(g.panelWidth<2 || g.panelWidth%2 || g.panelHeight<1 || g.panelWidth>16384 || g.panelHeight>16384)return Reason::Panel;
    if(!finite(g))return Reason::Entries;
    if(std::fabs(g.k1)>1 || std::fabs(g.k2)>1)return Reason::Curve;
    return problem(g).empty()?Reason::None:Reason::Room;
}
FileFault::FileFault(Reason r,long long position):std::runtime_error(reasonName(r)),reason(r),at(position){}
ProfileFile readProfiles(const std::string& text) {
    if(text.size()>MaxFileBytes)throw FileFault(Reason::FileTooLarge,-1);
    if(!utf8(text))throw FileFault(Reason::FileNotText,-1);
    auto broken=[](std::size_t at){return FileFault(Reason::FileNotJson,static_cast<long long>(at));};
    // A byte-order mark before the text is skipped (round 6, finding 6; RFC 8259, 8.1: a parser may ignore it). A save
    // writes the file without it, as 8.1 asks of a writer.
    const std::size_t mark=text.compare(0,3,"\xef\xbb\xbf")==0?3:0;
    // The top level: one object of three members, each value found by its bytes.
    std::size_t i=blank(text,mark),stop=0;
    if(i>=text.size() || text[i]!='{')throw i>=text.size()?broken(i):FileFault(Reason::FileNotProfiles,-1);
    std::vector<std::pair<std::string,Span>> members;
    i=blank(text,i+1);
    if(i<text.size() && text[i]=='}')i=blank(text,i+1);
    else for(;;) {
        if(i>=text.size() || text[i]!='"')throw broken(i);
        const auto keyEnd=stringEnd(text,i);if(keyEnd==Npos)throw broken(i);
        std::string key;
        try{key=Json::parse(text.substr(i,keyEnd-i)).get<std::string>();}catch(const Json::exception&){throw broken(i);}
        i=blank(text,keyEnd);if(i>=text.size() || text[i]!=':')throw broken(i);
        i=blank(text,i+1);
        Span value;value.begin=i;value.end=valueEnd(text,i,value.depth,stop);if(value.end==Npos)throw broken(stop);
        members.emplace_back(key,value);
        i=blank(text,value.end);
        if(i<text.size() && text[i]==','){i=blank(text,i+1);continue;}
        if(i<text.size() && text[i]=='}'){i=blank(text,i+1);break;}
        throw broken(i);
    }
    if(i!=text.size())throw broken(i);
    const Span* format=nullptr;const Span* version=nullptr;const Span* list=nullptr;
    for(const auto& [key,span]:members) {
        const Span** slot=key=="format"?&format:key=="version"?&version:key=="profiles"?&list:nullptr;
        if(!slot || *slot)throw FileFault(Reason::FileNotProfiles,-1);
        *slot=&span;
    }
    if(!format || !version || !list)throw FileFault(Reason::FileNotProfiles,-1);
    auto scalar=[&](const Span& s){if(s.depth>0)throw FileFault(Reason::FileNotProfiles,-1);
        try{return Json::parse(text.substr(s.begin,s.end-s.begin));}catch(const Json::exception&){throw broken(s.begin);}};
    const Json f=scalar(*format),v=scalar(*version);
    if(!f.is_string() || f.get<std::string>()!="flatheadset-viewer-profiles")throw FileFault(Reason::FileNotProfiles,-1);
    if(!v.is_number_integer())throw FileFault(Reason::FileNotProfiles,-1);
    if(v.get<long long>()>1)throw FileFault(Reason::FileNewer,-1);
    if(v.get<long long>()!=1 || text[list->begin]!='[')throw FileFault(Reason::FileNotProfiles,-1);
    // The list's entries, each by its bytes; each is parsed alone, so an entry that is itself well-formed JSON cannot reach
    // the others. The list must close at the byte the first pass found for its end, or the two passes disagree and the
    // whole file is refused (round 6, finding 1). The bytes before each entry and after the last are kept for a save.
    std::vector<Span> entries;std::vector<std::size_t> starts;
    i=blank(text,list->begin+1);
    std::size_t gap=list->begin+1;
    if(i==list->end-1 && text[i]==']'){}
    else for(;;) {
        Span e;e.begin=i;e.end=valueEnd(text,i,e.depth,stop);if(e.end==Npos)throw broken(stop);
        if(e.end>list->end-1)throw broken(list->end-1);
        entries.push_back(e);starts.push_back(gap);gap=e.end;
        i=blank(text,e.end);
        if(i<list->end-1 && text[i]==','){i=blank(text,i+1);continue;}
        if(i==list->end-1 && text[i]==']')break;
        throw broken(i);
    }
    ProfileFile out;std::size_t number=0;
    for(std::size_t k=0;k<entries.size();++k) {
        const auto& e=entries[k];
        ++number;
        Skipped skipped;skipped.number=number;skipped.raw=text.substr(e.begin,e.end-e.begin);
        Slot slot;slot.fromFile=true;slot.before=text.substr(starts[k],e.begin-starts[k]);
        Profile profile;Reason why=Reason::None;Json entry;bool parsed=false;
        if(number>MaxProfiles)why=Reason::Beyond;
        else if(skipped.raw.size()>MaxEntryBytes)why=Reason::EntryLarge;
        else if(e.depth>MaxEntryDepth)why=Reason::EntryDeep;
        else {
            try{entry=Json::parse(skipped.raw);parsed=true;why=readOne(entry,profile);}
            catch(const Json::exception&){why=Reason::EntryNotJson;}
        }
        if(why==Reason::None && find(out.profiles,profile.viewer,profile.phone,profile.geometry.panelWidth,profile.geometry.panelHeight,&profile.orientation))
            why=Reason::Twice;
        if(why==Reason::None) {
            slot.skipped=false;slot.index=out.profiles.size();out.order.push_back(slot);
            out.profiles.push_back(profile);out.profileRaw.push_back(skipped.raw);
            continue;
        }
        skipped.reason=why;
        // Its name only when it is one a person can read; otherwise the page names it by its number. Its side when it
        // names one the app knows, so a Catch tells this side's skipped profile first (round 6, finding 7).
        if(parsed && entry.is_object() && entry.contains("viewer") && entry.at("viewer").is_string()) {
            const auto name=entry.at("viewer").get<std::string>();
            const auto n=characters(name);
            if(n>=1 && n<=256)skipped.viewer=name;
        }
        if(parsed && entry.is_object() && entry.contains("orientation") && entry.at("orientation").is_string()) {
            const auto side=entry.at("orientation").get<std::string>();
            if(side=="landscapeLeft" || side=="landscapeRight"){skipped.sideKnown=true;skipped.side=side=="landscapeLeft"?Orientation::LandscapeLeft:Orientation::LandscapeRight;}
        }
        slot.skipped=true;slot.index=out.skipped.size();out.order.push_back(slot);out.skipped.push_back(std::move(skipped));
    }
    if(!entries.empty()){out.tailFromFile=true;out.tail=text.substr(entries.back().end,list->end-1-entries.back().end);}
    else{out.tailFromFile=true;out.tail=text.substr(list->begin+1,list->end-1-(list->begin+1));}
    // Round 8, R6-4: the bytes before the list and after it, as read (the mark left out), for a save.
    out.topFromFile=true;out.head=text.substr(mark,list->begin+1-mark);out.after=text.substr(list->end);
    return out;
}
namespace {
Json profileJson(const Profile& p) {
    const auto& g=p.geometry;
    return {{"viewer",p.viewer},{"phone",{{"model",p.phone},{"panelWidth",g.panelWidth},{"panelHeight",g.panelHeight}}},
            {"orientation",orientationName(p.orientation)},{"outer",{{"left",g.left},{"right",g.right},{"top",g.top},{"bottom",g.bottom}}},
            {"middle",{{"place",g.middle},{"spacing",g.gap}}},{"curve",{{"k1",g.k1},{"k2",g.k2}}}};
}
}
std::string profilesText(const ProfileFile& file) {
    std::string out=file.topFromFile?file.head:"{\n  \"format\": \"flatheadset-viewer-profiles\",\n  \"version\": 1,\n  \"profiles\": [";
    std::size_t written=0;
    std::vector<bool> usedProfile(file.profiles.size()),usedSkipped(file.skipped.size());
    // The bytes before an entry: those it was read with (round 6, finding 11), when they fit its place (a comma before
    // every entry but the first); otherwise the app's own spacing.
    auto put=[&](const Slot* slot,const std::string& entry){
        const bool kept=slot && slot->fromFile && (slot->before.find(',')!=std::string::npos)==(written>0);
        out+=kept?slot->before:(written?",\n    ":"\n    ");
        out+=entry;++written;
    };
    auto good=[&](std::size_t k,const Slot* slot){
        usedProfile[k]=true;
        // A profile not changed since it was read goes back as its bytes; a new or replaced one is indented one step
        // inside the list, as the rest of the file.
        if(k<file.profileRaw.size() && !file.profileRaw[k].empty()){put(slot,file.profileRaw[k]);return;}
        std::string text=profileJson(file.profiles[k]).dump(2),entry;
        for(char c:text){entry.push_back(c);if(c=='\n')entry+="    ";}
        put(slot,entry);
    };
    for(const auto& s:file.order) {
        if(!s.skipped && s.index<file.profiles.size() && !usedProfile[s.index])good(s.index,&s);
        else if(s.skipped && s.index<file.skipped.size() && !usedSkipped[s.index]){usedSkipped[s.index]=true;put(&s,file.skipped[s.index].raw);}
    }
    for(std::size_t k=0;k<file.profiles.size();++k)if(!usedProfile[k])good(k,nullptr);
    for(std::size_t k=0;k<file.skipped.size();++k)if(!usedSkipped[k])put(nullptr,file.skipped[k].raw);
    out+=file.tailFromFile?file.tail:std::string(written?"\n  ":"");
    out+=file.topFromFile?"]"+file.after:std::string("]\n}\n");
    return out;
}
Reason writable(const ProfileFile& file,std::string& text,long long* at) {
    text=profilesText(file);
    if(text.size()>MaxFileBytes)return Reason::SaveTooLarge;
    try{readProfiles(text);}catch(const FileFault& fault){if(at)*at=fault.at;return fault.reason==Reason::FileTooLarge?Reason::SaveTooLarge:fault.reason;}
    return Reason::None;
}
const Profile* find(const std::vector<Profile>& profiles,const std::string& viewer,const std::string& phone,int panelWidth,int panelHeight,const Orientation* side) {
    for(const auto& p:profiles)
        if(p.viewer==viewer && p.phone==phone && p.geometry.panelWidth==panelWidth && p.geometry.panelHeight==panelHeight && (!side || p.orientation==*side))return &p;
    return nullptr;
}
Geometry startingFrom(const std::vector<Profile>& profiles,const std::string& viewer,const std::string& phone,int panelWidth,int panelHeight,Orientation now) {
    const auto* own=viewer.empty()?nullptr:find(profiles,viewer,phone,panelWidth,panelHeight,&now);
    return own?own->geometry:starting(panelWidth,panelHeight);
}
Reason saved(ProfileFile& file,const Profile& p,bool& replaced) {
    replaced=false;
    if(const auto why=nameReason(p.viewer);why!=Reason::None)return why;
    if(p.phone.size()>MaxModelBytes)return Reason::PhoneLong;
    if(p.phone.empty() || characters(p.phone)<0)return Reason::Phone;
    if(const auto why=geometryReason(p.geometry);why!=Reason::None)return why;
    // One name once per side (round 5, N8): a profile for the other side is another profile. A replaced profile is
    // written anew; its place and the bytes before it stay.
    file.profileRaw.resize(file.profiles.size());
    for(std::size_t k=0;k<file.profiles.size();++k) {
        auto& q=file.profiles[k];
        if(q.viewer==p.viewer && q.phone==p.phone && q.geometry.panelWidth==p.geometry.panelWidth && q.geometry.panelHeight==p.geometry.panelHeight && q.orientation==p.orientation)
            {q=p;file.profileRaw[k].clear();replaced=true;return Reason::None;}
    }
    if(file.profiles.size()+file.skipped.size()>=MaxProfiles)return Reason::Full;
    Slot slot;slot.index=file.profiles.size();file.order.push_back(slot);file.profiles.push_back(p);file.profileRaw.emplace_back();
    return Reason::None;
}
Reason useReason(const Profile& p,int panelWidth,int panelHeight,Orientation now) {
    if(p.geometry.panelWidth!=panelWidth || p.geometry.panelHeight!=panelHeight)return Reason::OtherPanel;
    if(const auto why=geometryReason(p.geometry);why!=Reason::None)return why;
    return p.orientation==now?Reason::None:Reason::OtherOrientation;
}
CatchFind findForCatch(const ProfileFile& file,const std::string& viewer,const std::string& phone,int panelWidth,int panelHeight,const Orientation* side) {
    CatchFind out;
    if(const auto* p=find(file.profiles,viewer,phone,panelWidth,panelHeight,side)) {
        out.profile=p;
        out.reason=side?useReason(*p,panelWidth,panelHeight,*side):geometryReason(p->geometry);
        return out;
    }
    auto skippedFor=[&](bool thisSide)->const Skipped*{
        for(const auto& s:file.skipped)
            if(s.viewer==viewer && (!side || thisSide==(!s.sideKnown || s.side==*side)))return &s;
        return nullptr;
    };
    if(const auto* s=skippedFor(true)){out.skipped=s;out.reason=s->reason;return out;}
    if(side && find(file.profiles,viewer,phone,panelWidth,panelHeight)){out.reason=Reason::OtherOrientation;return out;}
    if(const auto* s=side?skippedFor(false):nullptr){out.skipped=s;out.reason=s->reason;return out;}
    bool otherModel=false,otherSize=false;
    for(const auto& p:file.profiles) {
        if(p.viewer!=viewer)continue;
        if(p.phone!=phone && p.geometry.panelWidth==panelWidth && p.geometry.panelHeight==panelHeight)otherModel=true;
        else otherSize=true;
    }
    out.reason=otherModel?Reason::OtherPhone:otherSize?Reason::OtherPanel:Reason::Missing;
    return out;
}
std::size_t menuSkippedShown(const ProfileFile& file){return std::min(file.skipped.size(),MenuSkippedNames);}
Touch::Touch(Editor* editor,std::vector<Rect> buttons,double travel):editor_(editor),buttons_(std::move(buttons)),travel_(travel){}
namespace {
bool inside(const Rect& r,double x,double y){return x>=r.x && x<=r.x+r.width && y>=r.y && y<=r.y+r.height;}
}
void Touch::begin(double x,double y) {
    x0_=x;y0_=y;sliding_=false;active_=true;on_=-1;
    for(std::size_t k=0;k<buttons_.size();++k)if(inside(buttons_[k],x,y)){on_=static_cast<int>(k);break;}
    if(editor_)editor_->begin(x,y);
}
bool Touch::move(double x,double y) {
    if(!active_)return false;
    bool turned=false;
    if(!sliding_ && std::hypot(x-x0_,y-y0_)>travel_){sliding_=true;turned=on_>=0;}
    // From a button the editor waits for the slide, then takes the whole travel from the first touch.
    if(editor_ && (on_<0 || sliding_))editor_->move(x,y);
    return turned;
}
int Touch::end(double x,double y) {
    if(!active_)return -1;
    active_=false;
    if(editor_)editor_->end();
    return !sliding_ && on_>=0 && std::hypot(x-x0_,y-y0_)<=travel_ && inside(buttons_[on_],x,y)?on_:-1;
}
void Touch::cancel(){if(active_ && editor_)editor_->end();active_=false;}
bool unsaved(const Geometry& opened,const Geometry& now) {
    return opened.panelWidth!=now.panelWidth || opened.panelHeight!=now.panelHeight || opened.left!=now.left || opened.right!=now.right || opened.top!=now.top
        || opened.bottom!=now.bottom || opened.middle!=now.middle || opened.gap!=now.gap || opened.k1!=now.k1 || opened.k2!=now.k2;
}
std::string describe(const Profile& p) {
    const auto& g=p.geometry;char text[400];
    std::snprintf(text,sizeof(text),"%s %dx%d %s: outer left %.1f right %.1f top %.1f bottom %.1f, middle %.1f spacing %.1f, curve k1 %s k2 %.3g",
        p.phone.c_str(),g.panelWidth,g.panelHeight,orientationName(p.orientation),g.left,g.right,g.top,g.bottom,g.middle,g.gap,curveLabel(g.k1).c_str(),g.k2);
    return "custom viewer \""+p.viewer+"\" for "+text;
}
PageRects pageRects(const Geometry& g,bool scene) {
    const auto l=layout(g);PageRects out;
    auto in=[](const Rect& r,double x0,double y0,double x1,double y1){return Rect{r.x+x0*r.width,r.y+y0*r.height,(x1-x0)*r.width,(y1-y0)*r.height};};
    for(unsigned eye=0;eye<2;++eye) {
        // On the scene page the help stands between the curve's value and the spheres (0.38 to 0.61 of the picture's
        // height), which the person judges the depth by.
        out.help[eye]=in(l.eyes[eye],EdgeMarginX,scene?0.19:EdgeMarginY+0.02,1-EdgeMarginX,scene?0.37:0.50);
        if(scene)out.curve[eye]=in(l.eyes[eye],0.20,EdgeMarginY,0.80,0.18);
    }
    // The whole set in each eye (round 5, N2), the left eye's first; the scene page's two rows below the spheres, each
    // 0.14 of the picture's height (44 points at PagePicturePoints), the place page's two buttons one under the other.
    for(unsigned eye=0;eye<2;++eye) {
        if(scene) {
            for(const double top:{0.60,0.76})
                for(const auto& x:{std::pair{EdgeMarginX,0.48},std::pair{0.52,1-EdgeMarginX}})out.buttons.push_back(in(l.eyes[eye],x.first,top,x.second,top+0.14));
        } else {
            out.buttons.push_back(in(l.eyes[eye],EdgeMarginX,0.56,1-EdgeMarginX,0.71));
            out.buttons.push_back(in(l.eyes[eye],EdgeMarginX,0.74,1-EdgeMarginX,1-EdgeMarginY));
        }
    }
    return out;
}
}
